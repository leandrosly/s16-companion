// ============================================================================
// teste_controle_ble — farejador dos controles BLE de dedo (anel)
//
// Roda num ESP32-C3 SOBRESSALENTE (nao o da roda). Procura qualquer controle
// HID BLE (teclado/mouse/controle de midia), conecta, pareia, assina todos os
// "reports" e imprime no Serial cada pacote que chega, com o tempo desde o
// anterior. Serve para mapear o que cada botao manda em clique, clique longo
// e clique duplo, e para medir quanto tempo o controle leva para reconectar
// depois que dorme.
//
// ANTES: desemparelhe o controle do celular (ou desligue o Bluetooth do
// celular). Controle HID so anuncia quando nao esta conectado em ninguem.
// Para parear: ligue o controle (clique longo no botao de liga) — o LED pisca.
//
// Comandos no Serial (115200, "Nova linha"):
//   alvo <parte do nome ou MAC>   so conecta nesse (ex.: alvo BLE-M3)
//   alvo                          volta a aceitar o primeiro HID que aparecer
//   desc                          desconecta (para testar outro controle)
//   esquecer                      apaga todos os pareamentos guardados
//
// Biblioteca: NimBLE-Arduino 2.x (a mesma da ponte).
// ============================================================================
#include <NimBLEDevice.h>

static const char* VERSAO = "ctrl-202612080630";

static const NimBLEUUID UUID_HID((uint16_t)0x1812), UUID_REPORT((uint16_t)0x2A4D),
  UUID_MAPA((uint16_t)0x2A4B), UUID_REF((uint16_t)0x2908),
  UUID_BAT((uint16_t)0x180F), UUID_NIVEL((uint16_t)0x2A19);

static const NimBLEAdvertisedDevice* alvo = nullptr;
static volatile bool querConectar = false;
static NimBLEClient* cli = nullptr;
static uint32_t tUltimo = 0, tDesconectou = 0, tAnuncio = 0;
static String filtro = "";

// handle -> report id / tipo (para imprimir junto do pacote)
struct InfoReport { uint16_t h; uint8_t id, tipo; };
static InfoReport reps[24]; static int nReps = 0;
static const char* nomeTipo(uint8_t t) { return t == 1 ? "entrada" : t == 2 ? "saida" : t == 3 ? "feature" : "?"; }

static void hex(const uint8_t* d, size_t n) { for (size_t i = 0; i < n; i++) Serial.printf(" %02X", d[i]); }

static void aoReport(NimBLERemoteCharacteristic* c, uint8_t* d, size_t n, bool) {
  uint32_t t = millis();
  int id = -1;
  for (int i = 0; i < nReps; i++) if (reps[i].h == c->getHandle()) id = reps[i].id;
  Serial.printf("%8lu  +%6lu ms  id%-3d:", (unsigned long)t, (unsigned long)(t - tUltimo), id);
  hex(d, n);
  Serial.println();
  tUltimo = t;
}

static void aoBateria(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {
  if (n) Serial.printf("[bat] %u%%\n", d[0]);
}

class CbScan : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* d) override {
    bool pareado = NimBLEDevice::isBonded(d->getAddress());   // pareado volta com anuncio dirigido, sem UUID
    bool hid = d->isAdvertisingService(UUID_HID) || (d->haveAppearance() && (d->getAppearance() >> 6) == 0x0F);
    if (!hid && !pareado) return;
    String nome = d->getName().c_str(), mac = d->getAddress().toString().c_str();
    Serial.printf("[scan] %s '%s' %s rssi %d aparencia 0x%04X\n", pareado ? "PAREADO" : "HID",
                  nome.c_str(), mac.c_str(), d->getRSSI(), d->haveAppearance() ? d->getAppearance() : 0);
    if (filtro.length() && nome.indexOf(filtro) < 0 && !mac.equalsIgnoreCase(filtro)) return;
    if (!querConectar) { alvo = d; querConectar = true; tAnuncio = millis(); NimBLEDevice::getScan()->stop(); }
  }
} cbScan;

class CbCliente : public NimBLEClientCallbacks {
  void onConnect(NimBLEClient* c) override {
    uint32_t t = millis();
    if (tDesconectou) Serial.printf("%8lu  [ble] conectado (%.1f s depois de cair, %lu ms depois de ver o anuncio)\n",
                                    (unsigned long)t, (t - tDesconectou) / 1000.0f, (unsigned long)(t - tAnuncio));
    else Serial.printf("%8lu  [ble] conectado (%lu ms depois de ver o anuncio)\n", (unsigned long)t, (unsigned long)(t - tAnuncio));
  }
  void onDisconnect(NimBLEClient* c, int motivo) override {
    tDesconectou = millis();
    Serial.printf("%8lu  [ble] desconectou (motivo 0x%X) %.1f min depois do ultimo botao — aperte um botao para acordar\n",
                  (unsigned long)tDesconectou, motivo, (tDesconectou - tUltimo) / 60000.0f);
  }
  void onAuthenticationComplete(NimBLEConnInfo& ci) override {
    Serial.printf("[ble] seguranca: criptografado %d, pareado %d\n", ci.isEncrypted(), ci.isBonded());
  }
  void onPassKeyEntry(NimBLEConnInfo& ci) override { NimBLEDevice::injectPassKey(ci, 0); }
  void onConfirmPasskey(NimBLEConnInfo& ci, uint32_t) override { NimBLEDevice::injectConfirmPasskey(ci, true); }
} cbCliente;

static void conecta(const NimBLEAdvertisedDevice* d) {
  if (!cli) {
    cli = NimBLEDevice::createClient();
    cli->setClientCallbacks(&cbCliente, false);
    cli->setConnectionParams(6, 12, 0, 300);   // 7,5-15 ms, timeout 3 s
    cli->setConnectTimeout(5000);
  }
  Serial.printf("[ble] conectando em %s ...\n", d->getAddress().toString().c_str());
  if (!cli->connect(d)) { Serial.println("[ble] falhou ao conectar"); return; }
  if (!cli->secureConnection()) Serial.println("[ble] aviso: pareamento/criptografia falhou (sigo assim mesmo)");

  NimBLERemoteService* bat = cli->getService(UUID_BAT);
  if (bat) {
    NimBLERemoteCharacteristic* c = bat->getCharacteristic(UUID_NIVEL);
    if (c && c->canRead()) { NimBLEAttValue v = c->readValue(); if (v.size()) Serial.printf("[bat] %u%%\n", v[0]); }
    if (c && c->canNotify()) c->subscribe(true, aoBateria);
  }

  NimBLERemoteService* hid = cli->getService(UUID_HID);
  if (!hid) { Serial.println("[ble] sem servico HID, desconectando"); cli->disconnect(); return; }
  nReps = 0;
  for (NimBLERemoteCharacteristic* c : hid->getCharacteristics(true)) {
    if (c->getUUID() == UUID_MAPA && c->canRead()) {
      NimBLEAttValue v = c->readValue();
      Serial.printf("[mapa HID] %u bytes:\n", (unsigned)v.size());
      for (size_t i = 0; i < v.size(); i += 16) { Serial.print("   "); hex(v.data() + i, min((size_t)16, v.size() - i)); Serial.println(); }
    }
    if (c->getUUID() == UUID_REPORT) {
      uint8_t id = 0, tipo = 0;
      NimBLERemoteDescriptor* r = c->getDescriptor(UUID_REF);
      if (r) { NimBLEAttValue v = r->readValue(); if (v.size() >= 2) { id = v[0]; tipo = v[1]; } }
      if (nReps < 24) reps[nReps++] = { c->getHandle(), id, tipo };
      bool ok = c->canNotify() && c->subscribe(true, aoReport);
      Serial.printf("[report] id %u (%s) %s\n", id, nomeTipo(tipo), ok ? "assinado" : "");
    }
  }
  Serial.printf("%8lu  [ble] pronto (%lu ms depois de ver o anuncio). Aperte os botoes.\n", (unsigned long)millis(), (unsigned long)(millis() - tAnuncio));
  tUltimo = millis();
}

static void comandos() {
  if (!Serial.available()) return;
  String s = Serial.readStringUntil('\n'); s.trim();
  if (s.startsWith("alvo")) {
    filtro = s.substring(4); filtro.trim();
    Serial.printf("alvo: %s\n", filtro.length() ? filtro.c_str() : "(primeiro HID que aparecer)");
  } else if (s == "desc") {
    if (cli && cli->isConnected()) cli->disconnect();
  } else if (s == "esquecer") {
    if (cli && cli->isConnected()) cli->disconnect();
    NimBLEDevice::deleteAllBonds(); Serial.println("pareamentos apagados");
  } else if (s.length()) Serial.println("comandos: alvo <nome|mac>, alvo, desc, esquecer");
}

void setup() {
  Serial.begin(115200);
  delay(1500);
  Serial.printf("\n=== teste_controle_ble %s (compilado %s %s) ===\n", VERSAO, __DATE__, __TIME__);
  NimBLEDevice::init("S16-teste-ctrl");
  NimBLEDevice::setSecurityAuth(true, false, true);              // bonding, sem MITM, secure connections
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);     // "just works"
  NimBLEScan* sc = NimBLEDevice::getScan();
  sc->setScanCallbacks(&cbScan, false);
  sc->setActiveScan(true);
  sc->setInterval(60); sc->setWindow(60);
  Serial.println("procurando controles HID... (ligue o controle; tire ele do celular)");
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
