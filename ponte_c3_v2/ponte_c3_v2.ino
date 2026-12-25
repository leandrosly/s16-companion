// VERSAO: c3v2-202612242209
/*
  =====================================================================
   PONTE C3 v2 - S16 Companion: ponte BLE + radio 433 + luz de freio + fitas + SOM
   Placa: ESP32-C3 Supermini na PLACA NOVA (pcb_kicad), fixa no monociclo, alimentada pela USB da roda

  >>> v2: placa v2 (27/11, C3 com as colunas corrigidas) + som (PCM5102A -> amplificador da roda) <<<
    MAPA DE PINOS DA PLACA v2:
      GPIO20 BCK | GPIO10 DIN | GPIO7 LCK      -> PCM5102A (I2S)
      GPIO6 AMP_EN (pelo D2 no SD do amplificador da roda: liga so quando tem som)
      GPIO5 RX 433 (SRX882S)  | GPIO4 TX 433 (STX882)
      fitas, pelo 74HCT245 (5 V):
        GPIO21 traseira esquerda (A1 -> J3) | GPIO0 farol esquerdo (A2 -> J4) | GPIO1 topo (A3 -> J5)
        GPIO2 farol direito (A4 -> J6)      | GPIO3 traseira direita (A5 -> J7)
      GPIO8 LED da placa | GPIO9 botao BOOT (os dois sem pino na placa)
      Obs.: o GPIO21 e o TX da UART0: o carregador de boot do chip escreve nele ao ligar,
      entao a traseira esquerda pode piscar um instante no boot. Depois fica normal.
    SOM (som_c3.h + sons_c3.h): tarefa propria do FreeRTOS, nada atrasa o audio.
      Motores: 0 Eletrico VESS | 1 Harley estudio | 2 A Maquina | 3 V8 americano. Buzinas gravadas (0..7). Pneu cantando nas freadas.
      Segue a velocidade da roda (quadro A9). Serial: som | som on/off | som motor 0-3 | som vol 0-100
      | som buz 0-8 | som pneu on/off | som estouros on/off | som sim <km/h> | som sim off
      Canal (app/display): C3_SOM 12 (0/1) | C3_SOM_MOTOR 13 | C3_SOM_VOL 14 (0-100)
      | C3_SOM_BUZ 15 (0x80|indice = aperta, 0 = solta) | C3_SOM_PNEU 16 (0/1)
      Estado do som: quadro AA 55 03 [ligado] [motor] [vol] [pneu] [tocando] [cpu%] [km/h] ... EE 53 31 36
  =====================================================================

  CONTROLE BLE DE DEDO (08/12/2026) - configuravel pelo Serial (depois pelo app):
    ctrl parear -> liga o controle (fora do celular) -> ctrl aprende pisca_esq -> aperta o botao.
    'ctrl' mostra a tabela e as acoes. Com controle configurado, os apps ficam limitados a
    "apps max" (ate 4: roda + controle + radar + 4 apps cabem no radio com o patch da NimBLE).

  MOCHILA de LEDs (modulo Dream / Happy Lighting): so o C3 conecta nela. Display e Garmin mandam comandos
    (C3_MO_* 20..26) e leem o estado no quadro AA 55 0A. So conecta quando mandam ("conectar"); procura por
    ate 2 min e desiste. Ao ligar o C3 ela comeca solta. No freio fica vermelha no brilho maximo e depois volta
    como estava. Ocupa uma vaga de app (com ela, ate 3 apps). Serial: mochila

  BATIMENTOS (24/12/2026): o painel do Garmin manda os batimentos do sensor pareado nele (comando 30) e o C3
    repassa aos apps no quadro AA 55 0B [bpm] (o app grava na coluna "hr" do passeio). Aparece no 'status'.

  QUEM CONECTA (22/12/2026): conectar na roda, no controle ou no radar pode levar varios segundos, entao
    isso acontece na tarefa "conexao" (uma coisa por vez), e NUNCA no loop(). O loop() cuida da luz de
    freio, dos piscas, do 433 e das fitas: nada que espere resposta do Bluetooth pode ficar nele.
    Quem decide e guarda o resultado e o loop (cxLoop); a tarefa so executa. Se o loop() parar mais de
    300 ms, isso vai para o diario ("eventos").

  O QUE FAZ (igual a ponte da v5 2APPS do display, sem tela e sem cartao):
  - Procura a RODA pelo MAC (TARGET_MAC) e conecta.
  - Copia toda a GATT dela e anuncia uma COPIA EXATA (mesmo nome, servicos e
    dados de fabricante). Sem servicos extras -> o WheelLog tambem funciona.
  - Repassa tudo: roda -> quem assinou (por conexao) / celular -> roda.
  - Ate MAX_APPS conexoes ao mesmo tempo (apps do celular e, na etapa 3, o display).

  ATENCAO NO TESTE: a roda aceita UMA conexao. Com o C3 ligado, o display v5
  NAO consegue conectar na roda (e vice-versa). Para testar o C3, deixe o display
  desligado. E o TARGET_MAC evita que o C3 conecte por engano na COPIA anunciada
  pelo display v5 (que tambem se chama KSN-S16P...).

  LED da placa (GPIO8, aceso em nivel BAIXO):
    piscando rapido = procurando a roda | piscando devagar = roda conectada, sem app
    aceso direto    = roda + app(s) conectado(s)

  433 MHz (etapa 2) - tudo o que o display v5 fazia com o radio, agora aqui:
    TX STX882: DATA no GPIO4 (placa v2; na v1 era o GPIO3)
    RX SRX882S: DATA no GPIO5, VCC e CS no 3V3
    Antenas: 17,3 cm de fio reto (1/4 de onda), longe de metal.
    Controle da buzina (00 9F 1C) -> AA buzina da RODA | 99 pisca esq | CC pisca dir
                                     33 buzina externa | 55 desliga o alarme dela
    Luz de freio pela corrente da roda (FREIO_AUTO) -> lanternas vermelhas.
    !! Durante a transicao, DESLIGUE o TX e o RX 433 do DISPLAY (desconecte os
       modulos): senao os dois respondem ao controle e transmitem ao mesmo tempo.

  CANAL COM O DISPLAY (etapa 3): o display v6 (PONTE_C3 1) conecta aqui como se
  fosse um app, manda um "oi" e comandos (piscas, luz base, buzina externa, freio)
  em quadros proprios na FFE1; o C3 manda o estado so para ele. Os apps nao veem.

  FITAS DE LED DA RODA (etapa 4, 31/10) - o DATA de cada fita vem do C3:
    topo (64 LEDs, "U" da frente-esq. ate a frente-dir.)  -> GPIO1  / J5  (v1: GPIO5)
    traseira esquerda (23, pixel 0 em cima)               -> GPIO21 / J3  (v1: GPIO6)
    traseira direita  (23, pixel 0 em cima)               -> GPIO3  / J7  (v1: GPIO7)
    anel do farol esquerdo (16)                           -> GPIO0  / J4  (v1: GPIO10)
    anel do farol direito  (16)                           -> GPIO2  / J6  (v1: GPIO20)
    (22/11: fios dispostos topo no meio, farois ao lado, traseiras nas pontas;
     se esquerda/direita ficar invertido, troca so os pares no FITA_PINO)
    (+5V e GND das fitas continuam vindo da roda; DATA desconectado da placa
     da roda. Hoje 3,3 V direto; depois pelo 74HCT245.)
    O C3 tem so 2 canais RMT e um e do 433: as 5 fitas REVEZAM o outro canal
    (uma de cada vez, trocando o pino pela matriz de GPIO do chip).
    Efeitos: apagado | cor fixa | respirando | arco-iris | AUTO (como a roda:
    parado = respirando, andando = arco-iris). Por cima: PISCAS sequenciais
    (laranja) e LUZ DE FREIO (vermelho atras), junto com as lanternas 433.
    Serial: led | led modo 0-5 (5 tracejado) | led blocos arco/cor | led sim N/off | led auto tracejado/arcoiris | led cor R G B | led brilho 0-80 | led piscas on/off
            led freio on/off | led teste (acende o pixel 0 de cada fita, uma por vez)

  PROXIMAS ETAPAS (ver README, secao "C3 na roda"):
    3. Display v6 conecta no C3 como se fosse a roda; canal proprio dentro da
       FFE1 (quadros "AA 55 ... E0" so entre display e C3) -> sem servico extra.

  Bibliotecas: NimBLE-Arduino 2.5.1 COM O PATCH (a mesma pasta do display:
               a biblioteca ja instalada serve para as duas placas)
  Placa: "ESP32C3 Dev Module" | USB CDC On Boot: Enabled
         Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)"  (obrigatorio: os sons ocupam ~1,1 MB)
  Arquivos desta pasta: ponte_c3_v2.ino + som_c3.h (motor de som) + sons_c3.h (gravacoes)
*/

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <vector>
#include <Preferences.h>
#include "esp_rom_gpio.h"      // GPIO matrix: um canal RMT revezando entre as 5 fitas
#include "soc/gpio_reg.h"
#include "soc/gpio_sig_map.h"
#include "som_c3.h"           // som: motores, buzinas e pneu no PCM5102A (v2)
struct CtrlPkt { uint8_t id, n; uint8_t d[14]; uint32_t t; };   // pacote do controle BLE - antes de qualquer funcao (o Arduino poe os prototipos ali)

// ---- Terminal pelo app: tudo que o C3 escreve no Serial tambem vai para o app (quando ele pede),
// e o que o app digita entra como se fosse digitado no Serial. Por isso o "Serial" daqui em diante
// e este console (o #define abaixo); o som_c3.h, incluido antes, continua no Serial de verdade.
//   app -> C3: AA 55 05 [n] [ate 12 bytes de texto] ... EE 53 31 36   (n = 0xFF: fecha o terminal)
//   C3 -> app: AA 55 06 [n] [ate 12 bytes de texto] ... EE 53 31 36   (so para quem abriu o terminal)
static volatile uint16_t termHandle = 0xFFFF;          // conexao com o terminal aberto (0xFFFF = ninguem)
static uint8_t  termSai[4096]; static volatile uint16_t termSaiIni = 0, termSaiFim = 0;
static uint8_t  termEnt[512];  static volatile uint16_t termEntIni = 0, termEntFim = 0;
static portMUX_TYPE termMux = portMUX_INITIALIZER_UNLOCKED;
// (funcoes DENTRO de um struct: uma funcao solta aqui faria o Arduino gerar os prototipos
//  antes do struct Map, e ai nada compila)
struct Term {
static void guarda(const uint8_t* b, size_t n) {
  if (termHandle == 0xFFFF) return;
  portENTER_CRITICAL(&termMux);
  for (size_t i = 0; i < n; i++) {
    uint16_t prox = (termSaiFim + 1) % sizeof(termSai);
    if (prox == termSaiIni) break;                         // cheio: descarta o resto
    termSai[termSaiFim] = b[i]; termSaiFim = prox;
  }
  portEXIT_CRITICAL(&termMux);
}
static void digita(const uint8_t* b, size_t n) {        // (chamado na tarefa do BLE)
  portENTER_CRITICAL(&termMux);
  for (size_t i = 0; i < n; i++) {
    uint16_t prox = (termEntFim + 1) % sizeof(termEnt);
    if (prox == termEntIni) break;
    termEnt[termEntFim] = b[i]; termEntFim = prox;
  }
  portEXIT_CRITICAL(&termMux);
}
};
class ConsoleC3 : public Stream {
 public:
  bool doBle = false;                                      // o ultimo caractere lido veio do terminal do app?
  void begin(unsigned long baud) {
#if ARDUINO_USB_CDC_ON_BOOT && ARDUINO_USB_MODE
    Serial.setTxBufferSize(2048);                          // cabo no PC com o monitor fechado: sem isto cada
    Serial.setTxTimeoutMs(10);                             // escrita esperava muito, inclusive na tarefa do BLE
#endif
    Serial.begin(baud);
  }
  int available() override { return Serial.available() + (int)((termEntFim + sizeof(termEnt) - termEntIni) % sizeof(termEnt)); }
  int read() override {
    if (termEntIni != termEntFim) {
      portENTER_CRITICAL(&termMux);
      int c = termEnt[termEntIni]; termEntIni = (termEntIni + 1) % sizeof(termEnt);
      portEXIT_CRITICAL(&termMux);
      doBle = true;
      return c;
    }
    doBle = false;
    return Serial.read();
  }
  int peek() override { return termEntIni != termEntFim ? termEnt[termEntIni] : Serial.peek(); }
  void flush() override { Serial.flush(); }
  size_t write(uint8_t c) override { Term::guarda(&c, 1); return Serial.write(c); }
  size_t write(const uint8_t* b, size_t n) override { Term::guarda(b, n); return Serial.write(b, n); }
  using Print::write;
  operator bool() { return true; }
};
static ConsoleC3 consoleC3;
#define Serial consoleC3

// ---- Diario de eventos: os ultimos 60 acontecimentos importantes (roda, apps, controle, radar,
// anuncio), com o tempo desde que ligou. Fica na memoria (some se o C3 reiniciar - mas a primeira
// linha depois de ligar diz o motivo do reinicio). Serial / terminal do app: "eventos".
struct Ev {
  static const int N = 60;
  static char* linhas() { static char l[N][96]; return &l[0][0]; }
  static int& pos() { static int p = 0; return p; }
  static int& qtd() { static int q = 0; return q; }
  static void add(const char* fmt, ...) {
    uint32_t s = millis() / 1000;
    char l[96];                                              // monta fora e copia protegido (BLE e loop escrevem)
    int n = snprintf(l, 96, "%02lu:%02lu:%02lu ", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), (unsigned long)(s % 60));
    va_list ap; va_start(ap, fmt); vsnprintf(l + n, 96 - n, fmt, ap); va_end(ap);
    portENTER_CRITICAL(&termMux);
    memcpy(linhas() + pos() * 96, l, 96);
    pos() = (pos() + 1) % N; if (qtd() < N) qtd()++;
    portEXIT_CRITICAL(&termMux);
  }
  static void mostra() {
    Serial.printf("[eventos] ultimos %d (tempo desde que o C3 ligou):\n", qtd());
    for (int i = 0; i < qtd(); i++) Serial.printf("  %s\n", linhas() + ((pos() - qtd() + i + N) % N) * 96);
  }
};

static const char* VERSAO = "c3v2-202612242209";

// ================= Configuracao (muda pelo Serial: "NOME = valor"; salva na flash) =================
static String NAME_FILTER = "KS";
static String TARGET_MAC  = "c5:39:32:38:4c:4b";   // a roda (S16 do Leandro). "-" = usar o NAME_FILTER
static bool DUMP_HEX   = false;            // frames da FFE1 vindos da roda (R>) - muito volume
static bool DUMP_PHONE = true;             // o que os apps mandam (C>)
static bool DUMP_NOVOS = true;             // respostas "incomuns" da roda (R?)
static bool DUMP_OTHER = true;             // trafego nas outras caracteristicas
static bool IGNORA_CANCELAR = true;        // ver a v5: o Android poe 2 apps na mesma conexao
static bool FREIO_AUTO = true;             // luz de freio automatica (lanternas vermelhas ao frear)

struct OpcaoBool  { const char* nome; bool* valor; bool padrao; };
struct OpcaoTexto { const char* nome; String* valor; const char* padrao; };
static OpcaoBool OPCOES_BOOL[] = {
  { "DUMP_HEX",   &DUMP_HEX,   false },
  { "DUMP_PHONE", &DUMP_PHONE, true  },
  { "DUMP_NOVOS", &DUMP_NOVOS, true  },
  { "DUMP_OTHER", &DUMP_OTHER, true  },
  { "IGNORA_CANCELAR", &IGNORA_CANCELAR, true },
  { "FREIO_AUTO", &FREIO_AUTO, true },
};
static OpcaoTexto OPCOES_TEXTO[] = {
  { "NAME_FILTER", &NAME_FILTER, "KS" },
  { "TARGET_MAC",  &TARGET_MAC,  "c5:39:32:38:4c:4b" },
};
static Preferences prefs;

static NimBLEUUID MAIN_SVC("FFE0");
static NimBLEUUID MAIN_CHR("FFE1");

static const int PIN_LED = 8;              // LED azul da Supermini (aceso em LOW)

// ---- mapeamento remoto <-> local ----
static const int MAX_SUBS = 6;
struct Map {
  NimBLEUUID svcUuid;
  NimBLEUUID chrUuid;
  NimBLERemoteCharacteristic* remote = nullptr;
  NimBLECharacteristic* local = nullptr;
  bool remoteWriteNR = false;
  bool isMain = false;
  bool phoneSub = false;
  bool remoteSub = false;
  uint16_t subs[MAX_SUBS] = {BLE_HS_CONN_HANDLE_NONE, BLE_HS_CONN_HANDLE_NONE, BLE_HS_CONN_HANDLE_NONE,
                             BLE_HS_CONN_HANDLE_NONE, BLE_HS_CONN_HANDLE_NONE, BLE_HS_CONN_HANDLE_NONE};
};
static std::vector<Map> maps;

static void subAdd(Map& m, uint16_t h) {
  for (auto& s : m.subs) if (s == h) return;
  for (auto& s : m.subs) if (s == BLE_HS_CONN_HANDLE_NONE) { s = h; break; }
  m.phoneSub = true;
}
static void subRemove(Map& m, uint16_t h) {
  bool any = false;
  for (auto& s : m.subs) { if (s == h) s = BLE_HS_CONN_HANDLE_NONE; if (s != BLE_HS_CONN_HANDLE_NONE) any = true; }
  m.phoneSub = any;
}

// ---- lado roda ----
static NimBLEAddress alvoRoda;                    // a roda achada na busca (copia: a lista da busca e apagada)
static volatile bool temAlvo = false;
static NimBLEClient* client = nullptr;
static NimBLERemoteCharacteristic* volatile mainRemote = nullptr;   // a tarefa do BLE zera quando a roda cai
static volatile bool doConnect = false;
static volatile bool needScan  = false;

// ---- tarefa que conecta (ver "QUEM CONECTA" no topo) ----
// cxTipo so muda no loop: enquanto nao for CX_NADA, a tarefa e dona do trabalho e o loop nao mexe na busca,
// nos clientes BLE nem nas listas de controle/radar.
enum { CX_NADA = 0, CX_RODA, CX_ASSINA, CX_CTRL, CX_RADAR, CX_MOCHILA, CX_ESCRITA };
static volatile uint8_t cxTipo = CX_NADA;
static volatile bool cxFim = false, cxOk = false;
static SemaphoreHandle_t cxVai = nullptr;
static TaskHandle_t cxTask = nullptr, bleTask = nullptr;
static uint32_t cxDesde = 0;
static bool cxOcupada() { return cxTipo != CX_NADA; }
static void cxComeca(uint8_t tipo) { cxFim = false; cxTipo = tipo; cxDesde = millis(); xSemaphoreGive(cxVai); }
static std::string wheelAdvName;
static std::string wheelMfgData;
static std::vector<NimBLEUUID> wheelAdvUuids;

// ---- lado apps ----
// Orcamento do radio (patch: MAX_CONNECTIONS 8 -> conexoes + anuncios <= 7):
// roda + controle + (radar, no futuro) + 4 apps; o anuncio para quando os 4 entram.
// (com o patch antigo, MAX_CONNECTIONS 6, use "apps max 3")
#if CONFIG_BT_NIMBLE_MAX_CONNECTIONS >= 8
static const int MAX_APPS = 4;
#else
#warning "NimBLE com menos de 8 conexoes: copie patch_nimble_2.5.1/nimconfig.h para a biblioteca (ficando com 3 apps)"
static const int MAX_APPS = 3;
#endif
static int appsMax();        // com controle BLE configurado: appsMaxCtrl (orcamento do radio)
// Antes era 2, e o display + o celular ja lotavam: o anuncio parava e os apps que PROCURAM a roda
// (Mono Riders, app KingSong) nao achavam nada. "apps max 1-4" no Serial (fica guardado).
static int appsMaxCtrl = MAX_APPS;
static const uint8_t ADV_RODA = 0;
static NimBLEServer* server = nullptr;
static bool serverStarted = false;
static volatile int appConns = 0;
static volatile bool advDirty = true;
static bool advConfigured = false;
static uint32_t phoneConnT = 0;

struct PendingWrite { uint8_t idx; uint16_t len; uint8_t data[244]; };
static QueueHandle_t writeQ;

// ---- Canal display <-> C3 (etapa 3) ----
// Quadros de 20 bytes na FFE1 com a assinatura [16] EE [17..19] 'S' '1' '6'.
//   display -> C3: AA 55 01 [cmd] [arg] ... EE 53 31 36   (o C3 executa e NAO repassa a roda)
//   C3 -> display: AA 55 02 [luz] [pisca] [freio] [freioAuto] [teste] [botao] [seq] [radio] [apps]
//                  [ledModo] [ledBrilho] [ledCor] [ledFlags] EE 53 31 36
//   ledModo: 0 apagado 1 fixa 2 respira 3 arco-iris 4 auto 5 tracejado
//   ledFlags: bit0 piscas, bit1 freio, bit2 tracejado com blocos arco-iris, bit3 auto andando = tracejado
//                  para cada conexao que entrou no canal (display e o app Android).
//   HELLO arg 0 = "sou o display" (marca o displayHandle); arg 1 = "sou o app" (so recebe o estado).
static const uint8_t C3_MARCA[4] = { 0xEE, 0x53, 0x31, 0x36 };
enum { C3_HELLO = 1, C3_PISCA = 2, C3_LUZBASE = 3, C3_BUZEXT = 4, C3_FREIOAUTO = 5, C3_FREIOTESTE = 6, C3_TESTE433 = 7,
       C3_LED_MODO = 8, C3_LED_BRILHO = 9, C3_LED_COR = 10, C3_LED_FLAGS = 11,
       C3_SOM = 12, C3_SOM_MOTOR = 13, C3_SOM_VOL = 14, C3_SOM_BUZ = 15, C3_SOM_PNEU = 16 };
// Mochila: comandos 20..26 do canal; estado no quadro
//   AA 55 0A [conexao] [ligada] [modo] [R] [G] [B] [brilho] [efeito] [velocidade] [demo] ... EE 53 31 36
//   conexao: 0 solta, 1 procurando, 2 conectando, 3 conectada | modo: 0 cor fixa, 1 efeito
enum { C3_MO_CON = 20, C3_MO_LIGA = 21, C3_MO_COR = 22, C3_MO_BRILHO = 23, C3_MO_EF = 24, C3_MO_VEL = 25, C3_MO_DEMO = 26 };
// Batimentos: o painel do Garmin manda o comando 30 [bpm] (0 = sem sensor) ~1x por segundo, so quando muda ou a
// cada 3 s. Nao passa pela canalQ: ali cada comando escreve no terminal e reenvia os 4 quadros de estado.
//   C3 -> apps: AA 55 0B [bpm] ... EE 53 31 36
enum { C3_HR = 30 };
static volatile uint8_t  hrBpm = 0;
static volatile uint32_t hrQuando = 0;           // millis() do ultimo recebido (0 = nunca)
static volatile uint16_t hrDe = BLE_HS_CONN_HANDLE_NONE;   // quem mandou (nao recebe de volta)
static volatile bool     hrNovo = false;
static volatile uint16_t displayHandle = BLE_HS_CONN_HANDLE_NONE;   // conexao do display (quem mandou o "oi")
// Quem recebe o estado: toda conexao que ja mandou algum comando do canal (display, app Android...).
// Obs.: no celular, o app e o EUC World dividem a MESMA conexao BLE; o EUC World tambem recebe estes
// quadros (byte 16 = 0xEE, comando que ele nao conhece e ignora).
static const int MAX_CANAL = 4;
static volatile uint16_t canalHandles[MAX_CANAL] = { BLE_HS_CONN_HANDLE_NONE, BLE_HS_CONN_HANDLE_NONE,
                                                     BLE_HS_CONN_HANDLE_NONE, BLE_HS_CONN_HANDLE_NONE };
static bool canalAdd(uint16_t h) {               // true = entrou agora
  for (int i = 0; i < MAX_CANAL; i++) if (canalHandles[i] == h) return false;
  for (int i = 0; i < MAX_CANAL; i++) if (canalHandles[i] == BLE_HS_CONN_HANDLE_NONE) { canalHandles[i] = h; return true; }
  return false;
}
static void canalDel(uint16_t h) {
  for (int i = 0; i < MAX_CANAL; i++) if (canalHandles[i] == h) canalHandles[i] = BLE_HS_CONN_HANDLE_NONE;
}
static int canalQtd() {
  int n = 0;
  for (int i = 0; i < MAX_CANAL; i++) if (canalHandles[i] != BLE_HS_CONN_HANDLE_NONE) n++;
  return n;
}
static QueueHandle_t canalQ;                     // comandos do display (o callback so enfileira)
static volatile uint16_t buzHandle = BLE_HS_CONN_HANDLE_NONE;   // quem esta segurando a buzina (se cair, solta)
struct CanalCmd { uint8_t cmd, arg; };
static volatile bool estadoMudou = true;
// ultimo farol pedido por QUALQUER lado (controle, display, app, Garmin, EUC World): 0 liga, 1 desliga, 2 auto.
// A roda nao informa como o farol esta; o C3 guarda o ultimo comando e avisa todos (quadro AA 55 04, byte 8).
static volatile int farolCtrl = -1;              // -1 = ninguem pediu ainda
static uint8_t evBotao = 0, evSeq = 0;           // ultimo botao do controle 433 (o display mostra)
static bool ehCanal(const uint8_t* d, size_t len) {
  return len >= 20 && d[0] == 0xAA && d[1] == 0x55 && memcmp(d + 16, C3_MARCA, 4) == 0;
}

// ---- dados da roda (o C3 usa na etapa 2: luz de freio) ----
struct WheelData {
  float voltage = 0, speed = 0, current = 0;
  int pwm = -1;
  uint32_t lastUpdate = 0;
  float socPack[2] = {-1, -1};          // % de cada pack pelo BMS (-1 = ainda nao chegou)
  float tempPack[2] = {-100, -100};     // C: maior sensor confiavel de cada pack (-100 = nao chegou)
  uint32_t bmsQuando = 0;
} wd;

// Ha quanto tempo nao chega dado da roda (copia o lastUpdate ANTES do millis(): o
// callback da NimBLE escreve no lastUpdate a qualquer momento - ver README).
static uint32_t msSemDados() {
  uint32_t t = wd.lastUpdate;
  if (t == 0) return 0xFFFFFFFFUL;
  int32_t d = (int32_t)(millis() - t);
  return d < 0 ? 0 : (uint32_t)d;
}

static const uint8_t PEDE_HORA[20] = {0xAA, 0x55, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xF9, 0x01, 0xB9, 0x78};

// ================= Utilitarios =================
static uint16_t u16(const uint8_t* d, int i) { return d[i] | (d[i + 1] << 8); }
static int16_t  s16(const uint8_t* d, int i) { return (int16_t)u16(d, i); }

static void printHex(const char* prefix, const uint8_t* d, size_t len) {
  Serial.print(prefix);
  for (size_t i = 0; i < len; i++) Serial.printf("%02X ", d[i]);
  Serial.println();
}

static Map* findByRemote(NimBLERemoteCharacteristic* rc) {
  for (auto& m : maps) if (m.remote == rc) return &m;
  return nullptr;
}
static int findIdxByLocal(NimBLECharacteristic* lc) {
  for (size_t i = 0; i < maps.size(); i++) if (maps[i].local == lc) return (int)i;
  return -1;
}

// Temperatura de um pack: a maior entre os sensores, descartando o que estiver mais de 8 C acima da
// mediana (o T1 do pack 2 da S16 ja ficou parado em ~46 C; mesma regra do display e do app)
static float tempConfiavel(const float* t, int n) {
  float v[8]; int k = 0;
  for (int i = 0; i < n && k < 8; i++) if (t[i] > -30 && t[i] < 100) v[k++] = t[i];
  if (k == 0) return -100;
  float o[8]; memcpy(o, v, sizeof(float) * k);
  for (int i = 1; i < k; i++) for (int j = i; j > 0 && o[j - 1] > o[j]; j--) { float x = o[j]; o[j] = o[j - 1]; o[j - 1] = x; }
  float med = (k % 2) ? o[k / 2] : (o[k / 2 - 1] + o[k / 2]) / 2;
  float mx = -100;
  for (int i = 0; i < k; i++) if ((k < 3 || v[i] <= med + 8) && v[i] > mx) mx = v[i];
  return mx;
}

// BMS de cada pack (F1 = pack 1, F2 = pack 2), quadro longo: [17]=D0 [21]=celulas, depois as tensoes,
// [base]=quantos sensores, as temperaturas (0,1 K), e 4 bytes depois vem o % (0,1 %) - igual ao app
static void bmsFrame(const uint8_t* d, size_t len) {
  if (len <= 20 || d[17] != 0xD0) return;
  int n = d[21] > 24 ? 24 : d[21];
  size_t base = 22 + 2 * n;
  if (len < base + 1) return;
  int nt = d[base] > 8 ? 8 : d[base];
  size_t depois = base + 1 + 2 * nt;
  if (len < depois + 6) return;
  int k = d[16] == 0xF1 ? 0 : 1;
  float t[8]; int m = 0;
  for (int i = 0; i < nt; i++) { uint16_t r = u16(d, base + 1 + 2 * i); if (r) t[m++] = (r - 2731) / 10.0f; }
  wd.socPack[k] = u16(d, depois + 4) / 10.0f;
  wd.tempPack[k] = tempConfiavel(t, m);
  wd.bmsQuando = millis();
}

static void parseFrame(const uint8_t* d, size_t len) {
  if (len < 20 || d[0] != 0xAA || d[1] != 0x55) return;
  switch (d[16]) {
    case 0xA9:
      wd.voltage = u16(d, 2) / 100.0f;
      wd.speed   = u16(d, 4) / 100.0f;
      wd.current = s16(d, 10) / 100.0f;
      wd.lastUpdate = millis();
      som::roda(wd.speed, wd.current, wd.lastUpdate);      // o som segue a roda
      break;
    case 0xF5:
      wd.pwm = d[15];
      break;
    case 0xF1:
    case 0xF2:
      bmsFrame(d, len);
      break;
  }
}

// ================= Repasse roda -> apps =================
static void forwardToPhone(Map* m, const uint8_t* d, size_t len) {
  if (appConns <= 0 || !m->phoneSub || !m->local) return;
  for (uint16_t h : m->subs) {
    if (h == BLE_HS_CONN_HANDLE_NONE) continue;
    uint16_t mtu = server->getPeerMTU(h);     // cada app negocia o seu
    size_t maxLen = mtu > 3 ? mtu - 3 : 20;
    if (len > maxLen && maxLen <= 20) {       // painel do Garmin (no canal, MTU 23): so usa os quadros de 20
      bool canal = false;                     // bytes; mandar os do BMS em pedacos so gastaria radio
      for (int i = 0; i < MAX_CANAL; i++) if (canalHandles[i] == h) canal = true;
      if (canal) { m->local->notify(d, maxLen, h); continue; }
    }
    for (size_t off = 0; off < len; off += maxLen) {
      size_t n = min(maxLen, len - off);
      m->local->notify(d + off, n, h);       // so para quem assinou
    }
  }
}

static void remoteNotifyCB(NimBLERemoteCharacteristic* rc, uint8_t* data, size_t len, bool) {
  Map* m = findByRemote(rc);
  if (!m) return;
  if (m->isMain) {
    if (DUMP_HEX) printHex("R> ", data, len);
    else if (DUMP_NOVOS && len >= 20) {
      static const uint8_t comuns[] = {0xA9, 0xB9, 0xF5, 0xF6, 0xC9, 0xF1, 0xF2, 0xBB, 0xB3};
      bool comum = false;
      for (uint8_t t : comuns) if (data[16] == t) comum = true;
      if (!comum) printHex("R? ", data, len);
    }
    parseFrame(data, len);
  } else if (DUMP_OTHER) {
    Serial.printf("R[%s]> ", m->chrUuid.toString().c_str());
    printHex("", data, len);
  }
  forwardToPhone(m, data, len);
}

// ================= Servidor (lado apps) =================
class LocalChrCB : public NimBLECharacteristicCallbacks {
  void onWrite(NimBLECharacteristic* c, NimBLEConnInfo& info) override {
    int idx = findIdxByLocal(c);
    if (idx < 0) return;
    Map& m = maps[idx];
    NimBLEAttValue v = c->getValue();
    if (m.isMain && ehCanal(v.data(), v.size())) {   // comando do display: executa aqui, nao vai pra roda
      if (v.data()[2] == 0x05) {                  // terminal: texto digitado no app
        uint16_t h = info.getConnHandle();
        uint8_t n = v.data()[3];
        if (n == 0xFF) { if (termHandle == h) termHandle = 0xFFFF; return; }
        if (termHandle != h) { termHandle = h; termSaiIni = termSaiFim = 0; }
        if (canalAdd(h)) estadoMudou = true;
        Term::digita(v.data() + 4, min((int)n, 12));
        return;
      }
      if (v.data()[2] == 0x01) {
        uint16_t h = info.getConnHandle();
        if (v.data()[3] == C3_HELLO && v.data()[4] == 0 && displayHandle != h) {   // "sou o display"
          displayHandle = h;
          Serial.printf("[canal] display identificado (handle %u)\n", h);
        }
        if (canalAdd(h)) {
          Serial.printf("[canal] %s entrou no canal (handle %u)\n", h == displayHandle ? "display" : "app", h);
          estadoMudou = true;                    // ja manda o estado pra quem chegou
        }
        if (v.data()[3] == C3_HR) {              // batimentos do Garmin: so guarda; o loop repassa (hrCanal)
          hrBpm = v.data()[4]; hrDe = h; hrQuando = millis(); hrNovo = true;
          return;
        }
        CanalCmd cc = { v.data()[3], v.data()[4] };
        if (cc.cmd == C3_SOM_BUZ) buzHandle = (cc.arg & 0x80) ? h : BLE_HS_CONN_HANDLE_NONE;
        xQueueSend(canalQ, &cc, 0);
      }
      return;
    }
    if (m.isMain) { if (DUMP_PHONE) printHex("C> ", v.data(), v.size()); }
    if (m.isMain && v.size() >= 20 && v.data()[0] == 0xAA && v.data()[1] == 0x55 && v.data()[16] == 0x73 &&
        v.data()[2] >= 0x12 && v.data()[2] <= 0x14 && farolCtrl != v.data()[2] - 0x12) {
      farolCtrl = v.data()[2] - 0x12;               // farol pedido por um app: guarda e avisa os outros
      estadoMudou = true;
    }
    if (!m.isMain && DUMP_OTHER) { Serial.printf("C[%s]> ", m.chrUuid.toString().c_str()); printHex("", v.data(), v.size()); }
    NimBLERemoteCharacteristic* r = m.remote;     // copia local (o ponteiro pode zerar no outro lado)
    if (!r) return;
    // direto so se couber num pacote: maior que isso a NimBLE faz "escrita longa" e ESPERA a resposta - aqui, na
    // propria tarefa do BLE, ela nunca chegaria. Esses vao para a fila (a tarefa "conexao" escreve).
    if (m.remoteWriteNR && v.size() + 3 <= client->getMTU()) {
      r->writeValue(v.data(), v.size(), false);
    } else {
      static PendingWrite pw;
      pw.idx = idx;
      pw.len = (uint16_t)std::min((size_t)sizeof(pw.data), (size_t)v.size());
      memcpy(pw.data, v.data(), pw.len);
      xQueueSend(writeQ, &pw, 0);
    }
  }
  void onSubscribe(NimBLECharacteristic* c, NimBLEConnInfo& info, uint16_t subValue) override {
    int idx = findIdxByLocal(c);
    if (idx < 0) return;
    if (subValue) subAdd(maps[idx], info.getConnHandle());
    else if (maps[idx].isMain && IGNORA_CANCELAR) {
      Serial.printf("App cancelou %s (handle %u) - ignorado\n", maps[idx].chrUuid.toString().c_str(), info.getConnHandle());
      return;
    } else subRemove(maps[idx], info.getConnHandle());
    Serial.printf("App %s %s\n", subValue ? "assinou" : "cancelou", maps[idx].chrUuid.toString().c_str());
  }
} localChrCB;

// intervalo pedido aos apps (unidades de 1,25 ms) e tempo de queda (unidades de 10 ms)
static const uint16_t APP_INTERVALO_MIN = 24;   // 30 ms
static const uint16_t APP_INTERVALO_MAX = 40;   // 50 ms
static const uint16_t APP_TIMEOUT       = 400;  // 4 s
class ServerCB : public NimBLEServerCallbacks {
  void onConnect(NimBLEServer* s, NimBLEConnInfo& info) override {
    bleTask = xTaskGetCurrentTaskHandle();
    appConns++;
    phoneConnT = millis();
    Serial.printf("App conectou: %s (handle %u) - %d conectado(s) | intervalo %.1f ms, latencia %u, timeout %u ms\n",
                  info.getAddress().toString().c_str(), info.getConnHandle(), appConns,
                  info.getConnInterval() * 1.25f, info.getConnLatency(), info.getConnTimeout() * 10);
    Ev::add("app conectou %s (%d) %.1fms", info.getAddress().toString().c_str(), appConns, info.getConnInterval() * 1.25f);
    // Com roda + display + celular + Garmin + controle + radar, intervalos curtos (7,5-15 ms) nao cabem na
    // agenda do radio e as conexoes comecam a cair por tempo (0x208). Pede 30-50 ms a todo app que chegar
    // mais apressado: sobra para os dados (a roda manda ~10 quadros/s) e alivia o radio.
    if (info.getConnInterval() < APP_INTERVALO_MIN)
      s->updateConnParams(info.getConnHandle(), APP_INTERVALO_MIN, APP_INTERVALO_MAX, 0, APP_TIMEOUT);
    advDirty = true;
  }
  void onConnParamsUpdate(NimBLEConnInfo& info) override {
    Serial.printf("App %s: intervalo agora %.1f ms, latencia %u, timeout %u ms\n",
                  info.getAddress().toString().c_str(), info.getConnInterval() * 1.25f,
                  info.getConnLatency(), info.getConnTimeout() * 10);
  }
  void onDisconnect(NimBLEServer*, NimBLEConnInfo& info, int reason) override {
    if (appConns > 0) appConns--;
    if (info.getConnHandle() == displayHandle) { displayHandle = BLE_HS_CONN_HANDLE_NONE; Serial.println("[canal] display saiu"); }
    if (info.getConnHandle() == termHandle) termHandle = 0xFFFF;
    if (info.getConnHandle() == buzHandle) {       // caiu com a buzina apertada: solta (pela fila, na ordem certa)
      buzHandle = BLE_HS_CONN_HANDLE_NONE;
      CanalCmd cc = { C3_SOM_BUZ, 0 };
      xQueueSend(canalQ, &cc, 0);
    }
    canalDel(info.getConnHandle());
    for (auto& m : maps) subRemove(m, info.getConnHandle());
    Serial.printf("App desconectou apos %lu ms, motivo 0x%X - restam %d\n",
                  (unsigned long)(millis() - phoneConnT), reason, appConns);
    Ev::add("app saiu %s motivo 0x%X (restam %d)", info.getAddress().toString().c_str(), reason, appConns);
    advDirty = true;
  }
  void onMTUChange(uint16_t mtu, NimBLEConnInfo& info) override {
    Serial.printf("MTU: %u (handle %u)\n", mtu, info.getConnHandle());
  }
} serverCB;

static uint32_t propsOf(NimBLERemoteCharacteristic* rc) {
  uint32_t p = 0;
  if (rc->canRead())            p |= NIMBLE_PROPERTY::READ;
  if (rc->canWrite())           p |= NIMBLE_PROPERTY::WRITE;
  if (rc->canWriteNoResponse()) p |= NIMBLE_PROPERTY::WRITE_NR;
  if (rc->canNotify())          p |= NIMBLE_PROPERTY::NOTIFY;
  if (rc->canIndicate())        p |= NIMBLE_PROPERTY::INDICATE;
  return p;
}
static bool isGenericService(const NimBLEUUID& u) {
  return u == NimBLEUUID((uint16_t)0x1800) || u == NimBLEUUID((uint16_t)0x1801);
}

// Clone em 3 etapas (a NimBLE nao monta o servidor com conexao aberta): grava o modelo,
// desconecta, monta, reconecta e mapeia. Igual ao display.
struct DescInfo { NimBLEUUID uuid; std::string value; };
struct ChrInfo { NimBLEUUID uuid; uint32_t props; std::string value; std::vector<DescInfo> descs; };
struct SvcInfo { NimBLEUUID uuid; std::vector<ChrInfo> chrs; };
static std::vector<SvcInfo> gattTemplate;

static void recordTemplate() {
  gattTemplate.clear();
  for (auto* rs : client->getServices(false)) {
    if (isGenericService(rs->getUUID())) continue;
    SvcInfo si;
    si.uuid = rs->getUUID();
    for (auto* rc : rs->getCharacteristics(false)) {
      ChrInfo ci;
      ci.uuid = rc->getUUID();
      ci.props = propsOf(rc);
      if (rc->canRead()) { NimBLEAttValue v = rc->readValue(); ci.value.assign((const char*)v.data(), v.size()); }
      Serial.printf("  %s props=0x%02X\n", ci.uuid.toString().c_str(), (unsigned)ci.props);
      for (auto* rd : rc->getDescriptors(true)) {          // so o 0x2901 (ver README)
        if (rd->getUUID() != NimBLEUUID((uint16_t)0x2901)) continue;
        DescInfo di; di.uuid = rd->getUUID();
        NimBLEAttValue dv = rd->readValue();
        di.value.assign((const char*)dv.data(), dv.size());
        ci.descs.push_back(di);
      }
      si.chrs.push_back(ci);
    }
    gattTemplate.push_back(si);
  }
}

static bool buildServer() {
  static bool criado = false;                      // os servicos so podem ser criados uma vez
  for (auto& si : gattTemplate) {
    if (criado) break;
    NimBLEService* ls = server->createService(si.uuid);
    for (auto& ci : si.chrs) {
      NimBLECharacteristic* lc = ls->createCharacteristic(ci.uuid, ci.props);
      lc->setCallbacks(&localChrCB);
      if (!ci.value.empty()) lc->setValue((const uint8_t*)ci.value.data(), ci.value.size());
      for (auto& di : ci.descs) {
        NimBLEDescriptor* ld = lc->createDescriptor(di.uuid, NIMBLE_PROPERTY::READ, di.value.size() ? di.value.size() : 1);
        ld->setValue((const uint8_t*)di.value.data(), di.value.size());
      }
    }
  }
  criado = true;
  if (!server->start()) { Serial.println("ERRO: a NimBLE nao montou o servidor"); Ev::add("servidor NAO montou"); return false; }
  serverStarted = true;
  Serial.println("Servidor local montado (copia da roda)");
  return true;
}

static void mapGatt() {
  maps.clear();
  maps.reserve(48);
  mainRemote = nullptr;
  for (auto* rs : client->getServices(false)) {
    if (isGenericService(rs->getUUID())) continue;
    NimBLEService* ls = server->getServiceByUUID(rs->getUUID());
    if (!ls) continue;
    for (auto* rc : rs->getCharacteristics(false)) {
      NimBLECharacteristic* lc = ls->getCharacteristic(rc->getUUID());
      if (!lc) continue;
      Map m;
      m.svcUuid = rs->getUUID(); m.chrUuid = rc->getUUID();
      m.remote = rc; m.local = lc;
      m.remoteWriteNR = rc->canWriteNoResponse();
      m.isMain = (rs->getUUID() == MAIN_SVC && rc->getUUID() == MAIN_CHR);
      if (m.isMain) mainRemote = rc;
      maps.push_back(m);
    }
  }
  Serial.printf("Mapeadas %u caracteristicas\n", (unsigned)maps.size());
}

static void startAdvertisingAsWheel() {
  NimBLEDevice::setDeviceName(wheelAdvName);
  NimBLEExtAdvertising* adv = NimBLEDevice::getAdvertising();
  NimBLEExtAdvertisement roda;
  roda.setLegacyAdvertising(true);
  roda.setConnectable(true);
  roda.setScannable(true);
  roda.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  roda.setName(wheelAdvName);
  for (auto& u : wheelAdvUuids) roda.addServiceUUID(u);
  if (wheelAdvUuids.empty()) roda.addServiceUUID(MAIN_SVC);
  adv->setInstanceData(ADV_RODA, roda);
  NimBLEExtAdvertisement resp;
  resp.setLegacyAdvertising(true);
  if (!wheelMfgData.empty()) resp.setManufacturerData(wheelMfgData);
  adv->setScanResponseData(ADV_RODA, resp);
  advConfigured = true;
  advDirty = true;
  Serial.printf("Anunciando como \"%s\"\n", wheelAdvName.c_str());
}

static bool ctrlConectado();
static bool radarConectado();
static void updateAdvertising() {
  static uint32_t last = 0;
  if (!advConfigured || (!advDirty && millis() - last < 1000)) return;
  advDirty = false;
  last = millis();
  NimBLEExtAdvertising* adv = NimBLEDevice::getAdvertising();
  // confere a contagem com o que o NimBLE diz (se escapou algum desconectar, o anuncio ficaria parado pra sempre)
  if (server) {
    int reais = server->getConnectedCount();
    if (reais != appConns) {
      Serial.printf("[anuncio] contagem de apps corrigida: %d -> %d\n", appConns, reais);
      Ev::add("contagem de apps corrigida %d -> %d", appConns, reais);
      appConns = reais;
    }
  }
  bool quero = mainRemote && appConns < appsMax();
  if (quero == adv->isActive(ADV_RODA)) return;
  if (!quero) { adv->stop(ADV_RODA); Serial.println("[anuncio] parado"); return; }
  if (adv->start(ADV_RODA)) Serial.println("[anuncio] ligado");
  else {
    Serial.printf("[anuncio] o controlador RECUSOU ligar (%d apps conectados)\n", appConns);
    static uint32_t ultEv = 0;
    if (millis() - ultEv > 30000) { ultEv = millis(); Ev::add("anuncio RECUSADO (%d apps, ctrl %d, radar %d)", appConns, ctrlConectado(), radarConectado()); }
  }
}

// ================= Cliente (lado roda) =================
static void ctrlVisto(const NimBLEAdvertisedDevice* d);
static void radarVisto(const NimBLEAdvertisedDevice* d);
class ScanCB : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* dev) override {
    bleTask = xTaskGetCurrentTaskHandle();
    ctrlVisto(dev);                            // controle BLE de dedo (se configurado)
    radarVisto(dev);                           // radar traseiro Garmin Varia (se configurado)
    if (temAlvo || mainRemote) return;         // ja achou, ou ja esta conectado
    std::string name = dev->getName();
    bool porMac = TARGET_MAC.length() && TARGET_MAC != "-";
    bool match = porMac ? dev->getAddress().toString() == std::string(TARGET_MAC.c_str())
                        : (!name.empty() && name.find(NAME_FILTER.c_str()) != std::string::npos);
    if (!match) return;
    alvoRoda = dev->getAddress();
    temAlvo = true;
    NimBLEDevice::getScan()->stop();
    wheelAdvName = name;
    wheelMfgData = dev->getManufacturerData();
    wheelAdvUuids.clear();
    for (int i = 0; i < dev->getServiceUUIDCount(); i++) wheelAdvUuids.push_back(dev->getServiceUUID(i));
    Serial.printf("Roda encontrada: %s \"%s\"\n", dev->getAddress().toString().c_str(), name.c_str());
    Ev::add("roda encontrada");
    doConnect = true;
  }
} scanCB;

static volatile bool intentionalDisconnect = false;
// A NimBLE chama o onDisconnect ANTES de marcar o cliente como desconectado: nesse intervalo o isConnected()
// ainda diz "sim". Quem monta a conexao confere esta marca (zerada no rodaAbre, antes de conectar).
static volatile bool rodaCaiu = false;

class ClientCB : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient*, int reason) override {
    rodaCaiu = true;                               // primeiro esta, depois o mainRemote (o cxLoop le ao contrario)
    mainRemote = nullptr;
    for (auto& m : maps) { m.remote = nullptr; m.remoteSub = false; }
    if (intentionalDisconnect) { intentionalDisconnect = false; return; }
    Serial.printf("Roda desconectou (0x%X)\n", reason);
    Ev::add("RODA DESCONECTOU motivo 0x%X", reason);
    NimBLEDevice::getAdvertising()->stop(ADV_RODA);
    advDirty = true;
    if (server) for (uint16_t h : server->getPeerDevices()) server->disconnect(h);   // apps sem dados: derruba
    needScan = true;
  }
} clientCB;

static void sendKs(uint8_t cmd, uint8_t b2, uint8_t b3, uint8_t b4, uint8_t b5) {
  NimBLERemoteCharacteristic* r = mainRemote;
  if (!r) return;
  uint8_t p[20] = {0xAA, 0x55, b2, b3, b4, b5};
  p[16] = cmd; p[17] = 0x14; p[18] = 0x5A; p[19] = 0x5A;
  r->writeValue(p, sizeof(p), false);
  if (DUMP_PHONE) printHex("D> ", p, sizeof(p));     // D> = enviado pelo proprio C3
}
static void sendCmd(uint8_t cmd) { sendKs(cmd, 0, 0, 0, 0); }

// Desconecta da roda DE PROPOSITO e espera cair (o onDisconnect nao trata como queda).
static void rodaSolta() {
  if (!client->isConnected()) return;
  intentionalDisconnect = true;
  client->disconnect();
  uint32_t t0 = millis();
  while (client->isConnected() && millis() - t0 < 3000) delay(10);
  delay(300);
  intentionalDisconnect = false;                   // nunca sobra ligada: a proxima queda e de verdade
}
// (na tarefa "conexao") conecta e descobre os servicos; se falhar no meio, nao deixa a roda presa.
static bool rodaAbre() {
  rodaCaiu = false;
  if (!client->connect(alvoRoda)) return false;
  if (client->discoverAttributes() && client->isConnected()) return true;
  Serial.println("Falha na descoberta");
  rodaSolta();
  return false;
}
static bool rodaConecta() {                        // 1a parte (na tarefa)
  if (!client) {
    client = NimBLEDevice::createClient();
    client->setClientCallbacks(&clientCB, false);
    client->setConnectTimeout(8000);
  }
  rodaSolta();
  if (!rodaAbre()) return false;
  Serial.println("Conectado na roda, servicos descobertos");
  if (serverStarted) return true;
  // primeira vez: copia a GATT, desconecta, monta o servidor e volta
  gattTemplate.clear();
  recordTemplate();
  bool temMain = false;
  for (auto& si : gattTemplate) if (si.uuid == MAIN_SVC && !si.chrs.empty()) temMain = true;
  if (!client->isConnected() || !temMain) {        // caiu no meio da copia: modelo incompleto nao serve
    Serial.println("A roda caiu durante a copia");
    gattTemplate.clear();
    rodaSolta();
    return false;
  }
  rodaSolta();
  if (!buildServer()) return false;
  for (int i = 0; i < 5; i++) {
    delay(500);
    Serial.printf("Reconectando na roda (tentativa %d)...\n", i + 1);
    if (rodaAbre()) return true;
  }
  Serial.println("Falha ao reconectar");
  return false;
}
static bool rodaAssina() {                         // 2a parte (na tarefa), depois do mapGatt() no loop
  NimBLERemoteCharacteristic* r = mainRemote;
  if (!r || !r->subscribe(true, remoteNotifyCB)) {
    Serial.println("Falha ao assinar FFE1");
    client->disconnect();                          // queda "de verdade": derruba os apps e busca de novo
    return false;
  }
  for (auto& m : maps) if (m.isMain) m.remoteSub = true;
  Serial.println("Inscrito em FFE1");
  sendCmd(0x9B); delay(100);
  sendCmd(0x63); delay(100);
  r = mainRemote;                                  // pode ter caido nesse meio-tempo
  if (!r) return false;
  r->writeValue(PEDE_HORA, sizeof(PEDE_HORA), false);
  return client->isConnected();
}

static uint32_t buscaDesde = 0;
static void buscaPara() {
  NimBLEScan* sc = NimBLEDevice::getScan();
  if (sc->isScanning()) sc->stop();
}
// Busca pela roda (radio quase todo). A lista de aparelhos vistos cresce sem limite: por isso toda busca
// recomeca a cada 30 s (buscaVigia / ctrlLoop), o que esvazia a lista.
static void startScan() {
  buscaPara();
  if (mainRemote || doConnect) return;             // achou a roda enquanto parava
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);                       // (a busca do controle/radar usa a passiva)
  scan->setInterval(100); scan->setWindow(99);
  scan->clearResults();
  temAlvo = false;
  buscaDesde = millis();
  if (!scan->start(0, false, true)) Serial.println("[busca] nao comecou; tento de novo");
}
static void buscaVigia() {                         // sem a roda: garante que a busca esta viva e com a lista curta
  if (mainRemote && rodaCaiu) mainRemote = nullptr;   // (rede de seguranca: ponteiro para conexao morta)
  if (mainRemote || doConnect || needScan) return;
  uint32_t t = millis() - buscaDesde;
  if (t > 30000 || (t > 5000 && !NimBLEDevice::getScan()->isScanning())) needScan = true;
}
static void buscaReinicia() {                      // antes de mexer em MACs, ou para rever quem ja foi visto
  buscaPara();
  if (!mainRemote) needScan = true;
}

static bool subsPendente() {                       // alguma assinatura para fazer ou desfazer na roda?
  for (auto& m : maps) {
    if (m.isMain || !m.remote) continue;
    if ((appConns > 0 && m.phoneSub) != m.remoteSub) return true;
  }
  return false;
}
static void syncSubscriptions() {
  for (auto& m : maps) {
    NimBLERemoteCharacteristic* r = m.remote;
    if (m.isMain || !r) continue;
    bool want = appConns > 0 && m.phoneSub;
    if (want && !m.remoteSub) {
      if (r->subscribe(r->canNotify(), remoteNotifyCB)) { m.remoteSub = true; Serial.printf("Assinada na roda: %s\n", m.chrUuid.toString().c_str()); }
    } else if (!want && m.remoteSub) {
      r->unsubscribe();
      m.remoteSub = false;
    }
  }
}

static void processWrites() {
  PendingWrite pw;
  while (mainRemote && xQueueReceive(writeQ, &pw, 0) == pdTRUE) {
    if (pw.idx >= maps.size()) continue;
    NimBLERemoteCharacteristic* r = maps[pw.idx].remote;
    if (r) r->writeValue(pw.data, pw.len, true);
  }
}

// ================= 433 MHz (etapa 2) =================
// Mesmo codigo do display v5 (testado), com os pinos do C3.
static const int      TX433_PIN = 4;     // placa v2 (v1: 3)
static const int      RX433_PIN = 5;     // placa v2
// Lanternas/piscas: 40 bits [3C 24 06 cmd cmd^05], bit 1 = 990 alto + 330 baixo, 0 = o contrario
static const uint16_t TX433_CURTO = 330, TX433_LONGO = 990, TX433_SILENCIO = 9000;
static const int      TX433_REPET = 12;
static const uint8_t  TX433_IDENT[3] = { 0x3C, 0x24, 0x06 };
static const uint8_t  CMD_PISCA_ESQ = 0x11, CMD_PISCA_DIR = 0x12, CMD_LUZ_OFF = 0x03;
static const uint8_t  CMD_LUZ_LARANJA = 0x13, CMD_LUZ_VERMELHO = 0x23, CMD_LUZ_PISCANDO = 0x33;
static const int      TX433_SIMB = 41;
static rmt_data_t     tx433Simb[TX433_SIMB * TX433_REPET];
// Buzina: 32 bits [00 9F 1x cmd], curto 352 / longo 920 us, 1224 us entre repeticoes
static const uint16_t BUZ_CURTO = 352, BUZ_LONGO = 920, BUZ_INTERVALO = 1224;
static const uint32_t BUZ_EXT_ID  = 0x009F1D;     // buzina externa pareada com esta identidade
static const uint32_t CONTROLE_ID = 0x009F1C;     // o controle (entrada)
static const uint32_t TESTE433_ID = 0x009F1E;     // rajadas de teste (medidor_433)
static bool     tx433Ok = false;
static uint32_t tx433LivreEm = 0;                 // radio livre a partir de (espacamento por tempo)
static volatile bool    tx433Pend = false;  static volatile uint8_t tx433Cmd = 0;
static volatile bool    buzExtPend = false; static volatile uint8_t buzExtCmd = 0;
static bool     tx433Teste = false;
static uint8_t  tx433TesteSeq = 0;

enum { LUZ_OFF = 0, LUZ_LARANJA = 1, LUZ_VERMELHO = 2, LUZ_PISCANDO = 3 };
static const uint8_t LUZ_CMD[4] = { CMD_LUZ_OFF, CMD_LUZ_LARANJA, CMD_LUZ_VERMELHO, CMD_LUZ_PISCANDO };
static const char*   LUZ_NOME[4] = { "apagado", "laranja", "vermelho", "piscando" };
static int  luzBase = LUZ_OFF;            // modo "parado" das lanternas (salvo)
static int  piscaAtivo = 0;               // 0 nenhum, 1 esquerda, 2 direita

static const float    FREIO_LIGA_A = 2.0f, FREIO_DESLIGA_A = 0.8f, FREIO_VEL_MIN = 3.0f;
static const uint32_t FREIO_MIN_MS = 1000;
static bool     freioAtivo = false;
static uint32_t freioTesteAte = 0;

static void tx433Montar(rmt_data_t* s, uint8_t cmd) {
  uint8_t b[5] = { TX433_IDENT[0], TX433_IDENT[1], TX433_IDENT[2], cmd, (uint8_t)(cmd ^ 0x05) };
  int k = 0;
  for (int by = 0; by < 5; by++)
    for (int i = 7; i >= 0; i--) {
      bool um = (b[by] >> i) & 1;
      s[k].level0 = 1; s[k].duration0 = um ? TX433_LONGO : TX433_CURTO;
      s[k].level1 = 0; s[k].duration1 = um ? TX433_CURTO : TX433_LONGO;
      k++;
    }
  s[k].level0 = 1; s[k].duration0 = TX433_CURTO;
  s[k].level1 = 0; s[k].duration1 = TX433_SILENCIO;
}
static void tx433Enviar(uint8_t cmd) { tx433Cmd = cmd; tx433Pend = true; }   // fila de 1 (o ultimo ganha)
static void tx433Loop() {
  if (!tx433Pend || !tx433Ok || millis() < tx433LivreEm) return;
  tx433Pend = false;
  uint8_t cmd = tx433Cmd;
  for (int r = 0; r < TX433_REPET; r++) tx433Montar(&tx433Simb[r * TX433_SIMB], cmd);
  rmtWriteAsync(TX433_PIN, tx433Simb, TX433_SIMB * TX433_REPET);
  tx433LivreEm = millis() + (uint32_t)TX433_REPET * 63 + 60;
  Serial.printf("[433] 3C 24 06 %02X %02X x%d\n", cmd, cmd ^ 0x05, TX433_REPET);
}

// Bits crus no formato da buzina (1 a 10 digitos hexa)
static void tx433Raw(const char* hex, uint16_t curto, uint16_t longo, bool falar) {
  if (curto < 100 || curto > 2000 || longo < 100 || longo > 5000) { Serial.println("433 raw: tempos fora da faixa"); return; }
  int nd = strlen(hex);
  if (nd < 1 || nd > 10) { Serial.println("433 raw: use de 1 a 10 digitos hexa"); return; }
  if (!tx433Ok) { Serial.println("433: sem RMT"); return; }
  if (millis() < tx433LivreEm) { Serial.println("433: radio ocupado, tente de novo"); return; }
  int k = 0;
  for (int r = 0; r < TX433_REPET; r++) {
    for (int d = 0; d < nd; d++) {
      char c = hex[d];
      int val = (c >= '0' && c <= '9') ? c - '0' : (c >= 'a' && c <= 'f') ? c - 'a' + 10 : (c >= 'A' && c <= 'F') ? c - 'A' + 10 : -1;
      if (val < 0) { Serial.printf("433 raw: '%c' nao e hexa\n", c); return; }
      for (int i = 3; i >= 0; i--) {
        bool um = (val >> i) & 1;
        tx433Simb[k].level0 = 1; tx433Simb[k].duration0 = um ? longo : curto;
        tx433Simb[k].level1 = 0; tx433Simb[k].duration1 = um ? curto : longo;
        k++;
      }
    }
    tx433Simb[k].level0 = 1; tx433Simb[k].duration0 = curto;
    tx433Simb[k].level1 = 0; tx433Simb[k].duration1 = BUZ_INTERVALO;
    k++;
  }
  rmtWriteAsync(TX433_PIN, tx433Simb, k);
  uint32_t quadroUs = (uint32_t)nd * 4 * (curto + longo) + curto + BUZ_INTERVALO;
  tx433LivreEm = millis() + quadroUs * TX433_REPET / 1000 + 60;
  if (falar) Serial.printf("[433] raw %s x%d\n", hex, TX433_REPET);
}

static void buzExtEnviar(uint8_t cmd) { buzExtCmd = cmd; buzExtPend = true; }
static void buzExtLoop() {
  if (!buzExtPend || !tx433Ok || millis() < tx433LivreEm) return;
  buzExtPend = false;
  char hx[12];
  snprintf(hx, sizeof(hx), "%06lX%02X", (unsigned long)BUZ_EXT_ID, buzExtCmd);
  tx433Raw(hx, BUZ_CURTO, BUZ_LONGO, true);
}
static void tx433TesteLoop() {           // '433 teste': rajadas para o medidor_433
  static uint32_t ultimo = 0;
  if (!tx433Teste || !tx433Ok || tx433Pend || buzExtPend) return;
  if (millis() < tx433LivreEm || millis() - ultimo < 800) return;
  ultimo = millis();
  char hx[12];
  snprintf(hx, sizeof(hx), "%06lX%02X", (unsigned long)TESTE433_ID, tx433TesteSeq++);
  tx433Raw(hx, BUZ_CURTO, BUZ_LONGO, false);
}

// ---- receptor: decodifica o controle da buzina borda a borda ----
static volatile uint32_t rxCodigo = 0, rxContador = 0;
static const uint16_t RX_CURTO_MIN = 200, RX_CURTO_MAX = 600, RX_LONGO_MIN = 700, RX_LONGO_MAX = 1150;
static const uint32_t RX_SINC_MIN = 1000, RX_SINC_MAX = 20000;
void IRAM_ATTR rx433ISR() {
  static uint32_t tAnt = 0, bits = 0, altoAnt = 0;
  static int nb = -1;
  uint32_t agora = micros();
  uint32_t d = agora - tAnt;
  tAnt = agora;
  bool eraAlto = !digitalRead(RX433_PIN);
  if (eraAlto) {
    altoAnt = d;
    bool ok = (d >= RX_CURTO_MIN && d <= RX_CURTO_MAX) || (d >= RX_LONGO_MIN && d <= RX_LONGO_MAX);
    if (!ok) nb = -1;
    return;
  }
  if (d >= RX_SINC_MIN && d <= RX_SINC_MAX) { nb = 0; bits = 0; return; }
  if (nb < 0) return;
  bool hCurto = altoAnt <= RX_CURTO_MAX, lCurto = d >= RX_CURTO_MIN && d <= RX_CURTO_MAX;
  bool lLongo = d >= RX_LONGO_MIN && d <= RX_LONGO_MAX;
  if (hCurto && lLongo)       bits = bits << 1;
  else if (!hCurto && lCurto) bits = (bits << 1) | 1;
  else { nb = -1; return; }
  if (++nb == 32) { rxCodigo = bits; rxContador++; nb = -1; }
}

// ---- logica das lanternas: pisca de curva > freio > modo base ----
static void luzAplicarAtual() {
  if (piscaAtivo) return;
  tx433Enviar(freioAtivo ? CMD_LUZ_VERMELHO : LUZ_CMD[luzBase]);
}
static void luzSetBase(int modo) {
  luzBase = modo;
  prefs.begin("c3cfg", false); prefs.putInt("luz_base", luzBase); prefs.end();
  luzAplicarAtual();
  Serial.printf("[luz] base: %s\n", LUZ_NOME[modo]);
}
static void piscaToggle(int lado) {        // apertar de novo volta ao modo base (ou vermelho, freando)
  if (piscaAtivo == lado) { piscaAtivo = 0; luzAplicarAtual(); Serial.println("[luz] pisca off"); }
  else { piscaAtivo = lado; tx433Enviar(lado == 1 ? CMD_PISCA_ESQ : CMD_PISCA_DIR); Serial.printf("[luz] pisca %s\n", lado == 1 ? "esquerda" : "direita"); }
}

static void freioLoop() {
  static uint32_t ultAmostra = 0, ligouEm = 0;
  static int calmas = 0;
  bool novo = freioAtivo;
  if (millis() < freioTesteAte) novo = true;
  else if (!FREIO_AUTO || msSemDados() > 2000) novo = false;
  else if (wd.lastUpdate != ultAmostra) {
    ultAmostra = wd.lastUpdate;
    bool freando = wd.current < -FREIO_LIGA_A && wd.speed > FREIO_VEL_MIN;
    bool solto = wd.current > -FREIO_DESLIGA_A || wd.speed < FREIO_VEL_MIN;
    if (freando) { novo = true; calmas = 0; }
    else if (solto) calmas++;
    else calmas = 0;
    if (freioAtivo && !freando && calmas >= 2 && millis() - ligouEm > FREIO_MIN_MS) novo = false;
  }
  if (novo == freioAtivo) return;
  freioAtivo = novo;
  if (novo) ligouEm = millis(); else freioTesteAte = 0;
  Serial.printf("[freio] %s (%.1f A, %.0f km/h)\n", novo ? "ACENDE" : "apaga", wd.current, wd.speed);
  luzAplicarAtual();
}

// ---- controle 433 -> acoes ----
// Acoes por 433 esperam o controle PARAR de transmitir (senao embaralha no ar); a buzina
// da roda (Bluetooth) sai na hora. 2 quadros iguais = valido; uma vez por aperto.
static bool rx433UsaRadio(uint8_t cmd) { return cmd == 0x99 || cmd == 0xCC || cmd == 0x33 || cmd == 0x55; }
static void rx433Acao(uint32_t cod) {
  uint8_t cmd = cod & 0xFF;
  evBotao = cmd; evSeq++;                        // o display mostra (corneta acende etc.)
  switch (cmd) {
    case 0xAA: Serial.println("[433 rx] buzina da roda"); sendKs(0x88, 0, 0, 0, 0); break;
    case 0x99: piscaToggle(1); break;
    case 0xCC: piscaToggle(2); break;
    case 0x33: Serial.println("[433 rx] buzina externa"); buzExtEnviar(0xAA); break;
    case 0x55: Serial.println("[433 rx] desliga alarme da buzina externa"); buzExtEnviar(0x33); break;
    default:   Serial.printf("[433 rx] botao %02X sem funcao\n", cmd); break;
  }
}
static const uint32_t RX_SOLTOU_MS = 80;
static void rx433Loop() {
  static uint32_t visto = 0, ultimo = 0, tUltimo = 0, tPrimeiro = 0, pendente = 0;
  static int repet = 0;
  static bool agiu = false;
  if (pendente && millis() - tUltimo > RX_SOLTOU_MS) {
    uint32_t p = pendente; pendente = 0;
    Serial.printf("[433 rx] controle transmitiu %lu ms\n", (unsigned long)(tUltimo - tPrimeiro));
    rx433Acao(p);
  }
  uint32_t c = rxContador;
  if (c == visto) return;
  visto = c;
  uint32_t cod = rxCodigo;
  if ((cod >> 8) != CONTROLE_ID) return;
  if (cod == ultimo && millis() - tUltimo < 300) repet++;
  else { ultimo = cod; repet = 1; agiu = false; tPrimeiro = millis(); }
  tUltimo = millis();
  if (!agiu && repet >= 2) {
    agiu = true;
    if (rx433UsaRadio(cod & 0xFF)) pendente = cod;
    else rx433Acao(cod);
  }
}

static void radio433Setup() {
  tx433Ok = rmtInit(TX433_PIN, RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 1000000);   // 1 tick = 1 us
  Serial.printf("433 tx: %s (GPIO%d)\n", tx433Ok ? "ok" : "ERRO ao iniciar o RMT", TX433_PIN);
  pinMode(RX433_PIN, INPUT);
  attachInterrupt(digitalPinToInterrupt(RX433_PIN), rx433ISR, CHANGE);
  Serial.printf("433 rx: escutando o controle no GPIO%d\n", RX433_PIN);
  prefs.begin("c3cfg", true);
  luzBase = prefs.getInt("luz_base", LUZ_OFF);
  prefs.end();
  if (luzBase != LUZ_OFF) { tx433Enviar(LUZ_CMD[luzBase]); Serial.printf("433: luz base %s\n", LUZ_NOME[luzBase]); }
}

// ================= FITAS DE LED DA RODA (etapa 4) =================
// WS2812 (ordem G R B), 5 V, ~721 kHz na roda; aqui usamos os tempos padrao (800 kHz).
enum { FITA_TOPO = 0, FITA_TRAS_E, FITA_TRAS_D, FITA_FAROL_E, FITA_FAROL_D, N_FITAS };
static const int   FITA_PINO[N_FITAS] = { 1, 21, 3, 0, 2 };    // placa v2: J5, J3, J7, J4, J6 (v1: 5, 6, 7, 10, 20)
static const int   FITA_NPX[N_FITAS]  = { 64, 23, 23, 16, 16 };
static const char* FITA_NOME[N_FITAS] = { "topo", "traseira esq", "traseira dir", "farol esq", "farol dir" };
static const int   FITA_MAXPX = 64;
enum { LED_OFF = 0, LED_FIXA = 1, LED_RESPIRA = 2, LED_ARCOIRIS = 3, LED_AUTO = 4, LED_TRACEJADO = 5, LED_NMODOS = 6 };
static const char* LED_NOME[LED_NMODOS] = { "apagado", "cor fixa", "respirando", "arco-iris", "auto", "tracejado" };
// tracejado: blocos andando de frente para tras, maiores e mais rapidos com a velocidade.
// Numeros ajustados no laboratorio_efeitos (09/12). ledTracArco: blocos coloridos (arco-iris) ou na cor escolhida.
// ledAutoTrac: no modo auto, andando = tracejado (senao arco-iris). Parado continua respirando.
static bool    ledTracArco = false, ledAutoTrac = true;
static const float TR_BLOCO_MIN = 5.5f, TR_BLOCO_MAX = 24.0f;   // px (parado .. a partir de TR_RAPIDO)
static const float TR_ESPACO_MIN = 4.0f, TR_ESPACO_MAX = 6.5f;  // px
static const float TR_FADE_FRENTE = 0.10f, TR_FADE_TRAS = 0.90f; // fracao do bloco (borda que vai na frente / rastro)
static const float TR_FUNDO = 0.05f;                            // brilho entre os blocos
static const float TR_ANDA = 1.0f, TR_ANDA_KMH = 1.2f;          // px/s parado + px/s por km/h
static const float TR_RAPIDO = 35.0f;                           // km/h em que bloco/espaco chegam ao maximo
static const bool  TR_TRAS_PARA_FRENTE = false;
static int     ledModo = LED_AUTO;
static uint8_t ledCor[3] = { 0x4E, 0x00, 0x8F };     // R G B (o violeta da roda)
static int     ledBrilho = 40;                        // % (maximo 80)
static bool    ledPiscas = true, ledFreio = true;
// paleta da tela do display: 0 vermelho 1 laranja 2 amarelo 3 verde 4 ciano 5 azul 6 violeta 7 branco
static const uint8_t LED_PAL[8][3] = { {255,0,0}, {255,90,0}, {255,200,0}, {0,255,0}, {0,255,200}, {0,0,255}, {0x4E,0,0x8F}, {200,200,200} };
static const int LED_BRILHO_MAX = 80;                // era 60; o limite de corrente abaixo continua valendo
static const int LED_MA_MAX = 2500;                   // limite de corrente estimada (mA) no 5 V da roda
static const uint32_t FREIO_PISCA_MS = 120;           // freio nas fitas: 120 ms aceso / 120 ms apagado
static const int FREIO_TOPO_DE = 25, FREIO_TOPO_ATE = 38;   // trecho de tras do "U" do topo (ajustado no mono, 01/11)
static uint8_t fitaPx[N_FITAS][FITA_MAXPX][3];        // R G B de cada pixel
static rmt_data_t fitaSimb[FITA_MAXPX * 24];          // so uma fita por vez no fio
static bool    fitasOk = false;
static int     fitaSinal = -1;                        // sinal do canal RMT na matriz de GPIO
static bool    fitaRevezar = false;                   // da para trocar o pino do canal (5 fitas)?
static int     ledTeste = -1;                         // 'led teste': qual fita esta com o pixel 0 aceso

static void fitaGuardar() {
  prefs.begin("c3cfg", false);
  prefs.putInt("led_modo", ledModo); prefs.putInt("led_brilho", ledBrilho);
  prefs.putBytes("led_cor", ledCor, 3);
  prefs.putBool("led_piscas", ledPiscas); prefs.putBool("led_freio", ledFreio);
  prefs.putBool("led_trarco", ledTracArco); prefs.putBool("led_autotr", ledAutoTrac);
  prefs.end();
}

// Liga a saida do canal RMT so no pino da fita 'f'; as outras ficam em 0 (repouso).
static void fitaRotear(int f) {
  for (int i = 0; i < N_FITAS; i++) {
    if (i == f) esp_rom_gpio_connect_out_signal(FITA_PINO[i], fitaSinal, false, false);
    else { esp_rom_gpio_connect_out_signal(FITA_PINO[i], SIG_GPIO_OUT_IDX, false, false); digitalWrite(FITA_PINO[i], LOW); }
  }
}

static void fitasSetup() {
  for (int i = 0; i < N_FITAS; i++) { pinMode(FITA_PINO[i], OUTPUT); digitalWrite(FITA_PINO[i], LOW); }
  // o canal e criado no pino da 1a fita (o 433 ja pegou o outro canal no radio433Setup)
  if (!rmtInit(FITA_PINO[0], RMT_TX_MODE, RMT_MEM_NUM_BLOCKS_1, 10000000)) {   // 100 ns por tick
    Serial.println("fitas: ERRO ao iniciar o RMT"); return;
  }
  fitaSinal = REG_GET_FIELD(GPIO_FUNC0_OUT_SEL_CFG_REG + FITA_PINO[0] * 4, GPIO_FUNC0_OUT_SEL);
  fitaRevezar = (fitaSinal == RMT_SIG_OUT0_IDX || fitaSinal == RMT_SIG_OUT1_IDX);
  fitasOk = true;
  Serial.printf("fitas: RMT no sinal %d (%s)\n", fitaSinal, fitaRevezar ? "ok, revezando 5 pinos" : "INESPERADO - so a fita do topo");
  prefs.begin("c3cfg", true);
  ledModo = prefs.getInt("led_modo", LED_AUTO);
  ledBrilho = prefs.getInt("led_brilho", 40);
  if (prefs.getBytesLength("led_cor") == 3) prefs.getBytes("led_cor", ledCor, 3);
  ledPiscas = prefs.getBool("led_piscas", true);
  ledFreio = prefs.getBool("led_freio", true);
  ledTracArco = prefs.getBool("led_trarco", false);
  ledAutoTrac = prefs.getBool("led_autotr", true);
  prefs.end();
  if (ledModo < 0 || ledModo >= LED_NMODOS) ledModo = LED_AUTO;
  if (ledBrilho < 0 || ledBrilho > LED_BRILHO_MAX) ledBrilho = 40;
}

static void corRoda(uint8_t pos, uint8_t* c) {        // arco-iris 0-255 -> R G B
  if (pos < 85)       { c[0] = 255 - pos * 3; c[1] = pos * 3; c[2] = 0; }
  else if (pos < 170) { pos -= 85;  c[0] = 0; c[1] = 255 - pos * 3; c[2] = pos * 3; }
  else                { pos -= 170; c[0] = pos * 3; c[1] = 0; c[2] = 255 - pos * 3; }
}
static void pxSet(int f, int i, uint8_t r, uint8_t g, uint8_t b) {
  if (i < 0 || i >= FITA_NPX[f]) return;
  fitaPx[f][i][0] = r; fitaPx[f][i][1] = g; fitaPx[f][i][2] = b;
}

// ---- tracejado ----
// A posicao e guardada em "blocos andados" (trFase), nao em pixels: quando a velocidade muda o
// tamanho dos blocos, eles so esticam/encolhem, sem pular de lugar.
static float fitaSimAlvo = NAN, fitaSimV = 0;         // "som sim N" / "led sim N": velocidade de teste (NAN = da roda)
static float trFase = 0, trL = 6, trP = 10;            // fase (blocos), bloco e periodo (px) do quadro atual
static float suave(float k) { return k <= 0 ? 0 : k >= 1 ? 1 : k * k * (3 - 2 * k); }
static void tracPreparar(float v, float dt) {
  float f = min(v / TR_RAPIDO, 1.0f);
  trL = TR_BLOCO_MIN + (TR_BLOCO_MAX - TR_BLOCO_MIN) * f;
  trP = max(trL + TR_ESPACO_MIN + (TR_ESPACO_MAX - TR_ESPACO_MIN) * f, 1.0f);
  trFase += (TR_ANDA + TR_ANDA_KMH * v) * dt / trP * (TR_TRAS_PARA_FRENTE ? -1 : 1);
  trFase -= floorf(trFase / 256.0f) * 256.0f;          // a cada 256 blocos a cor do arco-iris repete (37*256)
}
static void tracCor(float x, uint8_t* c) {             // x = posicao ao longo do mono (0 = frente)
  float q = x / trP - trFase, blk = floorf(q), ph = (q - blk) * trP;
  float k = 0;
  if (ph < trL) {
    float eF = TR_FADE_FRENTE * trL, eT = TR_FADE_TRAS * trL;
    float sc = (eF + eT > trL) ? trL / (eF + eT) : 1;
    eF = max(eF * sc, 0.001f); eT = max(eT * sc, 0.001f);
    float dA = trL - ph - 0.5f, dB = ph + 0.5f;        // ate a borda de x maior / de x menor
    float dF = TR_TRAS_PARA_FRENTE ? dB : dA, dT = TR_TRAS_PARA_FRENTE ? dA : dB;
    k = suave(min(1.0f, min(dF / eF, dT / eT)));
  }
  uint8_t base[3];
  if (ledTracArco) corRoda((uint8_t)((int)blk * 37), base); else memcpy(base, ledCor, 3);
  float m = TR_FUNDO + (1 - TR_FUNDO) * k;
  for (int j = 0; j < 3; j++) c[j] = (uint8_t)(base[j] * m + 0.5f);
}

// Monta o quadro de todas as fitas: efeito base + freio + piscas por cima
static void fitasDesenhar() {
  uint32_t t = millis();
  static uint32_t tAnt = 0;
  float dt = min((t - tAnt) / 1000.0f, 0.1f); tAnt = t;
  float v = msSemDados() < 2000 ? fabsf(wd.speed) : 0;
  if (!isnan(fitaSimAlvo)) {                            // simulacao: sobe/desce como o som (7 km/h/s acelerando, 18 freando)
    float d = fitaSimAlvo - fitaSimV, passo = (d > 0 ? 7.0f : 18.0f) * dt;
    fitaSimV = fabsf(d) <= passo ? fitaSimAlvo : fitaSimV + (d > 0 ? passo : -passo);
    v = fitaSimV;
  } else fitaSimV = v;
  int modo = ledModo;
  if (modo == LED_AUTO) modo = v > 3 ? (ledAutoTrac ? LED_TRACEJADO : LED_ARCOIRIS) : LED_RESPIRA;
  if (modo == LED_TRACEJADO) tracPreparar(v, dt);
  // posicao "continua" ao longo do mono, para o arco-iris passar de uma fita a outra
  for (int f = 0; f < N_FITAS; f++)
    for (int j = 0; j < FITA_NPX[f]; j++) {
      uint8_t c[3] = {0, 0, 0};
      // simetria: o farol direito gira ao contrario do esquerdo, e cada par esq/dir usa a mesma cor
      int i = (f == FITA_FAROL_D) ? (FITA_NPX[f] - j) % FITA_NPX[f] : j;
      int fc = (f == FITA_TRAS_D) ? FITA_TRAS_E : (f == FITA_FAROL_D) ? FITA_FAROL_E : f;
      switch (modo) {
        case LED_FIXA: memcpy(c, ledCor, 3); break;
        case LED_RESPIRA: {
          float k = (1 - cosf(t * 0.0025f)) / 2;
          for (int j = 0; j < 3; j++) c[j] = (uint8_t)(ledCor[j] * k);
          break;
        }
        case LED_ARCOIRIS: corRoda((uint8_t)(i * 10 + t / 8 + fc * 40), c); break;
        case LED_TRACEJADO: {                          // topo: as duas metades do U andam de frente para tras
          float x = (f == FITA_TOPO) ? (i < 32 ? i : 63 - i) : (f == FITA_TRAS_E || f == FITA_TRAS_D) ? 32 + i : i;
          tracCor(x, c); break;
        }
        default: break;
      }
      pxSet(f, j, c[0], c[1], c[2]);
    }
  // ---- luz de freio: traseiras inteiras + o trecho de tras do "U" do topo ----
  // PISCANDO (FREIO_PISCA_MS aceso / apagado) para chamar mais atencao que o vermelho parado.
  if (ledFreio && freioAtivo) {
    bool aceso = (t / FREIO_PISCA_MS) % 2 == 0;
    uint8_t r = aceso ? 255 : 0;
    for (int i = 0; i < FITA_NPX[FITA_TRAS_E]; i++) { pxSet(FITA_TRAS_E, i, r, 0, 0); pxSet(FITA_TRAS_D, i, r, 0, 0); }
    for (int i = FREIO_TOPO_DE; i <= FREIO_TOPO_ATE; i++) pxSet(FITA_TOPO, i, r, 0, 0);
  }
  // ---- piscas: laranja "escorrendo" de cima para baixo na traseira do lado,
  //      a metade do topo daquele lado correndo para tras, e o anel do farol piscando ----
  if (ledPiscas && piscaAtivo) {
    bool esq = piscaAtivo == 1;
    uint32_t fase = t % 700;                       // ciclo de 0,7 s: 0,5 s enchendo + 0,2 s apagado
    bool aceso = fase < 500;
    int f = esq ? FITA_TRAS_E : FITA_TRAS_D;
    int n = aceso ? (int)(fase * (FITA_NPX[f] + 1) / 500) : 0;
    for (int i = 0; i < FITA_NPX[f]; i++) { if (i < n) pxSet(f, i, 255, 90, 0); else pxSet(f, i, 0, 0, 0); }
    // topo: lado esquerdo = pixels 0..31 (frente -> tras); lado direito = 63..32 (frente -> tras)
    int nt = aceso ? (int)(fase * 33 / 500) : 0;
    for (int k = 0; k < 32; k++) {
      int i = esq ? k : 63 - k;
      if (k < nt) pxSet(FITA_TOPO, i, 255, 90, 0); else pxSet(FITA_TOPO, i, 0, 0, 0);
    }
    int fr = esq ? FITA_FAROL_E : FITA_FAROL_D;
    for (int i = 0; i < FITA_NPX[fr]; i++) { if (aceso) pxSet(fr, i, 255, 90, 0); else pxSet(fr, i, 0, 0, 0); }
  }
  // ---- 'led teste': so o pixel 0 da fita em teste, em branco ----
  if (ledTeste >= 0) {
    for (int f = 0; f < N_FITAS; f++) for (int i = 0; i < FITA_NPX[f]; i++) pxSet(f, i, 0, 0, 0);
    pxSet(ledTeste, 0, 255, 255, 255);
  }
}

// Manda uma fita por vez, sem travar o loop: escreve (assincrono) e so troca de
// pino depois do tempo do quadro + o reset (o mesmo truque de tempo do 433).
static void fitasLoop() {
  static uint32_t livreEmUs = 0, ultQuadro = 0;
  static int prox = -1;                 // -1 = montar quadro novo
  static uint32_t ultTesteTroca = 0;
  if (!fitasOk) return;
  uint32_t agoraUs = micros();
  if ((int32_t)(agoraUs - livreEmUs) < 0) return;
  if (prox < 0) {
    if (millis() - ultQuadro < 25) return;          // ~40 quadros/s
    ultQuadro = millis();
    if (ledTeste >= 0 && millis() - ultTesteTroca > 1500) { ultTesteTroca = millis(); ledTeste = (ledTeste + 1) % N_FITAS;
      Serial.printf("[led teste] pixel 0 aceso: %s (GPIO%d)\n", FITA_NOME[ledTeste], FITA_PINO[ledTeste]); }
    fitasDesenhar();
    prox = 0;
  }
  int f = prox;
  if (!fitaRevezar && f != 0) { prox = -1; return; }   // sem revezar: so a fita do topo (pino original)
  // brilho geral + limite de corrente estimada (~20 mA por cor no maximo)
  static int escala = 255;
  if (f == 0) {
    uint32_t soma = 0;
    for (int g = 0; g < N_FITAS; g++) for (int i = 0; i < FITA_NPX[g]; i++)
      soma += fitaPx[g][i][0] + fitaPx[g][i][1] + fitaPx[g][i][2];
    int br = ledBrilho * 255 / 100;
    if (freioAtivo && ledFreio) br = LED_BRILHO_MAX * 255 / 100;     // freio sempre forte
    uint32_t ma = soma * br / 255 * 20 / 255;
    escala = (ma > (uint32_t)LED_MA_MAX) ? br * LED_MA_MAX / (int)ma : br;
  }
  int k = 0;
  for (int i = 0; i < FITA_NPX[f]; i++) {
    uint8_t c[3] = { fitaPx[f][i][1], fitaPx[f][i][0], fitaPx[f][i][2] };   // G R B
    for (int j = 0; j < 3; j++) {
      uint8_t v = (uint16_t)c[j] * escala / 255;
      for (int b = 7; b >= 0; b--) {
        bool um = (v >> b) & 1;
        fitaSimb[k].level0 = 1; fitaSimb[k].duration0 = um ? 8 : 4;    // 800/400 ns alto
        fitaSimb[k].level1 = 0; fitaSimb[k].duration1 = um ? 4 : 8;    // 400/800 ns baixo
        k++;
      }
    }
  }
  if (fitaRevezar) fitaRotear(f);
  rmtWriteAsync(FITA_PINO[0], fitaSimb, k);
  livreEmUs = micros() + (uint32_t)k * 12 / 10 + 350;   // 1,2 us por bit + reset (>= 280 us) + folga
  prox = (f + 1 < N_FITAS) ? f + 1 : -1;
}

static void ledComando(const String& resto) {          // "modo 3", "cor 255 0 0", "brilho 30", ...
  String a = resto; a.trim();
  if (a.startsWith("modo")) { int m = a.substring(4).toInt(); if (m >= 0 && m < LED_NMODOS) ledModo = m; }
  else if (a == "blocos arco" || a == "blocos cor") ledTracArco = a.endsWith("arco");
  else if (a.startsWith("sim")) {                       // so as fitas (o som continua na roda)
    String v = a.substring(3); v.trim();
    if (v == "off" || v == "") { fitaSimAlvo = NAN; Serial.println("[led] velocidade: da roda"); }
    else { fitaSimAlvo = v.toFloat(); Serial.printf("[led] simulando %.0f km/h nas fitas (led sim off = volta para a roda)\n", fitaSimAlvo); }
    return;
  }
  else if (a == "auto tracejado" || a == "auto arcoiris") ledAutoTrac = a.endsWith("tracejado");
  else if (a.startsWith("cor")) {
    int r = 0, g = 0, b = 0;
    if (sscanf(a.c_str() + 3, "%d %d %d", &r, &g, &b) == 3) { ledCor[0] = r; ledCor[1] = g; ledCor[2] = b; if (ledModo == LED_OFF) ledModo = LED_FIXA; }
  }
  else if (a.startsWith("brilho")) { int v = a.substring(6).toInt(); ledBrilho = constrain(v, 0, LED_BRILHO_MAX); }
  else if (a == "off") ledModo = LED_OFF;
  else if (a == "piscas on" || a == "piscas off") ledPiscas = a.endsWith("on");
  else if (a == "freio on" || a == "freio off") ledFreio = a.endsWith("on");
  else if (a == "teste") { ledTeste = ledTeste < 0 ? 0 : -1; Serial.printf("[led teste] %s\n", ledTeste < 0 ? "fim" : "pixel 0 de cada fita, uma por vez"); return; }
  else if (a.length()) { Serial.println("use: led modo 0-5 (5 = tracejado) | led blocos arco/cor | led sim N/off | led auto tracejado/arcoiris | led cor R G B | led brilho 0-80 | led off | led piscas on/off | led freio on/off | led teste"); return; }
  if (a.length()) fitaGuardar();
  Serial.printf("[led] modo %d (%s) | cor %d %d %d | brilho %d%% | piscas %s | freio %s | blocos %s | auto andando: %s | %s\n",
                ledModo, LED_NOME[ledModo], ledCor[0], ledCor[1], ledCor[2], ledBrilho, ledPiscas ? "on" : "off",
                ledFreio ? "on" : "off", ledTracArco ? "arco-iris" : "na cor", ledAutoTrac ? "tracejado" : "arco-iris",
                fitasOk ? "ok" : "sem RMT");
}

// ================= Som (v2): ajustes guardados + comandos =================
static bool somLigado = false, somPneu = true, somEstouros = true;
static int somMotor = 0, somVol = 70;
static uint32_t somSoltaEm = 0;                  // "som buz N" pelo Serial: solta sozinha depois
static void somGuardar() {
  prefs.begin("c3som", false);
  prefs.putBool("ligado", somLigado); prefs.putInt("motor", somMotor); prefs.putInt("vol", somVol);
  prefs.putBool("pneu", somPneu); prefs.putBool("estouros", somEstouros);
  prefs.end();
}
static void somSetup() {
  prefs.begin("c3som", true);
  somLigado = prefs.getBool("ligado", false); somMotor = prefs.getInt("motor", 0); somVol = prefs.getInt("vol", 70);
  somPneu = prefs.getBool("pneu", true); somEstouros = prefs.getBool("estouros", true);
  prefs.end();
  bool ok = som::begin(20, 10, 7, 6);        // BCK, DIN, LCK, AMP_EN (placa v2)
  Serial.printf("som: %s (I2S BCK20 DIN10 LCK7, AMP_EN GPIO6) | motor %d | vol %d%% | %s\n", ok ? "ok" : "ERRO no I2S",
                somMotor, somVol, somLigado ? "LIGADO" : "desligado");
  som::motor(somMotor); som::volume(somVol); som::pneu(somPneu); som::estouros(somEstouros);
  if (somLigado) som::ligar(true);
}
static void somLoop() {
  if (somSoltaEm && millis() > somSoltaEm) { somSoltaEm = 0; som::buzina(0, false); }
}
static const char* SOM_MOTOR_NOME[4] = { "Eletrico VESS", "Harley estudio", "A Maquina", "V8 americano" };
static void somComando(String a) {
  a.trim(); a.toLowerCase();
  if (a == "on" || a == "off") { somLigado = a == "on"; som::ligar(somLigado); somGuardar(); }
  else if (a.startsWith("motor")) {
    String m = a.substring(5); m.trim();
    int id = (m == "vess") ? 0 : (m == "harley") ? 1 : (m == "maquina") ? 2 : (m == "v8") ? 3 : m.toInt();
    if (id >= 0 && id <= 3) { somMotor = id; som::motor(id); somGuardar(); }
  }
  else if (a.startsWith("vol")) { somVol = constrain(a.substring(3).toInt(), 0, 100); som::volume(somVol); somGuardar(); }
  else if (a.startsWith("buz")) {
    int i = a.substring(3).toInt();
    if (i >= 0 && i <= 8) { som::buzina(i, true); somSoltaEm = millis() + 400;
      Serial.printf("[som] buzina %d: %s\n", i, som::BUZINAS[i].nome); }
    return;
  }
  else if (a == "pneu on" || a == "pneu off") { somPneu = a.endsWith("on"); som::pneu(somPneu); somGuardar(); }
  else if (a == "estouros on" || a == "estouros off") { somEstouros = a.endsWith("on"); som::estouros(somEstouros); somGuardar(); }
  else if (a.startsWith("sim")) {
    String v = a.substring(3); v.trim();
    if (v == "off" || v == "") { som::simular(NAN); fitaSimAlvo = NAN; Serial.println("[som] velocidade: da roda (som e fitas)"); }
    else { som::simular(v.toFloat()); fitaSimAlvo = v.toFloat(); Serial.printf("[som] simulando %.0f km/h no som e nas fitas (som sim off = volta para a roda)\n", v.toFloat()); }
    return;
  }
  else if (a.length()) {
    Serial.println("use: som | som on/off | som motor 0/1/2/3 (vess/harley/maquina/v8) | som vol 0-100 | som buz 0-8 | som pneu on/off");
    Serial.println("     som estouros on/off | som sim <km/h> | som sim off");
    Serial.println("     buzinas: 0 Ahooga 1 Carro antigo 2 Mustang 3 Mega 4 Trem 5 Fon-fon 6 Bicicleta 7 Fon-fon 2 tons 8 Cachorro");
    return;
  }
  delay(30);                                    // da tempo da tarefa do som aplicar antes de mostrar
  Serial.printf("[som] %s | motor %d (%s) | vol %d%% | pneu %s | estouros %s | tocando %s | %.1f km/h | %.0f %s | CPU do som %lu%%\n",
                som::estLigado ? "LIGADO" : "desligado", som::estMotor, SOM_MOTOR_NOME[som::estMotor % 4], som::estVol,
                somPneu ? "on" : "off", somEstouros ? "on" : "off", som::estTocando ? "sim" : "nao", (float)som::estV,
                (float)som::estRpm, (som::estMotor == 1 || som::estMotor == 3) ? "rpm" : "%", (unsigned long)som::estCarga);
  Serial.printf("[som] dados da roda chegando a cada %.0f ms (media)\n", som::estIntervalo * 1000.0f);
}

// =====================================================================
// CONTROLE BLE DE DEDO (anel HID: J6, lilas, JX-11pro, S29...) - configuravel
// O C3 conecta no controle como "celular", recebe os pacotes HID e transforma cada
// gesto num EVENTO: a assinatura (hash) do primeiro pacote da rajada. Cada controle
// manda codigos diferentes para clique e longo, entao assinatura diferente = comando
// diferente. Uma tabela evento -> acao fica na memoria (prefs "c3ctrl").
//   ctrl                  estado, tabela e lista de acoes
//   ctrl parear           aceita o PROXIMO controle HID que aparecer (tire ele do celular)
//   ctrl aprende <acao>   aperte o botao no controle em ate 20 s -> grava
//   ctrl apaga <acao> | ctrl limpa | ctrl esquecer | ctrl eventos on/off
// Rajada = pacotes com menos de 400 ms entre si. A acao sai NO PRIMEIRO pacote.
// "Segura" = a rajada continua ou o mesmo evento repete em ate 1 s; solta quando para.
// =====================================================================
enum { A_NADA = 0, A_PISCA_ESQ, A_PISCA_DIR, A_BUZ_RODA, A_BUZ_EXT,
       A_BUZ0, A_BUZ1, A_BUZ2, A_BUZ3, A_BUZ4, A_BUZ5, A_BUZ6, A_BUZ7, A_BUZ8,
       A_SOM, A_VOL_MAIS, A_VOL_MENOS, A_MOTOR_PROX, A_MOTOR_ANT,
       A_FAROL, A_LUZ_BASE, A_FITAS, A_FITAS_MODO,
       A_RODA_VOL_MAIS, A_RODA_VOL_MENOS, A_RODA_LEDS, A_QTD };   // novos sempre no fim (a tabela guarda o numero)
static const char* ACAO_NOME[A_QTD] = { "nada", "pisca_esq", "pisca_dir", "buz_roda", "buz_ext",
  "buz0", "buz1", "buz2", "buz3", "buz4", "buz5", "buz6", "buz7", "buz8",
  "som", "vol+", "vol-", "motor+", "motor-", "farol", "luz_base", "fitas", "fitas_modo",
  "roda_vol+", "roda_vol-", "roda_leds" };
static const char* ACAO_DESC[A_QTD] = { "", "pisca esquerdo", "pisca direito", "buzina da roda (Bluetooth)",
  "buzina externa (433)", "Ahooga", "Carro antigo", "Mustang 1985", "Mega buzina", "Trem", "Fon-fon",
  "Bicicleta", "Fon-fon 2 tons", "Cachorro brabo", "liga/desliga o som do motor", "volume do C3 +5",
  "volume do C3 -5", "proximo som de motor", "som de motor anterior", "farol da roda: liga -> desliga -> auto",
  "lanternas: proximo modo base", "fitas liga/desliga", "fitas: proximo efeito",
  "volume dos falantes da roda +", "volume dos falantes da roda -", "LEDs da propria roda liga/desliga" };

static const int CTRL_MAX_MAPA = 32;
struct CtrlPar { uint32_t ev; uint8_t acao; };
static CtrlPar ctrlMapa[CTRL_MAX_MAPA]; static int ctrlNMapa = 0;
static const int CTRL_MAX_LISTA = 4;               // controles lembrados (qualquer um deles reconecta)
static String ctrlMacL[CTRL_MAX_LISTA], ctrlNomeL[CTRL_MAX_LISTA]; static int ctrlNL = 0;
static String ctrlNome = "";                        // o conectado agora (ou o ultimo)
static bool ctrlParear = false, ctrlLog = true;
static NimBLEClient* ctrlCli = nullptr;
static NimBLEAddress ctrlAlvo;
static char ctrlAlvoNome[32] = "";                  // nome no anuncio (a tarefa do BLE escreve antes do ctrlPendente)
static volatile bool ctrlPendente = false;
static volatile uint32_t ctrlEspera = 0;           // sem a roda: nao insiste no controle antes desta hora
static uint8_t ctrlFalhas = 0;
static int ctrlBat = -1;
static uint8_t ctrlAprende = A_NADA; static uint32_t ctrlAprendeAte = 0;
static QueueHandle_t ctrlQ;
struct CtrlRep { uint16_t h; uint8_t id; };
static CtrlRep ctrlReps[16]; static int ctrlNReps = 0;

static void ctrlGuardar() {
  String macs = "", nomes = "";
  for (int i = 0; i < ctrlNL; i++) { if (i) { macs += ","; nomes += ","; } macs += ctrlMacL[i]; nomes += ctrlNomeL[i]; }
  prefs.begin("c3ctrl", false);
  prefs.putString("macs", macs); prefs.putString("nomes", nomes); prefs.remove("mac");
  prefs.putBytes("mapa", ctrlMapa, sizeof(CtrlPar) * ctrlNMapa); prefs.putInt("n", ctrlNMapa);
  prefs.end();
}
static void ctrlCarregar() {
  prefs.begin("c3ctrl", true);
  String macs = prefs.getString("macs", ""), nomes = prefs.getString("nomes", "");
  String antigo = prefs.getString("mac", "");          // versao anterior: um controle so
  if (macs.length() == 0 && antigo.length()) { macs = antigo; nomes = prefs.getString("nome", ""); }
  ctrlNL = 0;
  while (macs.length() && ctrlNL < CTRL_MAX_LISTA) {
    int c = macs.indexOf(','), d = nomes.indexOf(',');
    ctrlMacL[ctrlNL] = c < 0 ? macs : macs.substring(0, c); ctrlNomeL[ctrlNL] = d < 0 ? nomes : nomes.substring(0, d);
    ctrlNL++;
    macs = c < 0 ? "" : macs.substring(c + 1); nomes = d < 0 ? "" : nomes.substring(d + 1);
  }
  ctrlNMapa = constrain(prefs.getInt("n", 0), 0, CTRL_MAX_MAPA);
  if (ctrlNMapa) prefs.getBytes("mapa", ctrlMapa, sizeof(CtrlPar) * ctrlNMapa);
  prefs.end();
}
static bool ctrlLigado() { return ctrlNL > 0 || ctrlParear; }
static int ctrlNaLista(const String& mac) { for (int i = 0; i < ctrlNL; i++) if (ctrlMacL[i] == mac) return i; return -1; }
static void ctrlLembra(const String& mac, String nome) {             // vai para o topo da lista
  nome.replace(",", " ");                             // a lista e guardada separada por virgulas
  int i = ctrlNaLista(mac);
  if (i < 0) i = ctrlNL < CTRL_MAX_LISTA ? ctrlNL++ : CTRL_MAX_LISTA - 1;
  for (; i > 0; i--) { ctrlMacL[i] = ctrlMacL[i - 1]; ctrlNomeL[i] = ctrlNomeL[i - 1]; }
  ctrlMacL[0] = mac; ctrlNomeL[0] = nome;
}
static bool ctrlConectado() { return ctrlCli && ctrlCli->isConnected(); }

static void ctrlNotifyCB(NimBLERemoteCharacteristic* c, uint8_t* d, size_t n, bool) {   // tarefa do BLE: so enfileira
  CtrlPkt p; p.t = millis(); p.id = 0; p.n = n > sizeof(p.d) ? sizeof(p.d) : n;
  for (int i = 0; i < ctrlNReps; i++) if (ctrlReps[i].h == c->getHandle()) p.id = ctrlReps[i].id;
  memcpy(p.d, d, p.n);
  xQueueSend(ctrlQ, &p, 0);
}
static void ctrlBatCB(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { if (n) ctrlBat = d[0]; }

class CtrlCB : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient*, int motivo) override {
    Serial.printf("[ctrl] controle desconectou (0x%X) - ligue/aperte um botao nele\n", motivo);
    Ev::add("controle desconectou 0x%X", motivo);
    estadoMudou = true;
  }
  void onPassKeyEntry(NimBLEConnInfo& ci) override { NimBLEDevice::injectPassKey(ci, 0); }
  void onConfirmPasskey(NimBLEConnInfo& ci, uint32_t) override { NimBLEDevice::injectConfirmPasskey(ci, true); }
} ctrlCB;

// chamado pelo scan (o mesmo da roda) para cada anuncio
static void ctrlVisto(const NimBLEAdvertisedDevice* d) {
  if (!serverStarted) return;                         // a roda primeiro: com outra conexao aberta a NimBLE nao
                                                      // deixa montar o servidor (e reiniciava o C3)
  if (ctrlPendente || ctrlConectado() || !ctrlLigado()) return;
  if (!mainRemote && (int32_t)(millis() - ctrlEspera) < 0) return;
  bool meu = ctrlNaLista(String(d->getAddress().toString().c_str())) >= 0;
  bool hid = d->isAdvertisingService(NimBLEUUID((uint16_t)0x1812)) || (d->haveAppearance() && (d->getAppearance() >> 6) == 0x0F);
  if (!meu && !(ctrlParear && hid)) return;
  ctrlAlvo = d->getAddress();
  strlcpy(ctrlAlvoNome, d->getName().c_str(), sizeof(ctrlAlvoNome));
  ctrlPendente = true;
}

static bool ctrlConecta() {                         // na tarefa "conexao": so BLE; quem guarda e o ctrlPronto
  if (!ctrlCli) {
    ctrlCli = NimBLEDevice::createClient();
    ctrlCli->setClientCallbacks(&ctrlCB, false);
    ctrlCli->setConnectTimeout(4000);
  }
  // com roda + display + radar no ar, intervalo curto (7,5-15 ms) nao cabia na agenda do radio e o controle
  // nunca conectava. 15-30 ms (igual ao radar) sobra para um botao; se falhar seguido, afrouxa para 30-50 ms.
  if (ctrlFalhas < 2) ctrlCli->setConnectionParams(12, 24, 0, 400);
  else            ctrlCli->setConnectionParams(24, 40, 0, 500);
  Serial.printf("[ctrl] conectando no controle %s ...\n", ctrlAlvo.toString().c_str());
  if (!ctrlCli->connect(ctrlAlvo)) {
    int e = ctrlCli->getLastError();
    if (ctrlFalhas < 255) ctrlFalhas++;
    Serial.printf("[ctrl] falhou ao conectar (erro %d, falha %u seguida)\n", e, ctrlFalhas);
    Ev::add("controle visto mas falhou ao conectar (erro %d, apps %d)", e, (int)appConns);
    return false;
  }
  ctrlFalhas = 0;
  if (!ctrlCli->secureConnection()) { Serial.println("[ctrl] aviso: pareamento falhou (sigo assim mesmo)"); Ev::add("controle: pareamento falhou"); }
  NimBLERemoteService* bat = ctrlCli->getService(NimBLEUUID((uint16_t)0x180F));
  if (bat) {
    NimBLERemoteCharacteristic* c = bat->getCharacteristic(NimBLEUUID((uint16_t)0x2A19));
    if (c && c->canRead()) { NimBLEAttValue v = c->readValue(); if (v.size()) ctrlBat = v[0]; }
    if (c && c->canNotify()) c->subscribe(true, ctrlBatCB);
  }
  NimBLERemoteService* hid = ctrlCli->getService(NimBLEUUID((uint16_t)0x1812));
  if (!hid) { Serial.println("[ctrl] nao e um controle HID - desconectando"); ctrlCli->disconnect(); return false; }
  ctrlNReps = 0; int assinados = 0;
  for (NimBLERemoteCharacteristic* c : hid->getCharacteristics(true)) {
    if (c->getUUID() != NimBLEUUID((uint16_t)0x2A4D) || !c->canNotify()) continue;
    uint8_t id = 0;
    NimBLERemoteDescriptor* r = c->getDescriptor(NimBLEUUID((uint16_t)0x2908));
    if (r) { NimBLEAttValue v = r->readValue(); if (v.size() >= 1) id = v[0]; }
    if (ctrlNReps < 16) ctrlReps[ctrlNReps++] = { c->getHandle(), id };
    if (c->subscribe(true, ctrlNotifyCB)) assinados++;
  }
  Serial.printf("[ctrl] %d reports assinados\n", assinados);
  return ctrlCli->isConnected();
}
static void ctrlPronto(bool ok) {                   // no loop, quando a tarefa termina
  if (!ok) { ctrlEspera = millis() + 10000; return; }
  String mac = ctrlAlvo.toString().c_str();
  int k = ctrlNaLista(mac);
  ctrlNome = ctrlAlvoNome[0] ? String(ctrlAlvoNome) : (k >= 0 ? ctrlNomeL[k] : String(""));
  ctrlParear = false; ctrlLembra(mac, ctrlNome); ctrlGuardar();
  if (k < 0) Serial.printf("[ctrl] controle guardado: %s \"%s\" (%d na lista)\n", mac.c_str(), ctrlNome.c_str(), ctrlNL);
  Serial.printf("[ctrl] pronto: %s, bateria %d%%\n", ctrlNome.c_str(), ctrlBat);
  Ev::add("controle conectado: %s, bateria %d%%", ctrlNome.c_str(), ctrlBat);
  estadoMudou = true;
}

static int ctrlAcaoDe(uint32_t ev) {
  for (int i = 0; i < ctrlNMapa; i++) if (ctrlMapa[i].ev == ev) return ctrlMapa[i].acao;
  return A_NADA;
}
static void ctrlGrava(uint32_t ev, uint8_t acao) {
  for (int i = 0; i < ctrlNMapa; i++) if (ctrlMapa[i].ev == ev) { ctrlMapa[i].acao = acao; ctrlGuardar(); return; }
  if (ctrlNMapa >= CTRL_MAX_MAPA) { Serial.println("[ctrl] tabela cheia (32) - use ctrl apaga"); return; }
  ctrlMapa[ctrlNMapa++] = { ev, acao }; ctrlGuardar();
}

// ---- as acoes ----
// farol: igual ao display, liga -> desliga -> auto (farolCtrl fica la em cima, junto do estadoMudou)
static bool rodaLeds = true;
static void rodaVol(int d) { if (d > 0) sendKs(0x95, 0xFF, 0, 0, 0); else sendKs(0x95, 0, 0xFF, 0, 0);   // igual ao display (comando 95)
                             Serial.printf("[roda] volume %s\n", d > 0 ? "+" : "-"); }
static void rodaLedsTroca() { rodaLeds = !rodaLeds; sendKs(0x6C, rodaLeds ? 0x00 : 0x01, 0, 0, 0);
                              Serial.printf("[roda] LEDs da roda %s\n", rodaLeds ? "ligados" : "desligados"); }
static void rodaFarol() { farolCtrl = (farolCtrl + 1) % 3; sendKs(0x73, 0x12 + farolCtrl, 0, 0, 0); estadoMudou = true;
                          Serial.printf("[roda] farol %s\n", farolCtrl == 0 ? "liga" : farolCtrl == 1 ? "desliga" : "auto"); }
static int  ledModoAntes = LED_AUTO;
static void ctrlSomTroca(int d) { somMotor = (somMotor + 4 + d) % 4; som::motor(somMotor); somGuardar();
                                  Serial.printf("[ctrl] motor: %s\n", SOM_MOTOR_NOME[somMotor]); }
static void ctrlVol(int d) { somVol = constrain(somVol + d, 0, 100); som::volume(somVol); somGuardar();
                             Serial.printf("[ctrl] volume do C3: %d\n", somVol); }
static void ctrlAperta(uint8_t a) {
  switch (a) {
    case A_PISCA_ESQ: piscaToggle(1); break;
    case A_PISCA_DIR: piscaToggle(2); break;
    case A_BUZ_RODA:  sendKs(0x88, 0, 0, 0, 0); break;
    case A_BUZ_EXT:   buzExtEnviar(0xAA); break;
    case A_SOM:       somLigado = !somLigado; som::ligar(somLigado); somGuardar();
                      Serial.printf("[ctrl] som do motor %s\n", somLigado ? "LIGADO" : "desligado"); break;
    case A_VOL_MAIS:  ctrlVol(+5); break;
    case A_VOL_MENOS: ctrlVol(-5); break;
    case A_MOTOR_PROX: ctrlSomTroca(+1); break;
    case A_MOTOR_ANT:  ctrlSomTroca(-1); break;
    case A_FAROL:     rodaFarol(); break;
    case A_RODA_VOL_MAIS:  rodaVol(+1); break;
    case A_RODA_VOL_MENOS: rodaVol(-1); break;
    case A_RODA_LEDS: rodaLedsTroca(); break;
    case A_LUZ_BASE:  luzSetBase((luzBase + 1) % 4); break;
    case A_FITAS:     if (ledModo == LED_OFF) ledModo = ledModoAntes == LED_OFF ? LED_AUTO : ledModoAntes;
                      else { ledModoAntes = ledModo; ledModo = LED_OFF; }
                      fitaGuardar(); Serial.printf("[ctrl] fitas modo %d\n", ledModo); break;
    case A_FITAS_MODO: ledModo = ledModo >= LED_NMODOS - 1 ? 1 : ledModo + 1; fitaGuardar();
                      Serial.printf("[ctrl] fitas modo %d\n", ledModo); break;
    default:
      if (a >= A_BUZ0 && a <= A_BUZ8) som::buzina(a - A_BUZ0, true);
  }
  estadoMudou = true;
}
static void ctrlRepete(uint8_t a) { if (a == A_VOL_MAIS) ctrlVol(+5); else if (a == A_VOL_MENOS) ctrlVol(-5);
                                    else if (a == A_RODA_VOL_MAIS) rodaVol(+1); else if (a == A_RODA_VOL_MENOS) rodaVol(-1); }
static void ctrlSolta(uint8_t a) { if (a >= A_BUZ0 && a <= A_BUZ8) som::buzina(0, false); }

// ---- gestos -> eventos -> acoes ----
static uint32_t ctrlHash(uint8_t id, const uint8_t* d, int n) {   // sem tipos proprios: o Arduino gera prototipos
  uint32_t h = 2166136261u; h = (h ^ id) * 16777619u;
  for (int i = 0; i < n; i++) h = (h ^ d[i]) * 16777619u;
  return h ? h : 1;
}

// ================= Radar traseiro Garmin Varia (RTL515) =================
// Protocolo (farejado com o teste_radar_ble em 12/12/2026 + forum Garmin):
//   servico 6A4E3200-667B-11E3-949A-0800200C9A66, caracteristica 6A4E3203 (notify)
//   pacote = [cabecalho] + 3 bytes por veiculo: [id] [distancia m] [velocidade km/h]
//   sem veiculo: so o cabecalho, a cada ~2,7 s; com veiculo: a cada 140 ms. 03 FE = inicializando.
//   Nao precisa parear (a conexao criptografa sozinha). Bateria no servico padrao 0x180F.
// Serial: radar | radar parear | radar esquecer | radar log on/off | radar desc
static const NimBLEUUID RADAR_SVC("6a4e3200-667b-11e3-949a-0800200c9a66");
static const NimBLEUUID RADAR_CHR("6a4e3203-667b-11e3-949a-0800200c9a66");
static String radarMac = "", radarNome = "";
static bool radarParear = false, radarLogTudo = false;
static NimBLEClient* radarCli = nullptr;
static NimBLEAddress radarAlvo;
static char radarAlvoNome[32] = "";
static volatile bool radarPendente = false;
static volatile int radarBat = -1;
static const int RADAR_MAX = 8;
static uint8_t radarRawN = 0, radarRaw[RADAR_MAX * 3];     // ultimo pacote (tarefa do BLE escreve)
static volatile uint32_t radarSeq = 0;                     // conta pacotes (muda = chegou coisa nova)
static portMUX_TYPE radarMux = portMUX_INITIALIZER_UNLOCKED;
// lista "limpa" (loop): mais perto primeiro
static uint8_t radarN = 0, radarId[RADAR_MAX], radarDist[RADAR_MAX], radarVel[RADAR_MAX];

static void radarGuardar() {
  prefs.begin("c3radar", false); prefs.putString("mac", radarMac); prefs.putString("nome", radarNome); prefs.end();
}
static void radarCarregar() {
  prefs.begin("c3radar", true); radarMac = prefs.getString("mac", ""); radarNome = prefs.getString("nome", ""); prefs.end();
}
static bool radarLigado() { return radarMac.length() > 0 || radarParear; }
static bool radarConectado() { return radarCli && radarCli->isConnected(); }

static void radarNotifyCB(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) {   // tarefa do BLE
  if (n == 2 && d[0] == 0x03) return;                 // 03 FE: inicializando
  int nv = n >= 1 ? (int)(n - 1) / 3 : 0;
  if (nv > RADAR_MAX) nv = RADAR_MAX;
  portENTER_CRITICAL(&radarMux);
  radarRawN = nv;
  memcpy(radarRaw, d + 1, nv * 3);
  radarSeq++;
  portEXIT_CRITICAL(&radarMux);
}
static void radarBatCB(NimBLERemoteCharacteristic*, uint8_t* d, size_t n, bool) { if (n) { radarBat = d[0]; estadoMudou = true; } }

class RadarCB : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient*, int motivo) override {
    Serial.printf("[radar] desconectou (0x%X)%s\n", motivo, motivo == 0x213 ? " - o radar desligou/dormiu" : "");
    Ev::add("radar desconectou 0x%X", motivo);
    portENTER_CRITICAL(&radarMux); radarRawN = 0; radarSeq++; portEXIT_CRITICAL(&radarMux);
    estadoMudou = true;
  }
} radarCB;

static void radarVisto(const NimBLEAdvertisedDevice* d) {
  if (!mainRemote) return;                              // sem a roda: ela primeiro (o radar so serve andando)
  if (radarPendente || radarConectado() || !radarLigado()) return;
  String mac = d->getAddress().toString().c_str();
  bool meu = radarMac.length() && mac == radarMac;
  if (!meu) {
    if (!radarParear) return;
    String nome = d->getName().c_str();
    if (!d->isAdvertisingService(RADAR_SVC) && !nome.startsWith("RTL") && nome.indexOf("Varia") < 0) return;
  }
  radarAlvo = d->getAddress();
  strlcpy(radarAlvoNome, d->getName().c_str(), sizeof(radarAlvoNome));
  radarPendente = true;
}

static bool radarConecta() {                        // na tarefa "conexao": so BLE; quem guarda e o radarPronto
  if (!radarCli) {
    radarCli = NimBLEDevice::createClient();
    radarCli->setClientCallbacks(&radarCB, false);
    radarCli->setConnectionParams(12, 24, 0, 400);         // 15-30 ms, timeout 4 s
    radarCli->setConnectTimeout(4000);
  }
  Serial.printf("[radar] conectando em %s ...\n", radarAlvo.toString().c_str());
  if (!radarCli->connect(radarAlvo)) { Serial.println("[radar] falhou ao conectar"); Ev::add("radar: falhou ao conectar"); return false; }
  radarCli->secureConnection();                           // ele aceita criptografar sem parear
  NimBLERemoteService* svc = radarCli->getService(RADAR_SVC);
  NimBLERemoteCharacteristic* c = svc ? svc->getCharacteristic(RADAR_CHR) : nullptr;
  if (!c || !c->subscribe(true, radarNotifyCB)) {
    Serial.println("[radar] nao achei a caracteristica do radar - desconectando");
    radarCli->disconnect(); return false;
  }
  NimBLERemoteService* bat = radarCli->getService(NimBLEUUID((uint16_t)0x180F));
  if (bat) {
    NimBLERemoteCharacteristic* b = bat->getCharacteristic(NimBLEUUID((uint16_t)0x2A19));
    if (b && b->canRead()) { NimBLEAttValue v = b->readValue(); if (v.size()) radarBat = v[0]; }
    if (b && b->canNotify()) b->subscribe(true, radarBatCB);
  }
  return radarCli->isConnected();
}
static void radarPronto(bool ok) {                  // no loop, quando a tarefa termina
  if (!ok) return;
  if (radarAlvoNome[0]) radarNome = radarAlvoNome;
  String mac = radarAlvo.toString().c_str();
  if (mac != radarMac) { radarMac = mac; radarGuardar(); Serial.printf("[radar] guardado: %s \"%s\"\n", mac.c_str(), radarNome.c_str()); }
  radarParear = false;
  Serial.printf("[radar] pronto: %s, bateria %d%%\n", radarNome.c_str(), radarBat);
  Ev::add("radar conectado, bateria %d%%", radarBat);
  estadoMudou = true;
}

static void radarLoop() {
  static uint32_t seqVisto = 0;
  if (radarSeq == seqVisto) return;
  uint8_t raw[RADAR_MAX * 3], n;
  portENTER_CRITICAL(&radarMux);
  seqVisto = radarSeq; n = radarRawN; memcpy(raw, radarRaw, n * 3);
  portEXIT_CRITICAL(&radarMux);
  // ordena pelo mais perto
  uint8_t ord[RADAR_MAX]; for (int i = 0; i < n; i++) ord[i] = i;
  for (int i = 1; i < n; i++) for (int j = i; j > 0 && raw[ord[j] * 3 + 1] < raw[ord[j - 1] * 3 + 1]; j--) { uint8_t t = ord[j]; ord[j] = ord[j - 1]; ord[j - 1] = t; }
  // log: quem apareceu / quem sumiu (e tudo, com "radar log on")
  float t = millis() / 1000.0f;
  for (int i = 0; i < n; i++) {
    const uint8_t* v = raw + ord[i] * 3;
    bool novo = true; for (int k = 0; k < radarN; k++) if (radarId[k] == v[0]) novo = false;
    if (novo) Serial.printf("[radar] %8.1fs + veiculo #%u a %u m, %u km/h\n", t, v[0], v[1], v[2]);
  }
  for (int k = 0; k < radarN; k++) {
    bool ficou = false; for (int i = 0; i < n; i++) if (raw[i * 3] == radarId[k]) ficou = true;
    if (!ficou) Serial.printf("[radar] %8.1fs - veiculo #%u passou (visto por ultimo a %u m, %u km/h)\n", t, radarId[k], radarDist[k], radarVel[k]);
  }
  if (n == 0 && radarN > 0) Serial.printf("[radar] %8.1fs livre\n", t);
  if (radarLogTudo && n == 0) Serial.printf("[radar] %8.1fs pacote vazio (radar vivo, nada atras)\n", t);
  if (radarLogTudo && n > 0) {
    Serial.printf("[radar] %8.1fs %u:", t, n);
    for (int i = 0; i < n; i++) { const uint8_t* v = raw + ord[i] * 3; Serial.printf("  #%u %um %ukm/h", v[0], v[1], v[2]); }
    Serial.println();
  }
  radarN = n;
  for (int i = 0; i < n; i++) { const uint8_t* v = raw + ord[i] * 3; radarId[i] = v[0]; radarDist[i] = v[1]; radarVel[i] = v[2]; }
}

static void radarComando(String a) {
  a.trim();
  if (a == "parear") {
    buscaReinicia();                                      // (a busca le o radarMac na tarefa do BLE)
    radarParear = true; radarMac = ""; radarGuardar();
    if (radarConectado()) radarCli->disconnect();
    Serial.println("[radar] pareando: ligue o radar (e tire ele do celular). O primeiro Varia que aparecer fica guardado.");
    estadoMudou = true; return;
  }
  if (a == "esquecer") {
    buscaReinicia();
    radarParear = false; radarMac = ""; radarNome = ""; radarGuardar();
    if (radarConectado()) radarCli->disconnect();
    Serial.println("[radar] esquecido"); estadoMudou = true; return;
  }
  if (a == "log on" || a == "log off") { radarLogTudo = a.endsWith("on"); Serial.printf("[radar] log de todos os pacotes: %s\n", radarLogTudo ? "on" : "off"); return; }
  if (a == "desc") { if (radarConectado()) radarCli->disconnect(); return; }
  Serial.printf("[radar] %s | guardado: %s \"%s\" | bateria %d%% | %u veiculo(s) | %lu pacotes recebidos\n",
                radarConectado() ? "CONECTADO" : radarParear ? "pareando..." : radarMac.length() ? "desligado/longe" : "nenhum",
                radarMac.length() ? radarMac.c_str() : "-", radarNome.c_str(), radarBat, radarN, (unsigned long)radarSeq);
  for (int i = 0; i < radarN; i++) Serial.printf("   #%u  %u m  %u km/h\n", radarId[i], radarDist[i], radarVel[i]);
  Serial.println("[radar] use: radar parear | radar esquecer | radar log on/off | radar desc");
}

static void ctrlLoop() {
  static uint32_t ultPkt = 0, ativoEv = 0, ultRep = 0, scanDesde = 0;
  static uint8_t ativoAcao = A_NADA, primeiro[14], primN = 0;
  static int rajLen = 0;
  static bool ativo = false;
  // busca leve (quem conecta e a tarefa "conexao")
  static bool logo = true;                              // proxima busca sem a pausa longa
  static int appsAnt = 0; static uint32_t tApps = 0;
  if (appConns != appsAnt) { appsAnt = appConns; tApps = millis(); }
  bool falta = (ctrlLigado() && !ctrlConectado()) || (radarLigado() && !radarConectado());
  if (cxOcupada() || ctrlPendente || radarPendente) {   // conectando: a busca espera
    if (cxTipo != CX_ESCRITA) { scanDesde = millis(); logo = true; }   // terminou (ou falhou): busca de novo logo
  }
  else if (falta && mainRemote) {                       // roda ok: procura o controle / radar (busca leve)
    // Busca em pedacos curtos: buscar com apps conectados as vezes derruba o radio do ESP32-C3 ("BLE assert
    // sch_arb.c 517", falha conhecida da Espressif, esp-idf #18063) e o C3 reinicia. Quanto menos busca, menos chance.
    // Parado: 2 s a cada 8 s. Andando: 2 s a cada 30 s. Pareando: direto. Um app chegando ou saindo: espera 3 s.
    NimBLEScan* sc = NimBLEDevice::getScan();
    uint32_t t = millis() - scanDesde;
    bool pareia = ctrlParear || radarParear;
    bool mexeu = millis() - tApps < 3000;
    if (sc->isScanning()) {
      if (mexeu || t > (pareia ? 30000UL : 2000UL)) { buscaPara(); scanDesde = millis(); }
    } else if (!mexeu && t > ((pareia || logo) ? 1500UL : wd.speed < 3 ? 6000UL : 28000UL)) {
      logo = false;
      scanDesde = millis();
      sc->clearResults();                               // a lista de aparelhos vistos cresce sem limite
      sc->setActiveScan(pareia);                        // ja pareados: so escuta (o MAC basta), menos trabalho para o radio
      sc->setInterval(160); sc->setWindow(80);
      sc->start(0, false, true);
    }
  } else if (mainRemote && !falta && (ctrlLigado() || radarLigado()) && NimBLEDevice::getScan()->isScanning()) NimBLEDevice::getScan()->stop();
  // pacotes
  CtrlPkt p;
  while (xQueueReceive(ctrlQ, &p, 0) == pdTRUE) {
    bool zero = true; for (int i = 0; i < p.n; i++) if (p.d[i]) zero = false;
    bool novaRaj = p.t - ultPkt > 400;
    ultPkt = p.t;
    if (!novaRaj) {
      rajLen++;
      bool repete = !zero && p.n == primN && memcmp(p.d, primeiro, primN) == 0;    // volume em pulsos rapidos
      bool arrasto = rajLen > 2 && p.t - ultRep > 250;                             // arraste continuo
      if (ativo && (repete || arrasto)) { ultRep = p.t; ctrlRepete(ativoAcao); }
      continue;
    }
    if (zero) continue;                                  // "soltou" perdido: nao abre rajada
    rajLen = 1; primN = p.n; memcpy(primeiro, p.d, p.n); ultRep = p.t;
    uint32_t ev = ctrlHash(p.id, p.d, p.n);
    bool seguravel = ativoAcao == A_VOL_MAIS || ativoAcao == A_VOL_MENOS || ativoAcao == A_RODA_VOL_MAIS ||
                     ativoAcao == A_RODA_VOL_MENOS || (ativoAcao >= A_BUZ0 && ativoAcao <= A_BUZ8);
    if (ativo && ev == ativoEv && seguravel) { ctrlRepete(ativoAcao); continue; }   // mesmo evento em pulsos = segurando
    if (ativo) { ctrlSolta(ativoAcao); ativo = false; }
    if (ctrlAprende && millis() < ctrlAprendeAte) {
      ctrlGrava(ev, ctrlAprende);
      Serial.printf("[ctrl] GRAVADO: evento %08lX -> %s (%s)\n", (unsigned long)ev, ACAO_NOME[ctrlAprende], ACAO_DESC[ctrlAprende]);
      ctrlAprende = A_NADA;
      continue;
    }
    uint8_t a = ctrlAcaoDe(ev);
    if (ctrlLog) {
      Serial.printf("[ctrl] evento %08lX (id%u:", (unsigned long)ev, p.id);
      for (int i = 0; i < p.n; i++) Serial.printf(" %02X", p.d[i]);
      Serial.printf(") -> %s\n", a ? ACAO_NOME[a] : "sem acao");
    }
    if (a) { ctrlAperta(a); ativo = true; ativoEv = ev; ativoAcao = a; }
  }
  if (ctrlAprende && millis() > ctrlAprendeAte) { ctrlAprende = A_NADA; Serial.println("[ctrl] aprender: tempo esgotado"); }
  if (ativo && millis() - ultPkt > (uint32_t)(rajLen <= 2 ? 900 : 400)) { ctrlSolta(ativoAcao); ativo = false; }
}

static int ctrlAcaoPorNome(String s) {
  for (int i = 1; i < A_QTD; i++) if (s == ACAO_NOME[i]) return i;
  return -1;
}
static void ctrlComando(String a) {
  a.trim(); a.toLowerCase();
  if (a == "parear") {
    buscaReinicia();                                    // senao um controle ja visto nesta busca nao apareceria
    ctrlParear = true;
    if (ctrlConectado()) ctrlCli->disconnect();
    Serial.println("[ctrl] pareando: ligue o controle (tirado do celular). O primeiro controle HID que aparecer fica guardado.");
    return;
  }
  if (a == "esquecer") {
    buscaReinicia();                                    // (a busca le esta lista na tarefa do BLE)
    if (ctrlConectado()) ctrlCli->disconnect();
    for (int i = 0; i < ctrlNL; i++) {
      NimBLEDevice::deleteBond(NimBLEAddress(std::string(ctrlMacL[i].c_str()), BLE_ADDR_PUBLIC));
      NimBLEDevice::deleteBond(NimBLEAddress(std::string(ctrlMacL[i].c_str()), BLE_ADDR_RANDOM));
    }
    ctrlNL = 0; ctrlNome = ""; ctrlParear = false; ctrlGuardar();
    Serial.println("[ctrl] controles esquecidos (a tabela continua; ctrl limpa para apagar)");
    return;
  }
  if (a == "limpa") { ctrlNMapa = 0; ctrlGuardar(); Serial.println("[ctrl] tabela apagada"); return; }
  if (a == "eventos on" || a == "eventos off") { ctrlLog = a.endsWith("on"); return; }
  if (a.startsWith("aprende") || a.startsWith("apaga")) {
    bool ap = a.startsWith("aprende");
    String nome = a.substring(ap ? 7 : 5); nome.trim();
    int id = ctrlAcaoPorNome(nome);
    if (id < 0) { Serial.printf("[ctrl] acao desconhecida: '%s' (veja a lista com: ctrl)\n", nome.c_str()); return; }
    if (ap) {
      if (!ctrlConectado()) { Serial.println("[ctrl] nenhum controle conectado"); return; }
      ctrlAprende = id; ctrlAprendeAte = millis() + 20000;
      Serial.printf("[ctrl] aperte AGORA o botao para '%s' (%s)...\n", ACAO_NOME[id], ACAO_DESC[id]);
    } else {
      int k = 0;
      for (int i = 0; i < ctrlNMapa; i++) if (ctrlMapa[i].acao != id) ctrlMapa[k++] = ctrlMapa[i];
      Serial.printf("[ctrl] %d evento(s) de '%s' apagado(s)\n", ctrlNMapa - k, ACAO_NOME[id]);
      ctrlNMapa = k; ctrlGuardar();
    }
    return;
  }
  String agora = ctrlConectado() ? String(ctrlCli->getPeerAddress().toString().c_str()) : String("");
  Serial.printf("[ctrl] %s%s | bons guardados: %d\n", ctrlConectado() ? "CONECTADO: " : "nenhum conectado",
                ctrlConectado() ? (ctrlNome + " (bateria " + ctrlBat + "%)").c_str() : "", NimBLEDevice::getNumBonds());
  for (int i = 0; i < ctrlNL; i++)
    Serial.printf("   %s %s \"%s\"\n", ctrlMacL[i] == agora ? "*" : " ", ctrlMacL[i].c_str(), ctrlNomeL[i].c_str());
  if (ctrlParear) Serial.println("   PAREANDO: ligue o controle novo");
  Serial.printf("[ctrl] tabela (%d):\n", ctrlNMapa);
  for (int i = 0; i < ctrlNMapa; i++)
    Serial.printf("   %08lX -> %-10s %s\n", (unsigned long)ctrlMapa[i].ev, ACAO_NOME[ctrlMapa[i].acao], ACAO_DESC[ctrlMapa[i].acao]);
  Serial.print("[ctrl] acoes:");
  for (int i = 1; i < A_QTD; i++) Serial.printf(" %s", ACAO_NOME[i]);
  Serial.println("\n[ctrl] use: ctrl parear | ctrl aprende <acao> | ctrl apaga <acao> | ctrl limpa | ctrl esquecer | ctrl eventos on/off");
}

// ================= MOCHILA (modulo Dream / Happy Lighting) =================
// Escrita na FFD9 (servico FFD5), sem resposta. O modulo aceita UMA conexao: feche o Happy Lighting.
static const char* MO_MAC = "2b:80:04:13:0e:4d";
static const uint8_t MO_RGB[6][3] = { {255,0,0}, {0,255,0}, {0,0,255}, {255,180,0}, {0,255,255}, {255,255,255} };
static const uint32_t MO_DESISTE = 120000;           // procura por 2 min
static NimBLEClient* moCli = nullptr;
static NimBLERemoteCharacteristic* volatile moWr = nullptr;
static volatile bool moConectada = false, moCaiu = false;
static bool moQuer = false, moPendente = false;      // querem a mochila | hora de tentar (o cxLoop leva)
static uint32_t moDesde = 0, moProx = 0;
// o que ela deve mostrar (guardado na flash)
static bool    moLigada = true, moDemo = false;
static uint8_t moModo = 0, moR = 255, moG = 60, moB = 0, moBrilho = 255, moEf = 0, moVel = 0x40;
static uint8_t moPasso = 0;                          // proximo pacote a mandar (4 = nada pendente)
static int8_t  moMandou = -1;                        // ultimo liga/desliga mandado (-1 = nao sei)

static void moMuda() { moPasso = 0; estadoMudou = true; }
class MochilaCB : public NimBLEClientCallbacks {
  void onDisconnect(NimBLEClient*, int reason) override {
    moCaiu = true; moConectada = false; moWr = nullptr; estadoMudou = true;
    Serial.printf("[mochila] desconectou (0x%x)\n", reason);
  }
} mochilaCB;
static bool moConecta() {                            // na tarefa "conexao"
  if (!moCli) { moCli = NimBLEDevice::createClient(); moCli->setClientCallbacks(&mochilaCB, false); }
  moCli->setConnectTimeout(3000);
  moCli->setConnectionParams(24, 48, 0, 400, 160, 80);   // procura com metade do radio: a roda e os apps continuam
  moCaiu = false;
  if (!moCli->connect(NimBLEAddress(std::string(MO_MAC), BLE_ADDR_PUBLIC))) return false;
  NimBLERemoteService* sv = moCli->getService(NimBLEUUID((uint16_t)0xFFD5));
  NimBLERemoteCharacteristic* c = sv ? sv->getCharacteristic(NimBLEUUID((uint16_t)0xFFD9)) : nullptr;
  if (!c) { Serial.println("[mochila] sem a FFD9"); moCli->disconnect(); return false; }
  moWr = c;
  return !moCaiu;
}
static void moSolta() {                              // para de querer (e desconecta)
  moQuer = false; moPendente = false; moDemo = false; estadoMudou = true;
  if (moCli && moCli->isConnected()) moCli->disconnect();
}
static void moPronto(bool ok) {                      // no loop, quando a tarefa termina
  estadoMudou = true;
  if (ok && !moQuer) { moSolta(); return; }          // desistiram enquanto conectava
  if (ok) {
    moMandou = -1; moPasso = 0;
    moConectada = true;
    if (moCaiu) moConectada = false;                 // caiu exatamente agora
    else { Serial.println("[mochila] conectada"); Ev::add("mochila conectada"); return; }
  }
  moProx = millis() + 8000;
}
static void moPede(bool quer) {
  if (!quer) { moSolta(); Serial.println("[mochila] solta"); return; }
  if (moQuer) return;
  if (appConns > 3) { Serial.println("[mochila] sem vaga: desconecte um dos 4 apps"); return; }
  moQuer = true; estadoMudou = true;
  moDesde = millis(); moProx = moDesde + 1500;       // da tempo do anuncio parar, se as vagas acabaram
  Serial.println("[mochila] procurando (por ate 2 min)...");
}
static void moComando(uint8_t cmd, uint8_t arg) {
  switch (cmd) {
    case C3_MO_CON:    moPede(arg != 0); return;
    case C3_MO_LIGA:   moLigada = arg != 0; if (!moLigada) moDemo = false; break;
    case C3_MO_COR:    if (arg < 6) { moR = MO_RGB[arg][0]; moG = MO_RGB[arg][1]; moB = MO_RGB[arg][2]; moModo = 0; moLigada = true; moDemo = false; } break;
    case C3_MO_BRILHO: moBrilho = arg; break;
    case C3_MO_EF:     moEf = arg; moModo = 1; moLigada = true; moDemo = false; break;
    case C3_MO_VEL:    moVel = arg ? arg : 1; break;
    case C3_MO_DEMO:   moDemo = arg != 0; if (moDemo) { moModo = 1; moLigada = true; } break;
  }
  moMuda();
}
static void moEstado(uint8_t* a) {
  a[0] = moLigada; a[1] = moModo; a[2] = moR; a[3] = moG; a[4] = moB; a[5] = moBrilho; a[6] = moEf; a[7] = moVel;
}
static uint8_t moSalvo[8];
static bool moEstava = false;                        // estava conectada na volta anterior do loop
static void moCarregar() {
  uint8_t a[8];
  prefs.begin("c3cfg", true);
  size_t n = prefs.isKey("mochila") ? prefs.getBytes("mochila", a, 8) : 0;
  prefs.end();
  if (n == 8) { moLigada = a[0]; moModo = a[1]; moR = a[2]; moG = a[3]; moB = a[4]; moBrilho = a[5]; moEf = a[6]; moVel = a[7]; }
  moEstado(moSalvo);
}
static void moLoop() {
  // guarda na flash 3 s depois da ultima mudanca (o demo muda o efeito toda hora: so ao parar)
  static uint8_t ult[8]; static uint32_t tMudou = 0;
  uint8_t a[8]; moEstado(a);
  if (memcmp(a, ult, 8)) { memcpy(ult, a, 8); tMudou = millis(); }
  if (!moDemo && memcmp(a, moSalvo, 8) && millis() - tMudou > 3000) {
    prefs.begin("c3cfg", false); prefs.putBytes("mochila", a, 8); prefs.end();
    memcpy(moSalvo, a, 8);
  }
  if (!moConectada) {
    if (moEstava) {
      moEstava = false;
      if (moQuer) { moDesde = millis(); moProx = moDesde + 3000; Ev::add("mochila caiu"); }
    }
    if (moPendente || cxTipo == CX_MOCHILA) return;
    if (!moQuer) return;
    if (!mainRemote) { moDesde = millis(); return; }  // a roda primeiro
    if (millis() - moDesde > MO_DESISTE) {
      moQuer = false; estadoMudou = true;
      Serial.println("[mochila] nao encontrei; parei de procurar"); Ev::add("mochila nao encontrada");
      return;
    }
    if ((int32_t)(millis() - moProx) >= 0) { moPendente = true; estadoMudou = true; }
    return;
  }
  moEstava = true;
  static bool ultFreio = false;
  bool freio = freioAtivo;
  if (freio != ultFreio) { ultFreio = freio; moPasso = 0; }
  static uint32_t tDemo = 0;
  if (moDemo && !freio && millis() - tDemo > 1500) { tDemo = millis(); moEf++; moMuda(); }
  // manda o estado em pacotes espacados (2x cada, como o app do fabricante), sem esperar resposta
  static uint32_t tP = 0;
  if (moPasso >= 4 || millis() - tP < 15) return;
  bool on = freio || moLigada;
  if (moPasso < 2 && moMandou == (on ? 1 : 0)) moPasso = 2;
  if (moPasso >= 2 && !on) { moPasso = 4; return; }
  uint8_t c[7]; size_t n = 7;
  if (moPasso < 2) { c[0] = 0xCC; c[1] = on ? 0x23 : 0x24; c[2] = 0x33; n = 3; }
  else if (freio)  { const uint8_t v[7] = { 0x56, 0xFF, 0, 0, 0, 0xF0, 0xAA }; memcpy(c, v, 7); }
  else if (moModo == 0) {
    const uint8_t v[7] = { 0x56, (uint8_t)(moR * moBrilho / 255), (uint8_t)(moG * moBrilho / 255), (uint8_t)(moB * moBrilho / 255), 0, 0xF0, 0xAA };
    memcpy(c, v, 7);
  } else {
    const uint8_t v[7] = { 0x9E, 0x00, moEf, moVel, (uint8_t)(moBrilho < 0x19 ? 0x19 : moBrilho), 0x00, 0xE9 };
    memcpy(c, v, 7);
  }
  tP = millis();
  NimBLERemoteCharacteristic* w = moWr;
  if (!w || !w->writeValue(c, n, false)) return;      // radio cheio: tenta o mesmo daqui a 15 ms
  if (moPasso == 1) moMandou = on ? 1 : 0;
  moPasso++;
}
static uint8_t moSituacao() { return moConectada ? 3 : cxTipo == CX_MOCHILA ? 2 : moQuer ? 1 : 0; }
static void moConsole(String a) {
  a.trim();
  int i = a.indexOf(' ');
  String sub = i < 0 ? a : a.substring(0, i);
  int v = i < 0 ? -1 : a.substring(i + 1).toInt();
  if (sub == "conecta") moPede(true);
  else if (sub == "solta") moPede(false);
  else if (sub == "liga") moComando(C3_MO_LIGA, 1);
  else if (sub == "desliga") moComando(C3_MO_LIGA, 0);
  else if (sub == "cor" && v >= 0 && v < 6) moComando(C3_MO_COR, v);
  else if (sub == "brilho" && v >= 0 && v < 256) moComando(C3_MO_BRILHO, v);
  else if (sub == "ef" && v >= 0 && v < 256) moComando(C3_MO_EF, v);
  else if (sub == "vel" && v > 0 && v < 256) moComando(C3_MO_VEL, v);
  else if (sub == "demo") moComando(C3_MO_DEMO, moDemo ? 0 : 1);
  else if (a.length()) Serial.println("use: mochila conecta|solta|liga|desliga|cor 0-5|brilho 0-255|ef 0-255|vel 1-255|demo");
  static const char* SIT[4] = { "solta", "procurando", "conectando", "conectada" };
  Serial.printf("[mochila] %s | %s | %s | cor %u,%u,%u | brilho %u | efeito %u vel %u%s\n", SIT[moSituacao()], moLigada ? "ligada" : "desligada",
                moModo ? "efeito" : "cor fixa", moR, moG, moB, moBrilho, moEf, moVel, moDemo ? " | DEMO" : "");
}

// com a mochila, no maximo 3 apps: roda + controle + radar + mochila + 3 apps = as 7 conexoes que cabem no radio
static int appsMax() {
  int n = ctrlLigado() ? appsMaxCtrl : MAX_APPS;
  return ((moQuer || moConectada) && n > 3) ? 3 : n;
}

// ---- terminal: manda o que o Serial escreveu para o app, em pedacos de 12 bytes (sem lotar o BLE) ----
static void termLoop() {
  static uint32_t ult = 0;
  if (termHandle == 0xFFFF || termSaiIni == termSaiFim) return;
  if (millis() - ult < 15) return;
  ult = millis();
  NimBLECharacteristic* lc = nullptr;
  for (auto& m : maps) if (m.isMain) lc = m.local;
  if (!lc) return;
  for (int k = 0; k < 3 && termSaiIni != termSaiFim; k++) {   // ate 3 quadros a cada 15 ms (~2,4 KB/s)
    uint8_t p[20] = {0xAA, 0x55, 0x06};
    uint8_t n = 0;
    uint16_t ini0, pos;
    portENTER_CRITICAL(&termMux);                              // so espia: o pedaco so sai da fila se o envio der certo
    ini0 = pos = termSaiIni;
    while (n < 12 && pos != termSaiFim) { p[4 + n++] = termSai[pos]; pos = (pos + 1) % sizeof(termSai); }
    portEXIT_CRITICAL(&termMux);
    p[3] = n;
    memcpy(p + 16, C3_MARCA, 4);
    if (!lc->notify(p, sizeof(p), termHandle)) break;          // BLE lotado: tenta o mesmo pedaco daqui a 15 ms
    portENTER_CRITICAL(&termMux);
    if (termSaiIni == ini0) termSaiIni = pos;                  // (se a fila foi zerada nesse meio-tempo, nao mexe)
    portEXIT_CRITICAL(&termMux);
  }
}

// ---- canal com o display: executa os comandos e manda o estado ----
static void canalLoop() {
  CanalCmd cc;
  while (xQueueReceive(canalQ, &cc, 0) == pdTRUE) {
    Serial.printf("[canal] comando %u (%u)\n", cc.cmd, cc.arg);
    switch (cc.cmd) {
      case C3_HELLO:      break;                                    // so pede o estado
      case C3_PISCA:      if (cc.arg == 1 || cc.arg == 2) piscaToggle(cc.arg); break;
      case C3_LUZBASE:    if (cc.arg < 4) luzSetBase(cc.arg); break;
      case C3_BUZEXT:     buzExtEnviar(cc.arg); break;
      case C3_FREIOAUTO:  FREIO_AUTO = cc.arg != 0;
                          prefs.begin("c3cfg", false); prefs.putBool("FREIO_AUTO", FREIO_AUTO); prefs.end();
                          break;
      case C3_FREIOTESTE: freioTesteAte = millis() + 2500; break;
      case C3_TESTE433:   tx433Teste = !tx433Teste; break;
      case C3_LED_MODO:   if (cc.arg < LED_NMODOS) { ledModo = cc.arg; fitaGuardar(); } break;
      case C3_LED_BRILHO: ledBrilho = min((int)cc.arg, LED_BRILHO_MAX); fitaGuardar(); break;
      case C3_LED_COR:                                    // indice da LED_PAL
        if (cc.arg < 8) { memcpy(ledCor, LED_PAL[cc.arg], 3); if (ledModo == LED_OFF) ledModo = LED_FIXA; fitaGuardar(); }
        break;
      case C3_LED_FLAGS:  ledPiscas = cc.arg & 1; ledFreio = cc.arg & 2;     // bit2 blocos arco-iris, bit3 auto andando = tracejado
                          ledTracArco = cc.arg & 4; ledAutoTrac = cc.arg & 8; fitaGuardar(); break;
      case C3_SOM:        somLigado = cc.arg != 0; som::ligar(somLigado); somGuardar(); break;
      case C3_SOM_MOTOR:  if (cc.arg <= 3) { somMotor = cc.arg; som::motor(somMotor); somGuardar(); } break;
      case C3_SOM_VOL:    somVol = min((int)cc.arg, 100); som::volume(somVol); somGuardar(); break;
      case C3_SOM_BUZ:    if (cc.arg & 0x80) som::buzina(cc.arg & 0x7F, true); else som::buzina(0, false); break;
      case C3_SOM_PNEU:   somPneu = cc.arg != 0; som::pneu(somPneu); somGuardar(); break;
      case C3_MO_CON: case C3_MO_LIGA: case C3_MO_COR: case C3_MO_BRILHO: case C3_MO_EF: case C3_MO_VEL: case C3_MO_DEMO:
                          moComando(cc.cmd, cc.arg); break;
    }
    estadoMudou = true;
  }
  // estado: na hora quando muda, e a cada 2 s de qualquer jeito (o display sabe que o C3 esta vivo)
  static uint8_t ultimo[13] = {0xFF};
  int apps = appConns - (displayHandle != BLE_HS_CONN_HANDLE_NONE ? 1 : 0);   // sem contar o display
  uint8_t corIdx = 255;                                 // 255 = cor fora da paleta (veio do Serial)
  for (int c = 0; c < 8; c++) if (memcmp(ledCor, LED_PAL[c], 3) == 0) corIdx = c;
  uint8_t e[13] = { (uint8_t)luzBase, (uint8_t)piscaAtivo, (uint8_t)freioAtivo, (uint8_t)FREIO_AUTO,
                    (uint8_t)tx433Teste, evBotao, evSeq, (uint8_t)tx433Ok, (uint8_t)(apps > 0 ? apps : 0),
                    (uint8_t)ledModo, (uint8_t)ledBrilho, corIdx, (uint8_t)((ledPiscas ? 1 : 0) | (ledFreio ? 2 : 0) | (ledTracArco ? 4 : 0) | (ledAutoTrac ? 8 : 0)) };
  if (memcmp(e, ultimo, 13) != 0) estadoMudou = true;
  // controle BLE e radar: AA 55 04 [ctrl] [bat ctrl] [radar] [controles lembrados] [bat radar] [farol] ... EE 53 31 36
  //   ctrl / radar: 0 nenhum configurado, 1 configurado mas desligado/longe, 2 conectado, 3 pareando; bat 255 = sem leitura
  uint8_t ctrlEst = ctrlParear ? 3 : ctrlConectado() ? 2 : ctrlLigado() ? 1 : 0;
  uint8_t radarEst = radarParear ? 3 : radarConectado() ? 2 : radarLigado() ? 1 : 0;
  //   farol: ultimo pedido, 1 liga, 2 desliga, 3 auto (0 = ninguem pediu ainda)
  uint8_t xAgora[6] = { ctrlEst, (uint8_t)(ctrlConectado() && ctrlBat >= 0 ? ctrlBat : 255), radarEst, (uint8_t)ctrlNL,
                        (uint8_t)(radarConectado() && radarBat >= 0 ? radarBat : 255), (uint8_t)(farolCtrl + 1) };
  static uint8_t xUlt[6] = {0xFF};
  if (memcmp(xAgora, xUlt, 6) != 0) { estadoMudou = true; memcpy(xUlt, xAgora, 6); }
  static uint8_t somUlt[4] = {0xFF};
  uint8_t somAgora[4] = { (uint8_t)som::estLigado, som::estMotor, som::estVol, som::estPneu };
  if (memcmp(somAgora, somUlt, 4) != 0) { estadoMudou = true; memcpy(somUlt, somAgora, 4); }
  // os 4 quadros de estado saem um por vez, com 10 ms entre eles: ate 16 avisos de uma vez so podiam
  // esgotar os buffers do BLE e fazer perder dados da roda
  static uint8_t quadros[4][20], faltam = 0;
  static uint32_t tQuadro = 0;
  if (faltam) {
    if (millis() - tQuadro < 10) return;
    NimBLECharacteristic* c = nullptr;
    for (auto& m : maps) if (m.isMain) c = m.local;
    if (c) for (int i = 0; i < MAX_CANAL; i++) {
      uint16_t h = canalHandles[i];
      if (h != BLE_HS_CONN_HANDLE_NONE) c->notify(quadros[4 - faltam], 20, h);
    }
    faltam--; tQuadro = millis();
    return;
  }
  static uint32_t tEnvio = 0;
  if (canalQtd() == 0 || (!estadoMudou && millis() - tEnvio < 2000)) return;
  uint8_t p[20] = {0xAA, 0x55, 0x02};
  memcpy(p + 3, e, 13);                          // bytes 3..15
  memcpy(p + 16, C3_MARCA, 4);
  memcpy(quadros[0], p, 20);
  // estado do som: AA 55 03 [ligado] [motor] [vol] [pneu] [tocando] [cpu%] [km/h] ... EE 53 31 36
  uint8_t q[20] = {0xAA, 0x55, 0x03, (uint8_t)som::estLigado, som::estMotor, som::estVol, som::estPneu,
                   (uint8_t)som::estTocando, (uint8_t)min((uint32_t)255, (uint32_t)som::estCarga),
                   (uint8_t)min(255.0f, (float)som::estV)};
  memcpy(q + 16, C3_MARCA, 4);
  memcpy(quadros[1], q, 20);
  uint8_t x[20] = {0xAA, 0x55, 0x04};
  memcpy(x + 3, xAgora, 6);
  memcpy(x + 16, C3_MARCA, 4);
  memcpy(quadros[2], x, 20);
  uint8_t mo[20] = {0xAA, 0x55, 0x0A, moSituacao(), (uint8_t)moLigada, moModo, moR, moG, moB, moBrilho, moEf, moVel, (uint8_t)moDemo};
  memcpy(mo + 16, C3_MARCA, 4);
  memcpy(quadros[3], mo, 20);
  memcpy(ultimo, e, 13);
  faltam = 4;
  estadoMudou = false;
  tEnvio = millis();
}

// 2a palavra da linha ("433 e" -> "e"; "433" sozinho -> "")
static String palavra2(const String& s) {
  int i = s.indexOf(' ');
  if (i < 0) return "";
  String r = s.substring(i + 1); r.trim();
  int j = r.indexOf(' ');
  return j < 0 ? r : r.substring(0, j);
}

// ================= Configuracao / console =================
static void carregarConfig() {
  prefs.begin("c3cfg", true);
  for (auto& o : OPCOES_BOOL)  *o.valor = prefs.getBool(o.nome, o.padrao);
  for (auto& o : OPCOES_TEXTO) *o.valor = prefs.getString(o.nome, o.padrao);
  appsMaxCtrl = constrain(prefs.getInt("apps_ctrl", MAX_APPS), 1, MAX_APPS);
  prefs.end();
}
static void mostrarConfig() {
  Serial.println("--- configuracao ---");
  for (auto& o : OPCOES_BOOL)  Serial.printf("  %-16s = %s\n", o.nome, *o.valor ? "true" : "false");
  for (auto& o : OPCOES_TEXTO) Serial.printf("  %-16s = \"%s\"\n", o.nome, o.valor->c_str());
}
static bool comandoConfig(String linha, bool peloBle) {
  linha.trim();
  if (linha == "config") { mostrarConfig(); return true; }
  if (linha == "config padrao") {
    if (peloBle) { Serial.println("config padrao: so pelo cabo USB"); return true; }
    buscaReinicia();
    prefs.begin("c3cfg", false); prefs.clear(); prefs.end();
    for (auto& o : OPCOES_BOOL)  *o.valor = o.padrao;
    for (auto& o : OPCOES_TEXTO) *o.valor = o.padrao;
    Serial.println("Configuracao de fabrica restaurada (luz base, fitas e vagas de app: ao reiniciar)");
    mostrarConfig();
    return true;
  }
  linha.replace("=", " ");
  int esp = linha.indexOf(' ');
  String nome = (esp < 0) ? linha : linha.substring(0, esp);
  String valor = (esp < 0) ? "" : linha.substring(esp + 1);
  nome.trim(); valor.trim(); nome.toUpperCase();
  for (auto& o : OPCOES_BOOL) {
    if (nome != o.nome) continue;
    String v = valor; v.toLowerCase();
    bool novo;
    if (v == "true" || v == "1" || v == "on") novo = true;
    else if (v == "false" || v == "0" || v == "off") novo = false;
    else { Serial.printf("%s = %s  (use true/false)\n", o.nome, *o.valor ? "true" : "false"); return true; }
    *o.valor = novo;
    prefs.begin("c3cfg", false); prefs.putBool(o.nome, novo); prefs.end();
    Serial.printf("%s = %s (salvo)\n", o.nome, novo ? "true" : "false");
    return true;
  }
  for (auto& o : OPCOES_TEXTO) {
    if (nome != o.nome) continue;
    if (!valor.length()) { Serial.printf("%s = \"%s\"\n", o.nome, o.valor->c_str()); return true; }
    // o terminal pelo BLE nao tem senha: qualquer um por perto poderia trocar a roda do C3
    if (peloBle) { Serial.printf("%s: por seguranca, so muda pelo cabo USB\n", o.nome); return true; }
    valor.replace("\"", "");
    buscaReinicia();                                        // (a busca le este texto na tarefa do BLE)
    *o.valor = valor;
    prefs.begin("c3cfg", false); prefs.putString(o.nome, valor); prefs.end();
    Serial.printf("%s = \"%s\" (salvo; vale na proxima busca pela roda)\n", o.nome, valor.c_str());
    return true;
  }
  return false;
}

// comandos que mexem no controle, no radar ou na roda esperam a tarefa "conexao" terminar o que esta fazendo
static String cmdAdiado = "";
static bool cmdPrecisaEsperar(const String& s) {
  if (!cxOcupada()) return false;
  if (s.startsWith("ctrl parear") || s.startsWith("ctrl esquecer") || s.startsWith("ctrl limpa") || s.startsWith("ctrl apaga")) return true;
  if (s.startsWith("radar parear") || s.startsWith("radar esquecer") || s.startsWith("radar desc")) return true;
  String u = s; u.toUpperCase();
  return u.startsWith("CONFIG PADRAO") || u.startsWith("TARGET_MAC") || u.startsWith("NAME_FILTER");
}
static void handleSerialConsole() {
  static char line[160];
  static int n = 0;
  static bool linhaBle = false, adiadoBle = false;
  while (Serial.available() || (cmdAdiado.length() && !cxOcupada())) {
    bool peloBle;
    if (cmdAdiado.length() && !cxOcupada()) {
      strlcpy(line, cmdAdiado.c_str(), sizeof(line));
      cmdAdiado = ""; n = 0; peloBle = adiadoBle;
    } else {
      char c = Serial.read();
      if (Serial.doBle) linhaBle = true;
      if (c == '\r') continue;
      if (c != '\n') { if (n < (int)sizeof(line) - 1) line[n++] = c; continue; }
      line[n] = 0; n = 0;
      peloBle = linhaBle; linhaBle = false;
    }
    String orig = String(line); orig.trim();
    if (cmdPrecisaEsperar(orig)) {
      cmdAdiado = orig; adiadoBle = peloBle;
      Serial.println("(conectando em outro aparelho agora; faco isso assim que terminar)");
      continue;
    }
    if (comandoConfig(String(line), peloBle)) continue;
    if (orig == "freio") { freioTesteAte = millis() + 2500; Serial.println("[freio] teste: 2,5 s"); continue; }
    if (orig.startsWith("433 raw ")) {           // 433 raw <hexa> [curto longo]
      String resto = orig.substring(8); resto.trim();
      int e1 = resto.indexOf(' ');
      String hx = e1 < 0 ? resto : resto.substring(0, e1);
      uint16_t cu = BUZ_CURTO, lo = BUZ_LONGO;
      if (e1 >= 0) { String t = resto.substring(e1 + 1); t.trim(); int e2 = t.indexOf(' ');
                     if (e2 > 0) { cu = t.substring(0, e2).toInt(); lo = t.substring(e2 + 1).toInt(); } }
      tx433Raw(hx.c_str(), cu, lo, true);
      continue;
    }
    if (orig.startsWith("433")) {                // 433 e|d|x|l|v|p|teste
      String a = palavra2(orig);
      if (a == "e") piscaToggle(1);
      else if (a == "d") piscaToggle(2);
      else if (a == "x") luzSetBase(LUZ_OFF);
      else if (a == "l") luzSetBase(LUZ_LARANJA);
      else if (a == "v") luzSetBase(LUZ_VERMELHO);
      else if (a == "p") luzSetBase(LUZ_PISCANDO);
      else if (a == "teste") { tx433Teste = !tx433Teste; Serial.printf("433 teste: %s\n", tx433Teste ? "LIGADO (rajadas 00 9F 1E NN)" : "desligado"); }
      else Serial.printf("433: %s | base=%s pisca=%d freio=%s  (use: 433 e|d|x|l|v|p|teste | 433 raw <hexa>)\n",
                         tx433Ok ? "ok" : "sem RMT", LUZ_NOME[luzBase], piscaAtivo, freioAtivo ? "SIM" : "nao");
      continue;
    }
    if (orig.startsWith("apps max")) {                    // vagas de app quando ha controle BLE (1 a MAX_APPS)
      int n = orig.substring(8).toInt();
      if (n >= 1 && n <= MAX_APPS) {
        appsMaxCtrl = n; advDirty = true;
        prefs.begin("c3cfg", false); prefs.putInt("apps_ctrl", n); prefs.end();
      }
      Serial.printf("[apps] com controle BLE: ate %d apps (o display conta como app) | agora: %d/%d\n", appsMaxCtrl, appConns, appsMax());
      continue;
    }
    if (orig == "led" || orig.startsWith("led ")) { ledComando(orig.substring(3)); continue; }
    if (orig == "som" || orig.startsWith("som ")) { somComando(orig.substring(3)); continue; }
    if (orig == "ctrl" || orig.startsWith("ctrl ")) { ctrlComando(orig.substring(4)); continue; }
    if (orig == "radar" || orig.startsWith("radar ")) { radarComando(orig.substring(5)); continue; }
    if (orig == "mochila" || orig.startsWith("mochila ")) { moConsole(orig.substring(7)); continue; }
    if (orig == "eventos") { Ev::mostra(); continue; }
    if (orig.startsWith("roda ")) {                       // comandos para a propria roda (iguais aos do display)
      String a = orig.substring(5); a.trim();
      if (a == "vol+") rodaVol(+1); else if (a == "vol-") rodaVol(-1);
      else if (a == "farol") rodaFarol(); else if (a == "leds") rodaLedsTroca();
      else if (a == "buz") sendKs(0x88, 0, 0, 0, 0);
      else Serial.println("use: roda vol+ | roda vol- | roda farol (liga>desliga>auto) | roda leds | roda buz");
      continue;
    }
    if (orig.startsWith("buz")) {                // buz AA (buzina externa), buz 33 (desliga alarme)...
      String a = palavra2(orig);
      if (a.length()) buzExtEnviar((uint8_t)strtoul(a.c_str(), nullptr, 16));
      else Serial.println("use: buz AA (buzina) | 99 vol+ | CC vol- | 55 alarme liga | 33 desliga | 66/FF troca o som");
      continue;
    }
    if (orig == "status") {
      Serial.printf("MAC do C3 (para o display: TARGET_MAC = ...): %s | display: %s | no canal: %d\n",
                    NimBLEDevice::getAddress().toString().c_str(),
                    displayHandle != BLE_HS_CONN_HANDLE_NONE ? "conectado" : "nao", canalQtd());
      Serial.printf("%s | roda: %s | apps: %d/%d | dados: %s | %.1f km/h %.2f A %.1f V pwm %d\n", VERSAO,
                    mainRemote ? "conectada" : "nao", appConns, appsMax(),
                    msSemDados() < 2000 ? "chegando" : "parados", wd.speed, wd.current, wd.voltage, wd.pwm);
      Serial.printf("memoria livre: %lu (menor ate agora %lu) | sobra de pilha: loop %u, BLE %u, conexao %u | conexao: %s\n",
                    (unsigned long)ESP.getFreeHeap(), (unsigned long)ESP.getMinFreeHeap(),
                    (unsigned)uxTaskGetStackHighWaterMark(nullptr), bleTask ? (unsigned)uxTaskGetStackHighWaterMark(bleTask) : 0,
                    cxTask ? (unsigned)uxTaskGetStackHighWaterMark(cxTask) : 0, cxOcupada() ? "trabalhando" : "livre");
      if (hrQuando && millis() - hrQuando < 10000 && hrBpm) Serial.printf("batimentos (do Garmin): %u bpm\n", hrBpm);
      else Serial.println("batimentos (do Garmin): nao chegam");
      continue;
    }
    char* save;
    char* tok = strtok_r(line, " ", &save);
    if (!tok) continue;
    String nome = tok;
    uint8_t v[24]; int cnt = 0;
    while ((tok = strtok_r(nullptr, " ", &save)) && cnt < 24) v[cnt++] = strtoul(tok, nullptr, 16);
    NimBLERemoteCharacteristic* r = mainRemote;
    uint8_t p[20] = {0xAA, 0x55};
    if (nome == "t" && cnt == 3 && v[1] >= 2 && v[1] <= 15) {
      p[v[1]] = v[2]; p[16] = v[0]; p[17] = 0x14; p[18] = 0x5A; p[19] = 0x5A;
    } else if (nome == "raw" && cnt == 20) {
      memcpy(p, v, 20);
    } else {
      Serial.println("comandos: status | config | config padrao | NOME = valor (ex.: DUMP_HEX = true, FREIO_AUTO = off)");
      Serial.println("          433 e|d (piscas) | 433 x|l|v|p (luz base) | 433 teste | 433 raw <hexa> | buz <cmd> | freio");
      Serial.println("          led | led modo 0-5 (5 tracejado) | led blocos arco/cor | led sim N/off | led auto tracejado/arcoiris | led cor R G B | led brilho 0-80 | led off | led piscas on/off | led freio on/off | led teste");
      Serial.println("          som | som on/off | som motor 0-3 | som vol 0-100 | som buz 0-8 | som pneu on/off | som sim <km/h>|off");
      Serial.println("          roda vol+ | roda vol- | roda farol | roda leds | roda buz   (volume/luzes da propria roda)");
      Serial.println("          ctrl (controle BLE de dedo: parear, aprende, apaga, limpa, esquecer)");
      Serial.println("          radar | radar parear | radar esquecer | radar log on/off | radar desc   (radar Garmin Varia)");
      Serial.println("          mochila | mochila conecta|solta|liga|desliga|cor 0-5|brilho N|ef N|vel N|demo   (LEDs da mochila)");
      Serial.println("          eventos   (diario: roda/apps/controle/radar caindo e voltando)");
      Serial.println("          apps max 1-4 (vagas de app com controle BLE; o display conta como app; 4 precisa do patch com 8 conexoes)");
      Serial.println("          t <cmd> <pos 2-15> <valor> (hexa, ex.: t 88 2 0 = buzina) | raw <20 bytes hexa>");
      continue;
    }
    if (!r) { Serial.println("Roda nao conectada"); continue; }
    r->writeValue(p, sizeof(p), false);
    printHex("D> ", p, sizeof(p));
  }
}

static void ledLoop() {
  bool roda = mainRemote != nullptr;
  uint32_t t = millis();
  bool aceso;
  if (!roda)              aceso = (t / 100) % 2;          // procurando: rapido
  else if (appConns == 0) aceso = (t / 700) % 2;          // roda ok, ninguem conectado: devagar
  else                    aceso = true;                   // roda + apps: aceso direto
  digitalWrite(PIN_LED, aceso ? LOW : HIGH);              // LED aceso em LOW
}

// BMS -> app/Garmin (o Garmin so le quadros de 20 bytes, entao nao ve o BMS da roda direto):
//   AA 55 09 [3] % medio [4] % pack1 [5] % pack2 [6] temp max+40 [7] temp pack1+40 [8] temp pack2+40
//   (255 = nao chegou) ... EE 53 31 36 - a cada 3 s, para quem esta no canal (menos o display, que le o BMS)
static void bmsCanal() {
  static uint32_t tUlt = 0;
  if (millis() - tUlt < 3000 || wd.bmsQuando == 0 || canalQtd() == 0) return;
  tUlt = millis();
  NimBLECharacteristic* lc = nullptr;
  for (auto& mp : maps) if (mp.isMain) lc = mp.local;
  if (!lc) return;
  uint8_t p[20] = {0xAA, 0x55, 0x09};
  float soma = 0; int ns = 0; float tmax = -100;
  for (int i = 0; i < 2; i++) {
    float s = wd.socPack[i], t = wd.tempPack[i];
    p[4 + i] = s >= 0 ? (uint8_t)(s + 0.5f) : 255;
    p[7 + i] = t > -40 ? (uint8_t)(t + 40.5f) : 255;
    if (s >= 0) { soma += s; ns++; }
    if (t > tmax) tmax = t;
  }
  p[3] = ns ? (uint8_t)(soma / ns + 0.5f) : 255;
  p[6] = tmax > -40 ? (uint8_t)(tmax + 40.5f) : 255;
  memcpy(p + 16, C3_MARCA, 4);
  for (int i = 0; i < MAX_CANAL; i++) {
    uint16_t h = canalHandles[i];
    if (h == BLE_HS_CONN_HANDLE_NONE || h == displayHandle) continue;
    lc->notify(p, sizeof(p), h);
  }
}

// batimentos do Garmin -> apps (menos o display e quem mandou)
static void hrCanal() {
  if (!hrNovo) return;
  hrNovo = false;
  NimBLECharacteristic* lc = nullptr;
  for (auto& mp : maps) if (mp.isMain) lc = mp.local;
  if (!lc) return;
  uint8_t p[20] = {0xAA, 0x55, 0x0B, hrBpm};
  memcpy(p + 16, C3_MARCA, 4);
  for (int i = 0; i < MAX_CANAL; i++) {
    uint16_t h = canalHandles[i];
    if (h == BLE_HS_CONN_HANDLE_NONE || h == displayHandle || h == hrDe) continue;
    lc->notify(p, sizeof(p), h);
  }
}

// radar -> display/app: AA 55 07 [n] [dist m][vel km/h] x ate 6 (mais perto primeiro) ... EE 53 31 36
//                  e   AA 55 08 [n] [id][dist m][vel km/h] x ate 4 (com o id: o app usa para o bipe "falta X s")
// manda a cada pacote novo do radar (ate ~7/s com veiculo) e uma vez quando fica livre
static void radarCanal() {
  static uint8_t ultN = 0xFF, ultD[6], ultV[6];
  uint8_t n = radarConectado() ? radarN : 0;
  uint8_t m = n > 6 ? 6 : n;
  bool igual = n == ultN;
  for (int i = 0; igual && i < m; i++) if (ultD[i] != radarDist[i] || ultV[i] != radarVel[i]) igual = false;
  static uint32_t tUlt = 0;
  if (igual && (millis() - tUlt < 3000 || !radarLigado())) return;
  if (canalQtd() == 0) return;
  NimBLECharacteristic* lc = nullptr;
  for (auto& mp : maps) if (mp.isMain) lc = mp.local;
  if (!lc) return;
  uint8_t p[20] = {0xAA, 0x55, 0x07, n};
  for (int i = 0; i < m; i++) { p[4 + i * 2] = radarDist[i]; p[5 + i * 2] = radarVel[i]; ultD[i] = radarDist[i]; ultV[i] = radarVel[i]; }
  memcpy(p + 16, C3_MARCA, 4);
  uint8_t q[20] = {0xAA, 0x55, 0x08, n};
  for (int i = 0; i < m && i < 4; i++) { q[4 + i * 3] = radarId[i]; q[5 + i * 3] = radarDist[i]; q[6 + i * 3] = radarVel[i]; }
  memcpy(q + 16, C3_MARCA, 4);
  for (int i = 0; i < MAX_CANAL; i++) {
    uint16_t h = canalHandles[i];
    if (h == BLE_HS_CONN_HANDLE_NONE) continue;
    lc->notify(p, sizeof(p), h);
    if (h != displayHandle) lc->notify(q, sizeof(q), h);          // o display nao precisa do 0x08
  }
  ultN = n; tUlt = millis();
}

// ================= Tarefa "conexao" =================
static void cxTarefa(void*) {
  for (;;) {
    xSemaphoreTake(cxVai, portMAX_DELAY);
    bool ok = false;
    switch (cxTipo) {
      case CX_RODA:    ok = rodaConecta(); break;
      case CX_ASSINA:  ok = rodaAssina(); break;
      case CX_CTRL:    ok = ctrlConecta(); break;
      case CX_RADAR:   ok = radarConecta(); break;
      case CX_MOCHILA: ok = moConecta(); break;
      case CX_ESCRITA: processWrites(); syncSubscriptions(); ok = true; break;
    }
    cxOk = ok;
    cxFim = true;                                  // daqui em diante e com o loop (cxLoop)
  }
}
static void rodaFalhou() {
  Serial.println("Falha na conexao, procurando de novo"); Ev::add("falha ao conectar na roda");
  if (rodaCaiu || (client && !client->isConnected())) mainRemote = nullptr;   // nunca aponta para conexao morta
  if (!mainRemote) needScan = true;
}
static void cxLoop() {
  if (cxTipo != CX_NADA) {
    if (!cxFim) return;
    cxFim = false;
    uint8_t era = cxTipo; bool ok = cxOk;
    if (millis() - cxDesde > 1000 && era != CX_ASSINA)
      Serial.printf("[conexao] %s levou %lu ms (o loop seguiu rodando)\n", era == CX_RODA ? "roda" : era == CX_CTRL ? "controle" : era == CX_RADAR ? "radar" : era == CX_MOCHILA ? "mochila" : "escrita",
                    (unsigned long)(millis() - cxDesde));
    cxTipo = CX_NADA;
    if (era == CX_RODA) {
      if (ok) {
        xQueueReset(writeQ);                                   // escritas de antes da queda nao valem mais
        mapGatt();
        if (rodaCaiu || !client->isConnected()) mainRemote = nullptr;   // caiu entre a tarefa e aqui
        if (mainRemote) { cxComeca(CX_ASSINA); return; }
        if (client->isConnected()) client->disconnect();
      }
      rodaFalhou();
    } else if (era == CX_ASSINA) {
      if (ok && mainRemote) {
        needScan = false;                                      // sobra de uma queda no meio da conexao
        if (!mainRemote) needScan = true;                      // (e se caiu exatamente agora)
        startAdvertisingAsWheel(); Serial.println("Ponte pronta"); Ev::add("roda conectada - ponte pronta");
      } else rodaFalhou();
    } else if (era == CX_CTRL) {
      ctrlPronto(ok);
      if (!mainRemote) needScan = true;                        // a busca da roda tinha parado
    } else if (era == CX_RADAR) {
      radarPronto(ok);
      if (!mainRemote) needScan = true;
    } else if (era == CX_MOCHILA) {
      moPronto(ok);
      if (!mainRemote) needScan = true;
    }
    return;                                                    // o proximo trabalho fica para a proxima volta
  }
  // livre: a roda sempre primeiro
  if (doConnect) { doConnect = false; buscaPara(); cxComeca(CX_RODA); return; }
  if (needScan) { needScan = false; startScan(); return; }
  buscaVigia();
  static uint32_t tSub = 0;
  if (mainRemote && (uxQueueMessagesWaiting(writeQ) || (subsPendente() && millis() - tSub > 2000))) {
    tSub = millis(); cxComeca(CX_ESCRITA); return;
  }
  if (ctrlPendente)  { ctrlPendente = false;  buscaPara(); if (!doConnect) cxComeca(CX_CTRL); return; }
  if (radarPendente) { radarPendente = false; buscaPara(); if (!doConnect) cxComeca(CX_RADAR); return; }
  if (moPendente && mainRemote) { moPendente = false; buscaPara(); cxComeca(CX_MOCHILA); estadoMudou = true; return; }
}

// O loop() nao pode parar (luz de freio!). Se parar, o diario conta quanto. E avisa se a memoria estiver acabando.
static void loopVigia() {
  static uint32_t ult = 0, tEv = 0, pior = 0;
  uint32_t agora = millis();
  if (ult && agora - ult > 300 && agora - ult > pior) pior = agora - ult;
  ult = agora;
  if (pior && agora - tEv > 5000) { Ev::add("LOOP PAROU por %lu ms", (unsigned long)pior); Serial.printf("[loop] parou por %lu ms\n", (unsigned long)pior); pior = 0; tEv = agora; }
  static uint32_t tMem = 0; static bool avisou = false;
  if (!avisou && agora - tMem > 10000) {
    tMem = agora;
    if (ESP.getFreeHeap() < 15000) { avisou = true; Ev::add("MEMORIA BAIXA: %lu bytes livres", (unsigned long)ESP.getFreeHeap()); }
  }
}

void setup() {
  Serial.begin(115200);
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  delay(1500);                                            // tempo do USB CDC aparecer
  Serial.printf("\n=== S16 Companion - ponte C3 %s ===\n", VERSAO);
  Ev::add("C3 ligou (%s) - motivo do reinicio %d (1 liga, 3 software, 4 erro, 6/7 watchdog, 9 queda de tensao)", VERSAO, (int)esp_reset_reason());
  carregarConfig();
  Serial.printf("Procurando a roda: %s\n", (TARGET_MAC.length() && TARGET_MAC != "-") ? TARGET_MAC.c_str() : NAME_FILTER.c_str());
  writeQ = xQueueCreate(16, sizeof(PendingWrite));
  canalQ = xQueueCreate(24, sizeof(CanalCmd));
  NimBLEDevice::init("");
  Serial.printf("MAC deste C3: %s  (no display: TARGET_MAC = este MAC)\n", NimBLEDevice::getAddress().toString().c_str());
  NimBLEDevice::setMTU(247);
  NimBLEDevice::setSecurityAuth(true, false, true);          // controle BLE: pareamento "just works"
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_NO_INPUT_OUTPUT);
  ctrlQ = xQueueCreate(24, sizeof(CtrlPkt));
  ctrlCarregar();
  radarCarregar();
  moCarregar();
  if (ctrlNL) Serial.printf("Controles BLE lembrados: %d, %d comandos na tabela\n", ctrlNL, ctrlNMapa);
  server = NimBLEDevice::createServer();
  server->setCallbacks(&serverCB, false);
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(&scanCB, false);
  scan->setActiveScan(true);
  scan->setInterval(100);
  scan->setWindow(99);
  radio433Setup();
  fitasSetup();                // depois do 433: ele fica com um canal RMT, as fitas com o outro
  somSetup();                  // I2S + tarefa do som (v2)
  cxVai = xSemaphoreCreateBinary();
  if (xTaskCreate(cxTarefa, "conexao", 7168, nullptr, 1, &cxTask) != pdPASS) Serial.println("ERRO: sem memoria para a tarefa de conexao");
  startScan();
}

void loop() {
  loopVigia();
  cxLoop();                    // conexoes: roda, controle, radar (a tarefa "conexao" faz, aqui so decide)
  handleSerialConsole();
  updateAdvertising();
  rx433Loop();                 // controle 433
  freioLoop();                 // luz de freio pela corrente da roda
  buzExtLoop();                // comandos da buzina externa
  tx433Loop();                 // comandos das lanternas
  tx433TesteLoop();            // '433 teste'
  canalLoop();                 // comandos do display / estado para ele
  termLoop();                  // terminal do app (saida do Serial)
  fitasLoop();                 // fitas de LED da roda (uma por vez, sem travar)
  somLoop();                   // (o som roda na tarefa dele; aqui so o "som buz" do Serial)
  ctrlLoop();                  // controle BLE de dedo
  radarLoop();                 // radar traseiro
  moLoop();                    // mochila de LEDs
  radarCanal();                // veiculos do radar -> display/app
  hrCanal();                   // batimentos do Garmin -> app
  bmsCanal();                  // % e temperatura dos packs -> app/Garmin
  ledLoop();
  delay(1);
}
