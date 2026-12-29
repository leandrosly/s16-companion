// =====================================================================
// S16 Companion - PAINEL do monociclo no Edge Explore 2 (data field do Connect IQ)
// versao: garmin-painel-202612282212
//
// Conecta no C3 (a ponte BLE da roda) pela copia do servico FFE0, assina a FFE1 e:
//   - mostra um painel de tela cheia: velocidade, barra do PWM com pico, bateria, corrente, temperaturas, trip,
//     maxima, piscas e freio (do canal do C3)
//   - grava no .fit da atividade campos proprios (velocidade da roda, PWM, tensao, corrente, bateria,
//     temperaturas, potencia + maximos no resumo), que aparecem como graficos no Garmin Connect
//     (so quando o app vem da loja Connect IQ - "beta app" serve -, porque o Garmin Connect busca la
//     a descricao dos graficos; instalado pelo .prg no USB, os dados ficam no .fit mas sem grafico)
//   - bateria em %: a do BMS que o C3 manda no quadro 0x09; sem ele, estimada pela tensao ("~")
//   - TOQUE (tela cheia): setas dos cantos de cima = piscas; o resto do painel abre o menu, que manda ao
//     C3 os mesmos comandos do display. Pagina 1: volume do C3, farol (liga/desliga/auto), luz base,
//     fitas liga/desliga, buzina, som. Pagina 2: volume da roda, som do motor, pneu, qual buzina, teste do
//     freio, calibrar o toque (2 alvos). Pagina 3: mochila de LEDs (quem conecta e o C3).
//     Pagina 4: fitas da roda, com tudo da tela do display (da pagina 1, o "<" cai direto nela).
//     Fecha sozinho em 10 s. Farol e volume da roda sao comandos KingSong: o C3 repassa e avisa o farol a todos.
//   - batimentos: em cima, pequeno, o maximo da atividade (do proprio Edge).
//     Mostra os do sensor pareado no Edge e manda para o C3 (comando 30), que repassa ao app do
//     celular (coluna "hr" do CSV do passeio). No .fit eles ja sao gravados pelo proprio Edge.
//   - barra de cima com icones: roda, C3, celular, gravando, controle, radar, mochila, bateria do Edge, hora
//
// Como ele sabe que e o C3 e nao a roda (os dois anunciam com o mesmo nome KSN-...): depois de assinar,
// manda o "oi" do canal (HELLO); o C3 responde com o quadro de estado marcado (EE 53 31 36). Se em 5 s
// nao vier resposta, e a roda: desconecta na hora (para nao roubar a conexao do C3) e procura de novo.
//
// Uso: Monkey C: Build for Device -> copiar bin\garmin_painel.prg para GARMIN\APPS; no Garmin, por o
// campo "S16 Painel" numa tela de dados com UM campo so (tela cheia). Em campo pequeno ele mostra so
// velocidade, PWM e bateria. Os campos do .fit so sao gravados com a atividade iniciada.
// =====================================================================
import Toybox.Application;
import Toybox.Lang;
import Toybox.WatchUi;

const VERSAO = "garmin-painel-202612282212";

class S16PainelApp extends Application.AppBase {
    var ble = null;

    function initialize() {
        AppBase.initialize();
    }

    function onStart(state) {
        ble = new RodaBle();
        ble.iniciar();
    }

    function onStop(state) {
        if (ble != null) {
            ble.parar();
        }
    }

    function getInitialView() {
        var v = new PainelView();
        return [ v, new PainelToque(v) ];
    }
}

function getApp() as S16PainelApp {
    return Application.getApp() as S16PainelApp;
}
