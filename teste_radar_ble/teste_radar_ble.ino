// ============================================================================
// teste_radar_ble — farejador do radar Garmin Varia RTL515 (BLE)
// VERSAO: radar-202612132210
//
// Roda num ESP32 SOBRESSALENTE (C3 ou S3, nao o da roda). Procura o radar,
// conecta, lista TODOS os servicos/caracteristicas, assina tudo que notifica e
// imprime cada pacote. Os da caracteristica de radar (6A4E3203) tambem saem
// decodificados como ameacas: [id, distancia, velocidade].
//
// O que se sabe (engenharia reversa publica, foruns Garmin / harbour-tacho):
//   servico 6A4E3200-667B-11E3-949A-0800200C9A66
//   radar   6A4E3203-667B-11E3-949A-0800200C9A66 (notify)
//   pacote = 1 byte de cabecalho + 3 bytes por veiculo:
//            [id] [distancia em metros] [velocidade (unidade a confirmar)]
//   sem veiculo = so o cabecalho.
// O resto (bits do cabecalho, unidade da velocidade) a gente descobre aqui.
//
// ANTES: o radar so aceita UMA conexao BLE. Tire do celular (app Varia) ou
// desligue o Bluetooth do celular. Ligue o radar (botao) — ele anuncia.
// Dica: o radar tem modo demo? Se nao, passe a mao/andando atras dele: ele
// detecta objetos se aproximando a partir de ~1-2 m/s.
//
// Comandos no Serial (115200, "Nova linha"):
//   alvo <parte do nome ou MAC>   so conecta nesse
//   alvo                          volta ao automatico
//   seguro on|off                 pareia (just works) depois de conectar (padrao on)
//   desc                          desconecta
//   esquecer                      apaga pareamentos guardados
//   bruto on|off                  mostra tambem os bytes crus do radar (padrao on)
//   ler                           le a caracteristica 6A4E3205 (a "desconhecida", RW, vale 01)
//   escreve <hex...>              escreve nela (ex.: escreve 00 / escreve 02) - EXPERIMENTO:
//                                 veja se a luz/o radar muda. Para voltar: escreve 01
//
// Biblioteca: NimBLE-Arduino 2.x (a mesma da ponte).
// ============================================================================
#include <NimBLEDevice.h>

static const char* VERSAO = "radar-202612132210";

static const NimBLEUUID UUID_RADAR_SVC("6a4e3200-667b-11e3-949a-0800200c9a66");
static const NimBLEUUID UUID_RADAR("6a4e3203-667b-11e3-949a-0800200c9a66");
static const NimBLEUUID UUID_3205("6a4e3205-667b-11e3-949a-0800200c9a66");
static const NimBLEUUID UUID_BAT((uint16_t)0x180F), UUID_NIVEL((uint16_t)0x2A19);

static const NimBLEAdvertisedDevice* alvo = nullptr;
static volatile bool querConectar = false;
static NimBLEClient* cli = nullptr;
static uint32_t tUltimo = 0, tAnuncio = 0;
static String filtro = "";
static bool seguro = true, bruto = true;

static void hex(const uint8_t* d, size_t n) { for (size_t i = 0; i < n; i++) Serial.printf(" %02X", d[i]); }

static bool pareceRadar(const NimBLEAdvertisedDevice* d) {
  if (d->isAdvertisingService(UUID_RADAR_SVC)) return true;
  String n = d->getName().c_str(); n.toUpperCase();
  return n.indexOf("RTL") >= 0 || n.indexOf("VARIA") >= 0 || n.indexOf("RADAR") >= 0 || n.indexOf("RVR") >= 0;
}

static uint32_t nVazios = 0;
static void aoRadar(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {
  uint32_t t = millis();
  // pacote so com o cabecalho (nada atras): resume, 1 linha a cada 20
  if (n == 1 && !bruto) { if (++nVazios % 20) return; Serial.printf("%8lu RADAR livre (%lu pacotes vazios)\n", (unsigned long)t, (unsigned long)nVazios); return; }
  if (n == 1 && (++nVazios % 20)) return;
  Serial.printf("%8lu +%5lu ms RADAR", (unsigned long)t, (unsigned long)(t - tUltimo));
  tUltimo = t;
  if (bruto) { Serial.print(" |"); hex(d, n); Serial.print(" |"); }
  if (n == 0) { Serial.println(); return; }
  Serial.printf(" cab %02X (%d%d%d%d %d%d%d%d)", d[0], (d[0] >> 7) & 1, (d[0] >> 6) & 1, (d[0] >> 5) & 1, (d[0] >> 4) & 1,
                (d[0] >> 3) & 1, (d[0] >> 2) & 1, (d[0] >> 1) & 1, d[0] & 1);
  int nv = (n - 1) / 3;
  if (nv == 0) Serial.print("  livre");
  for (int i = 0; i < nv; i++) {
    const uint8_t* v = d + 1 + i * 3;
    Serial.printf("  [id %3u  %3u m  vel %3u]", v[0], v[1], v[2]);
  }
  if ((n - 1) % 3) Serial.printf("  (sobraram %u bytes)", (unsigned)((n - 1) % 3));
  Serial.println();
}

static void aoOutro(NimBLERemoteCharacteristic* c, uint8_t* d, size_t n, bool) {
  uint32_t t = millis();
  Serial.printf("%8lu +%5lu ms %s:", (unsigned long)t, (unsigned long)(t - tUltimo), c->getUUID().toString().c_str());
  hex(d, n);
  Serial.println();
}

class CbScan : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* d) override {
    bool pareado = NimBLEDevice::isBonded(d->getAddress());
    if (!pareceRadar(d) && !pareado) return;
    String nome = d->getName().c_str(), mac = d->getAddress().toString().c_str();
    Serial.printf("[scan] %s '%s' %s rssi %d\n", pareado ? "PAREADO" : "radar?", nome.c_str(), mac.c_str(), d->getRSSI());
    if (filtro.length() && nome.indexOf(filtro) < 0 && !mac.equalsIgnoreCase(filtro)) return;
    if (!querConectar) { alvo = d; querConectar = true; tAnuncio = millis(); NimBLEDevice::getScan()->stop(); }
  }
} cbScan;

class CbCliente : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient*) override {
    Serial.printf("%8lu [ble] conectado (%lu ms depois do anuncio)\n", (unsigned long)millis(), (unsigned long)(millis() - tAnuncio));
  }
  void onDisconnect(NimBLEClient*, int motivo) override {
    Serial.printf("%8lu [ble] desconectou (motivo 0x%X)\n", (unsigned long)millis(), motivo);
  }
  void onAuthenticationComplete(NimBLEConnInfo& ci) override {
    Serial.printf("[ble] seguranca: criptografado %d, pareado %d\n", ci.isEncrypted(), ci.isBonded());
  }
  void onPassKeyEntry(NimBLEConnInfo& ci) override { NimBLEDevice::injectPassKey(ci, 0); }
  void onConfirmPasskey(NimBLEConnInfo& ci, uint32_t) override { NimBLEDevice::injectConfirmPasskey(ci, true); }
} cbCliente;

static String props(NimBLERemoteCharacteristic* c) {
  String p;
  if (c->canRead()) p += "R";
  if (c->canWrite() || c->canWriteNoResponse()) p += "W";
  if (c->canNotify()) p += "N";
  if (c->canIndicate()) p += "I";
  return p;
}

static void conecta(const NimBLEAdvertisedDevice* d) {
  if (!cli) {
    cli = NimBLEDevice::createClient();
    cli->setClientCallbacks(&cbCliente, false);
    cli->setConnectionParams(12, 24, 0, 400);   // 15-30 ms, timeout 4 s
    cli->setConnectTimeout(5000);
  }
  Serial.printf("[ble] conectando em %s ...\n", d->getAddress().toString().c_str());
  if (!cli->connect(d)) { Serial.println("[ble] falhou ao conectar"); return; }
  if (seguro && !cli->secureConnection()) Serial.println("[ble] aviso: pareamento falhou (sigo assim mesmo; tente 'seguro off')");

  // mapa completo: servicos, caracteristicas, propriedades e o que da para ler
  for (NimBLERemoteService* s : cli->getServices(true)) {
    Serial.printf("[svc] %s\n", s->getUUID().toString().c_str());
    for (NimBLERemoteCharacteristic* c : s->getCharacteristics(true)) {
      Serial.printf("   [chr] %s  %s", c->getUUID().toString().c_str(), props(c).c_str());
      if (c->canRead()) {
        NimBLEAttValue v = c->readValue();
        Serial.print("  ="); hex(v.data(), v.size() < 20 ? v.size() : 20);
        bool texto = v.size() > 0;
        for (size_t i = 0; i < v.size(); i++) if (v[i] < 0x20 || v[i] > 0x7E) texto = false;
        if (texto) Serial.printf("  \"%.*s\"", (int)v.size(), (const char*)v.data());
      }
      Serial.println();
    }
  }
  // assina tudo que notifica (o radar decodificado, o resto em hexa)
  for (NimBLERemoteService* s : cli->getServices(false)) {
    for (NimBLERemoteCharacteristic* c : s->getCharacteristics(false)) {
      if (!c->canNotify() && !c->canIndicate()) continue;
      bool radar = c->getUUID() == UUID_RADAR;
      bool ok = c->subscribe(c->canNotify(), radar ? aoRadar : aoOutro);
      Serial.printf("[assina] %s %s\n", c->getUUID().toString().c_str(), ok ? (radar ? "OK  <- radar" : "OK") : "FALHOU");
    }
  }
  Serial.printf("%8lu [ble] pronto. Movimente algo atras do radar.\n", (unsigned long)millis());
  tUltimo = millis();
}

static void comandos() {
  if (!Serial.available()) return;
  String s = Serial.readStringUntil('\n'); s.trim();
  if (s.startsWith("alvo")) { filtro = s.substring(4); filtro.trim(); Serial.printf("alvo: %s\n", filtro.length() ? filtro.c_str() : "(automatico)"); }
  else if (s == "seguro on" || s == "seguro off") { seguro = s.endsWith("on"); Serial.printf("seguro: %s (vale na proxima conexao)\n", seguro ? "on" : "off"); }
  else if (s == "bruto on" || s == "bruto off") { bruto = s.endsWith("on"); Serial.printf("bruto: %s\n", bruto ? "on" : "off"); }
  else if (s == "desc") { if (cli && cli->isConnected()) cli->disconnect(); }
  else if (s == "ler" || s.startsWith("escreve")) {
    NimBLERemoteService* sv = (cli && cli->isConnected()) ? cli->getService(UUID_RADAR_SVC) : nullptr;
    NimBLERemoteCharacteristic* c = sv ? sv->getCharacteristic(UUID_3205) : nullptr;
    if (!c) { Serial.println("sem conexao / sem a 3205"); return; }
    if (s.startsWith("escreve")) {
      uint8_t b[16]; size_t n = 0;
      String h = s.substring(7); h.trim();
      while (h.length() && n < sizeof(b)) { b[n++] = (uint8_t)strtol(h.substring(0, 2).c_str(), nullptr, 16); h = h.substring(2); h.trim(); }
      bool ok = c->writeValue(b, n, true);
      Serial.printf("escreveu %u byte(s) na 3205: %s\n", (unsigned)n, ok ? "OK" : "RECUSADO");
    }
    NimBLEAttValue v = c->readValue();
    Serial.print("3205 ="); hex(v.data(), v.size()); Serial.println();
  }
  else if (s == "esquecer") { if (cli && cli->isConnected()) cli->disconnect(); NimBLEDevice::deleteAllBonds(); Serial.println("pareamentos apagados"); }
  else if (s.length()) Serial.println("comandos: alvo <nome|mac> | alvo | seguro on/off | bruto on/off | desc | esquecer | ler | escreve <hex>");
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.printf("\n=== teste_radar_ble %s (compilado %s %s) ===\n", VERSAO, __DATE__, __TIME__);
  NimBLEDevice::init("S16-teste-radar");
  NimBLEDevice::setSecurityAuth(true, false, true);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  NimBLEScan* sc = NimBLEDevice::getScan();
  sc->setScanCallbacks(&cbScan, false);
  sc->setActiveScan(true);
  sc->setInterval(60); sc->setWindow(60);
  Serial.println("procurando o radar... (ligue o radar; tire ele do celular)");
}

void loop() {
  comandos();
  if (querConectar && alvo) {
    const NimBLEAdvertisedDevice* d = alvo; alvo = nullptr;
    conecta(d);
    querConectar = false;
  }
  NimBLEScan* sc = NimBLEDevice::getScan();
  if (!querConectar && (!cli || !cli->isConnected()) && !sc->isScanning()) {
    sc->clearResults();
    sc->start(0, false, true);
  }
  delay(10);
}
