// =====================================================================
// S16 Companion - data field de TESTE do BLE no Edge Explore 2
// versao: garmin-teste-202612201420
//
// O que faz: registra o servico FFE0 (a copia da roda que o C3 expoe, a mesma que o EUC World usa),
// procura o C3 (nome "KSN..." ou servico FFE0), conecta, assina a FFE1 e mostra na tela:
//   - em que passo esta (registro, procura, conexao, assinatura, recebendo)
//   - quantos quadros chegaram e quantos eram A9 (dados ao vivo da roda)
//   - velocidade e tensao decodificadas do A9 (prova de que os dados fazem sentido)
// Serve para saber se a firmware 31.35 do Explore 2 aceita o registerProfile (o bug da 31.33).
//
// Como usar: Monkey C: Build for Device -> edgeexplore2 -> copiar o .prg para GARMIN\APPS;
// no Garmin, por o campo "S16 teste BLE" numa tela de dados (de preferencia ocupando a tela toda),
// ligar a roda + C3 e abrir essa tela (nao precisa iniciar a atividade).
// =====================================================================
import Toybox.Application;
import Toybox.Lang;
import Toybox.WatchUi;

const VERSAO = "garmin-teste-202612201420";

class S16TesteApp extends Application.AppBase {
    var ble = null;

    function initialize() {
        AppBase.initialize();
    }

    function onStart(state) {
        ble = new S16Ble();
        ble.iniciar();
    }

    function onStop(state) {
        if (ble != null) {
            ble.parar();
        }
    }

    function getInitialView() {
        return [ new S16TesteView() ];
    }
}

function getApp() as S16TesteApp {
    return Application.getApp() as S16TesteApp;
}
