// S16 Companion - painel: Bluetooth (conexao com o C3 e decodificacao dos quadros da roda)
// (veja o cabecalho em S16PainelApp.mc)
import Toybox.BluetoothLowEnergy;
import Toybox.Lang;
import Toybox.System;
import Toybox.WatchUi;

class RodaBle extends BluetoothLowEnergy.BleDelegate {
    // ---- situacao da conexao ----
    var estado = "iniciando";          // texto curto para a tela
    var conectado = false;
    var dispositivo = null;
    var caracteristica = null;          // FFE1 (para mandar o HELLO)
    var escrevendo = false;
    var rejeitados = [];               // ScanResults que eram a roda (nao o C3)
    var candidato = null;              // o ScanResult em que estamos conectando (ainda nao confirmado)
    var helloDesde = 0;                // System.getTimer() do primeiro HELLO desta conexao
    var helloUltimo = 0;
    var ehC3 = false;                  // o canal respondeu: e mesmo o C3

    // ---- dados da roda (quadros KingSong de 20 bytes) ----
    var quandoA9 = 0;                  // System.getTimer() do ultimo A9 (dados ao vivo)
    var vel = 0.0;                     // km/h
    var tensao = 0.0;                  // V
    var corrente = 0.0;                // A (negativa = regenerando)
    var tempPlaca = 0.0;               // C
    var totalKm = 0.0;                 // hodometro
    var tripKm = 0.0;                  // km desde que a roda ligou
    var maxRoda = 0.0;                 // km/h maxima desde que a roda ligou
    var tempMotor = -100.0;            // C (-100 = ainda nao chegou)
    var pwm = -1;                      // % (-1 = ainda nao chegou)
    var limite = 0.0;                  // km/h (alarme da roda)
    var nome = "";

    // ---- canal do C3 ----
    var quandoCanal = 0;               // System.getTimer() do ultimo quadro do canal
    var pisca = 0;                     // 0 nenhum, 1 esquerda, 2 direita
    var freio = false;
    var ctrlEstado = 0;                // controle de dedo: 0 nenhum, 1 configurado/longe, 2 conectado, 3 pareando
    var ctrlBat = 255;                 // % (255 = sem leitura)
    var radarEstado = 0;               // igual ao ctrlEstado
    var radarBat = 255;
    var radarN = 0;                    // veiculos atras
    var radarQuando = 0;
    var apps = 0;                      // conexoes de apps no C3, contando este painel
    var socBms = -1;                   // % da bateria pelo BMS (quadro 0x09 do C3; -1 = nao chegou)
    var tempBat = -100;                // C: pack mais quente (-100 = nao chegou)
    var quandoBms = 0;
    var luzBase = -1;                  // 0 apagado, 1 laranja, 2 vermelho, 3 piscando (-1 = nao chegou)
    var ledModo = -1;                  // modo das fitas (0..5)
    var ledCor = -1;                   // cor das fitas (0..7 da paleta, 255 = outra)
    var ledAntes = 4;                  // ultimo modo aceso (o liga/desliga volta para ele)
    var ledBrilho = -1;                // 0..80 %
    var ledFlags = -1;                 // bits: 0 piscas, 1 freio, 2 blocos arco-iris, 3 andando tracejado
    var ledMexido = 0;                 // hora do ultimo comando das fitas
    var farol = -1;                    // ultimo farol pedido por qualquer lado (o C3 avisa): 0 liga, 1 desliga, 2 auto
    const MO_RGB = [255,0,0, 0,255,0, 0,0,255, 255,180,0, 0,255,255, 255,255,255];
    // mochila de LEDs (quem conecta e o C3): -1 = C3 sem suporte, 0 solta, 1 procurando, 2 conectando, 3 conectada
    var moEstado = -1;
    var moLigada = false;
    var moModo = 0;                    // 0 cor fixa, 1 efeito
    var moCor = -1;                    // 0..5 da tela, -1 = outra
    var moBrilho = 0;                  // %
    var moEfeito = 0;
    var moVel = 0;                     // %
    var moDemo = false;
    var moMexido = 0;
    var somLigado = -1;                // som do C3: 1 ligado, 0 desligado
    var somMotor = -1;                 // 0 VESS, 1 Harley, 2 Maquina, 3 V8
    var somVol = -1;                   // 0..100
    var somPneu = -1;                  // pneu cantando: 1 sim, 0 nao
    var somMexido = 0;                 // hora do ultimo comando de som (o estado antigo nao desfaz a tela)

    // batimentos do sensor pareado no Edge (0 = sem leitura); vao para o C3, que repassa ao app
    var hr = 0;
    var hrMax = 0;                   // maximo da atividade, contado pelo Edge (0 = ainda nao tem); so para a tela
    var hrMandado = -1;
    var hrQuando = 0;

    // pico do PWM, como no display: segura 5 s e desce 4 pontos por segundo
    var picoV = 0;
    var picoT = 0;

    // ---- comandos para o C3 (toques no painel): fila, uma escrita por vez ----
    var fila = [];                     // quadros de 20 bytes prontos
    var escrevendoDesde = 0;

    var svc = null;
    var chr = null;

    function initialize() {
        BleDelegate.initialize();
        svc = BluetoothLowEnergy.stringToUuid("0000ffe0-0000-1000-8000-00805f9b34fb");
        chr = BluetoothLowEnergy.stringToUuid("0000ffe1-0000-1000-8000-00805f9b34fb");
    }

    function iniciar() {
        System.println(VERSAO);
        BluetoothLowEnergy.setDelegate(self);
        try {
            BluetoothLowEnergy.registerProfile({
                :uuid => svc,
                :characteristics => [{ :uuid => chr, :descriptors => [ BluetoothLowEnergy.cccdUuid() ] }]
            });
            estado = "registrando";
        } catch (e) {
            estado = "registro: " + e.getErrorMessage();
        }
    }

    function parar() {
        try {
            BluetoothLowEnergy.setScanState(BluetoothLowEnergy.SCAN_STATE_OFF);
            if (dispositivo != null) {
                BluetoothLowEnergy.unpairDevice(dispositivo);
            }
        } catch (e) {
        }
    }

    /** Dados ao vivo chegando (A9 ha menos de 3 s). */
    function temDados() {
        return quandoA9 != 0 && System.getTimer() - quandoA9 < 3000;
    }

    /** Canal do C3 respondendo (estado ha menos de 6 s). */
    function temCanal() {
        return quandoCanal != 0 && System.getTimer() - quandoCanal < 6000;
    }

    /** O % veio do BMS (pelo C3) ha menos de 15 s? */
    function bateriaBms() {
        return socBms >= 0 && quandoBms != 0 && System.getTimer() - quandoBms < 15000;
    }

    /** Radar vendo veiculo agora. */
    function radarAtivo() {
        return radarEstado == 2 && radarN > 0 && System.getTimer() - radarQuando < 2500;
    }

    /** Pico do PWM que aparece agora (nunca abaixo do atual). */
    function picoPwm() {
        var v = picoV;
        var passou = System.getTimer() - picoT;
        if (passou > 5000) {
            v -= (passou - 5000) * 4 / 1000;
        }
        return (v > pwm) ? v : ((pwm > 0) ? pwm : 0);
    }

    /** % da bateria: o do BMS (pelo C3); sem ele, estimativa pela tensao (20 celulas, 3,3 a 4,2 V). */
    function bateria() {
        if (bateriaBms()) {
            return socBms;
        }
        var b = ((tensao / 20.0 - 3.3) / 0.9 * 100.0).toNumber();
        return (b < 0) ? 0 : ((b > 100) ? 100 : b);
    }

    // ================= chamado 1x por segundo (compute do data field) =================
    function tick() {
        if (!conectado || caracteristica == null) {
            return;
        }
        var agora = System.getTimer();
        if (escrevendo && agora - escrevendoDesde > 3000) {
            escrevendo = false;                         // a confirmacao da escrita nao veio: segue a vida
        }
        bombear();
        // ainda nao sabemos se e o C3: insiste no HELLO; em 5 s sem canal, e a roda -> larga
        if (!ehC3) {
            if (helloDesde != 0 && agora - helloDesde > 5000) {
                largarRoda();
                return;
            }
            if (agora - helloUltimo > 1500) {
                hello();
            }
        } else if (!temCanal() && agora - helloUltimo > 5000) {
            hello();                                    // o C3 reiniciou: avisa de novo
        }
        mandarHr(agora);
    }

    /** Batimentos para o C3: quando mudam, ou a cada 3 s. So com a fila vazia: os toques passam na frente. */
    function mandarHr(agora) {
        if (!ehC3 || escrevendo || fila.size() != 0) {
            return;
        }
        if (hr == hrMandado && (hr == 0 || agora - hrQuando < 3000)) {
            return;
        }
        if (comando(30, hr)) {
            hrMandado = hr;
            hrQuando = agora;
        }
    }

    function hello() {
        if (escrevendo || caracteristica == null) {
            return;
        }
        // AA 55 01 [cmd=1 HELLO] [arg=1 app] ... [16..19] = EE 53 31 36
        var p = [0xAA, 0x55, 0x01, 0x01, 0x01, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xEE, 0x53, 0x31, 0x36]b;
        try {
            caracteristica.requestWrite(p, { :writeType => BluetoothLowEnergy.WRITE_TYPE_DEFAULT });
            escrevendo = true;
            escrevendoDesde = System.getTimer();
            helloUltimo = escrevendoDesde;
            if (helloDesde == 0) {
                helloDesde = helloUltimo;
            }
        } catch (e) {
            escrevendo = false;
        }
    }

    /** Comando do canal do C3: AA 55 01 [cmd] [arg] ... EE 53 31 36 (os mesmos do display). */
    function comando(cmd, arg) {
        var p = new [20]b;
        p[0] = 0xAA; p[1] = 0x55; p[2] = 0x01; p[3] = cmd; p[4] = arg;
        p[16] = 0xEE; p[17] = 0x53; p[18] = 0x31; p[19] = 0x36;
        return enfileirar(p);
    }

    /** Comando KingSong: AA 55 [b2] [b3] ... [cmd] 14 5A 5A. O C3 repassa para a roda sem mexer. */
    function comandoRoda(cmd, b2, b3) {
        var p = new [20]b;
        p[0] = 0xAA; p[1] = 0x55; p[2] = b2; p[3] = b3;
        p[16] = cmd; p[17] = 0x14; p[18] = 0x5A; p[19] = 0x5A;
        return enfileirar(p);
    }

    function enfileirar(p) {
        if (!ehC3 || caracteristica == null || fila.size() >= 8) {
            return false;
        }
        fila.add(p);
        bombear();
        return true;
    }

    /** Manda o proximo comando da fila, se o BLE estiver livre. */
    function bombear() {
        if (escrevendo || caracteristica == null || fila.size() == 0) {
            return;
        }
        var p = fila[0];
        fila = fila.slice(1, null);
        try {
            caracteristica.requestWrite(p, { :writeType => BluetoothLowEnergy.WRITE_TYPE_DEFAULT });
            escrevendo = true;
            escrevendoDesde = System.getTimer();
        } catch (e) {
            escrevendo = false;
        }
    }

    function largarRoda() {
        estado = "era a roda; procurando o C3";
        if (candidato != null) {
            rejeitados.add(candidato);                  // nao tenta mais esse (ate o painel reiniciar)
        }
        conectado = false;
        caracteristica = null;
        try {
            if (dispositivo != null) {
                BluetoothLowEnergy.unpairDevice(dispositivo);
            }
        } catch (e) {
        }
        dispositivo = null;
        BluetoothLowEnergy.setScanState(BluetoothLowEnergy.SCAN_STATE_SCANNING);
        WatchUi.requestUpdate();
    }

    // ================= callbacks do BLE =================
    function onProfileRegister(uuid, status) {
        if (status == BluetoothLowEnergy.STATUS_SUCCESS) {
            estado = "procurando o C3";
            BluetoothLowEnergy.setScanState(BluetoothLowEnergy.SCAN_STATE_SCANNING);
        } else {
            estado = "registro falhou: " + status;
        }
        WatchUi.requestUpdate();
    }

    function onScanResults(resultados) {
        var obj = resultados.next();
        while (obj != null) {
            var r = obj as BluetoothLowEnergy.ScanResult;
            obj = resultados.next();
            var n = r.getDeviceName();
            if (n == null || n.find("KSN") != 0) {
                continue;                               // so aceita quem anuncia o nome (C3 ou roda)
            }
            var ja = false;
            for (var i = 0; i < rejeitados.size(); i++) {
                if (r.isSameDevice(rejeitados[i] as BluetoothLowEnergy.ScanResult)) {
                    ja = true;
                }
            }
            if (ja) {
                continue;
            }
            BluetoothLowEnergy.setScanState(BluetoothLowEnergy.SCAN_STATE_OFF);
            nome = n;
            ehC3 = false;
            helloDesde = 0;
            try {
                dispositivo = BluetoothLowEnergy.pairDevice(r);
                estado = "conectando";
                candidato = r;
            } catch (e) {
                estado = "pairDevice: " + e.getErrorMessage();
            }
            WatchUi.requestUpdate();
            return;
        }
    }

    function onConnectedStateChanged(device, state) {
        if (state == BluetoothLowEnergy.CONNECTION_STATE_CONNECTED) {
            conectado = true;
            escrevendo = false;
            helloDesde = 0;
            var s = device.getService(svc);
            var c = (s != null) ? s.getCharacteristic(chr) : null;
            var d = (c != null) ? c.getDescriptor(BluetoothLowEnergy.cccdUuid()) : null;
            if (d == null) {
                estado = "sem FFE1";
            } else {
                caracteristica = c;
                try {
                    d.requestWrite([0x01, 0x00]b);
                    escrevendo = true;
                    escrevendoDesde = System.getTimer();
                    estado = "assinando";
                } catch (e) {
                    estado = "assinar: " + e.getErrorMessage();
                }
            }
        } else {
            conectado = false;
            caracteristica = null;
            escrevendo = false;
            fila = [];
            farol = -1;
            hrMandado = -1;
            estado = "sem conexao (religa sozinho)";
        }
        WatchUi.requestUpdate();
    }

    function onDescriptorWrite(descriptor, status) {
        escrevendo = false;
        if (status == BluetoothLowEnergy.STATUS_SUCCESS) {
            estado = ehC3 ? "ok" : "conferindo se e o C3";
            hello();
        } else {
            estado = "assinar falhou: " + status;
        }
        WatchUi.requestUpdate();
    }

    function onCharacteristicWrite(characteristic, status) {
        escrevendo = false;
        bombear();
    }

    function onCharacteristicChanged(characteristic, v) {
        if (v.size() < 20 || v[0] != 0xAA || v[1] != 0x55) {
            return;
        }
        if (v[16] == 0xEE && v[17] == 0x53 && v[18] == 0x31 && v[19] == 0x36) {
            canal(v);
        } else {
            roda(v);
        }
    }

    // ---- quadros do canal do C3: AA 55 [tipo] ... EE 53 31 36 ----
    function canal(v) {
        quandoCanal = System.getTimer();
        if (!ehC3) {
            ehC3 = true;
            estado = "ok";
        }
        var tipo = v[2];
        if (tipo == 0x02) {                             // estado: [3] luz base [4] pisca [5] freio [11] apps [12..15] fitas: modo, brilho, cor, opcoes
            luzBase = v[3];
            pisca = v[4];
            freio = v[5] != 0;
            apps = v[11];
            if (ledMexido == 0 || System.getTimer() - ledMexido > 1500) {
                ledModo = v[12];
                ledBrilho = v[13];
                ledCor = v[14];
                ledFlags = v[15];
            }
            if (ledModo > 0) {
                ledAntes = ledModo;
            }
        } else if (tipo == 0x03) {                      // som: [3] ligado [4] motor [5] volume [6] pneu
            if (somMexido == 0 || System.getTimer() - somMexido > 1500) {
                somLigado = v[3];
                somMotor = v[4];
                somVol = v[5];
                somPneu = v[6];
            }
        } else if (tipo == 0x04) {                      // [3] controle [4] bat ctrl [5] radar [7] bat radar
            ctrlEstado = v[3];
            ctrlBat = v[4];
            radarEstado = v[5];
            radarBat = v[7];
            if (v[8] >= 1 && v[8] <= 3) {               // [8] farol (0 = o C3 nao sabe, ou C3 antigo)
                farol = v[8] - 1;
            }
        } else if (tipo == 0x0A) {                      // mochila: [3] conexao [4] ligada [5] modo [6..8] RGB
            if (moMexido == 0 || System.getTimer() - moMexido > 1500) {   // [9] brilho [10] efeito [11] veloc [12] demo
                moEstado = v[3];
                moLigada = v[4] != 0;
                moModo = v[5];
                moCor = -1;
                for (var i = 0; i < 6; i++) {
                    if (v[6] == MO_RGB[i * 3] && v[7] == MO_RGB[i * 3 + 1] && v[8] == MO_RGB[i * 3 + 2]) { moCor = i; }
                }
                moBrilho = (v[9] * 100 + 127) / 255;
                moEfeito = v[10];
                moVel = (v[11] * 100 + 127) / 255;
                moDemo = v[12] != 0;
            }
        } else if (tipo == 0x07) {                      // radar: [3] quantos veiculos
            radarN = v[3];
            radarQuando = System.getTimer();
        } else if (tipo == 0x09) {                      // BMS: [3] % medio, [6] temp max + 40 (255 = nao tem)
            if (v[3] != 255) {
                socBms = v[3];
                quandoBms = System.getTimer();
            }
            tempBat = (v[6] != 255) ? (v[6] - 40) : -100;
        }
    }

    // ---- quadros da roda (KingSong): [16] = tipo ----
    function u16(v, i) {
        return v[i] | (v[i + 1] << 8);
    }

    function roda(v) {
        var tipo = v[16];
        if (tipo == 0xA9) {
            tensao = u16(v, 2) / 100.0;
            vel = u16(v, 4) / 100.0;
            totalKm = ((u16(v, 6) << 16) | u16(v, 8)) / 1000.0;
            var c = u16(v, 10);
            if (c > 32767) {
                c -= 65536;
            }
            corrente = c / 100.0;
            tempPlaca = u16(v, 12) / 100.0;
            quandoA9 = System.getTimer();
        } else if (tipo == 0xB9) {
            tripKm = ((u16(v, 2) << 16) | u16(v, 4)) / 1000.0;
            maxRoda = u16(v, 8) / 100.0;
            tempMotor = u16(v, 14) / 100.0;
        } else if (tipo == 0xF5) {
            pwm = v[15];
            if (pwm >= picoPwm()) {
                picoV = pwm;
                picoT = System.getTimer();
            }
        } else if (tipo == 0xF6) {
            limite = u16(v, 2) / 100.0;
        }
    }
}
