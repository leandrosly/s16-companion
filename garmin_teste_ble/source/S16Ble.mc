// S16 Companion - teste BLE: a parte de Bluetooth (veja o cabecalho em S16TesteApp.mc)
import Toybox.BluetoothLowEnergy;
import Toybox.Lang;
import Toybox.System;
import Toybox.WatchUi;

class S16Ble extends BluetoothLowEnergy.BleDelegate {
    var estado = "iniciando";      // texto do passo atual (vai para a tela)
    var quadros = 0;               // notificacoes recebidas na FFE1
    var a9 = 0;                    // quantas eram quadros A9 (dados ao vivo)
    var vel = 0.0;                 // km/h do ultimo A9
    var tensao = 0.0;              // V do ultimo A9
    var achado = "";               // nome do aparelho encontrado
    var ultimo = "";               // ultimos bytes recebidos (hexa, para conferir)
    var dispositivo = null;
    var svc = null;
    var chr = null;

    function initialize() {
        BleDelegate.initialize();
        // 16 bits (FFE0/FFE1) escritos no formato de 128 bits, como a API pede
        svc = BluetoothLowEnergy.stringToUuid("0000ffe0-0000-1000-8000-00805f9b34fb");
        chr = BluetoothLowEnergy.stringToUuid("0000ffe1-0000-1000-8000-00805f9b34fb");
    }

    function iniciar() {
        System.println(VERSAO);
        BluetoothLowEnergy.setDelegate(self);
        try {
            BluetoothLowEnergy.registerProfile({
                :uuid => svc,
                :characteristics => [{
                    :uuid => chr,
                    :descriptors => [ BluetoothLowEnergy.cccdUuid() ]
                }]
            });
            estado = "registrando FFE0...";
        } catch (e) {
            estado = "registro: excecao " + e.getErrorMessage();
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

    // ---- 1) registro do perfil (onde a firmware 31.33 falhava) ----
    function onProfileRegister(uuid, status) {
        if (status == BluetoothLowEnergy.STATUS_SUCCESS) {
            estado = "registrou; procurando o C3";
            BluetoothLowEnergy.setScanState(BluetoothLowEnergy.SCAN_STATE_SCANNING);
        } else {
            estado = "registro FALHOU: status " + status;
        }
        WatchUi.requestUpdate();
    }

    // ---- 2) procura: o C3 anuncia com o nome da roda (KSN-S16P...) ----
    function onScanResults(resultados) {
        var obj = resultados.next();
        while (obj != null) {
            var r = obj as BluetoothLowEnergy.ScanResult;   // next() devolve Object: converte antes de usar
            obj = resultados.next();
            var nome = r.getDeviceName();
            var serve = false;
            if (nome != null && nome.find("KSN") == 0) {
                serve = true;
            } else {
                var uuids = r.getServiceUuids();
                for (var u = uuids.next(); u != null; u = uuids.next()) {
                    if (u.equals(svc)) {
                        serve = true;
                    }
                }
            }
            if (serve) {
                achado = (nome != null) ? nome : "(sem nome)";
                BluetoothLowEnergy.setScanState(BluetoothLowEnergy.SCAN_STATE_OFF);
                try {
                    dispositivo = BluetoothLowEnergy.pairDevice(r);
                    estado = "conectando em " + achado;
                } catch (e) {
                    estado = "pairDevice: excecao " + e.getErrorMessage();
                }
                WatchUi.requestUpdate();
                return;
            }
        }
    }

    // ---- 3) conectou: assina as notificacoes da FFE1 ----
    function onConnectedStateChanged(device, state) {
        if (state == BluetoothLowEnergy.CONNECTION_STATE_CONNECTED) {
            var s = device.getService(svc);
            if (s == null) {
                estado = "conectou, mas nao achou FFE0";
            } else {
                var c = s.getCharacteristic(chr);
                if (c == null) {
                    estado = "conectou, mas nao achou FFE1";
                } else {
                    var d = c.getDescriptor(BluetoothLowEnergy.cccdUuid());
                    if (d == null) {
                        estado = "FFE1 sem CCCD";
                    } else {
                        try {
                            d.requestWrite([0x01, 0x00]b);
                            estado = "assinando FFE1...";
                        } catch (e) {
                            estado = "assinar: excecao " + e.getErrorMessage();
                        }
                    }
                }
            }
        } else {
            estado = "desconectou (o Garmin reconecta sozinho)";
        }
        WatchUi.requestUpdate();
    }

    function onDescriptorWrite(descriptor, status) {
        estado = (status == BluetoothLowEnergy.STATUS_SUCCESS) ? "RECEBENDO" : ("assinar falhou: " + status);
        WatchUi.requestUpdate();
    }

    // ---- 4) dados: quadros de 20 bytes AA 55 ... [16]=tipo ----
    function onCharacteristicChanged(characteristic, value) {
        quadros += 1;
        var n = value.size();
        if (n >= 17 && value[0] == 0xAA && value[1] == 0x55 && value[16] == 0xA9) {
            a9 += 1;
            tensao = (value[2] | (value[3] << 8)) / 100.0;
            vel = (value[4] | (value[5] << 8)) / 100.0;
        }
        var h = "";
        for (var i = 0; i < n && i < 8; i++) {
            h += value[i].format("%02X") + " ";
        }
        if (n > 16) {
            h += ".. " + value[16].format("%02X");
        }
        ultimo = h;
        WatchUi.requestUpdate();
    }
}
