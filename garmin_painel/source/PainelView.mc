// S16 Companion - painel: a tela e a gravacao no .fit (veja o cabecalho em S16PainelApp.mc)
import Toybox.Activity;
import Toybox.FitContributor;
import Toybox.Graphics;
import Toybox.Lang;
import Toybox.System;
import Toybox.WatchUi;

class PainelView extends WatchUi.DataField {
    // campos proprios no .fit (ids iguais aos de resources/fit/fitcontributions.xml)
    var fVel = null;
    var fPwm = null;
    var fTensao = null;
    var fCorrente = null;
    var fBateria = null;
    var fTempPlaca = null;
    var fTempMotor = null;
    var fPotencia = null;
    var fTempBat = null;
    var fPwmMax = null;
    var fTempMotorMax = null;
    var fVelMax = null;
    var pwmMax = 0;
    var tempMotorMax = 0;
    var velMax = 0.0;

    // ---- menu de toque (comandos para o C3) ----
    var menuAberto = false;
    var menuQuando = 0;                // System.getTimer() do ultimo toque (fecha sozinho em 10 s)
    var botoes = [];                   // [[x, y, w, h, id], ...] do ultimo desenho
    var largura = 0;
    var altura = 0;
    var toqueX = -1;                   // ultimo toque (ponto azul no menu: confere se o toque cai no lugar)
    var toqueY = -1;
    var apertado = -1;                 // botao que acabou de ser tocado (fica azul um instante)
    var apertadoQuando = 0;

    function initialize() {
        DataField.initialize();
        fVel       = createField("roda_vel",       0, FitContributor.DATA_TYPE_FLOAT,  { :mesgType => FitContributor.MESG_TYPE_RECORD, :units => "km/h" });
        fPwm       = createField("roda_pwm",       1, FitContributor.DATA_TYPE_UINT8,  { :mesgType => FitContributor.MESG_TYPE_RECORD, :units => "%" });
        fTensao    = createField("roda_tensao",    2, FitContributor.DATA_TYPE_FLOAT,  { :mesgType => FitContributor.MESG_TYPE_RECORD, :units => "V" });
        fCorrente  = createField("roda_corrente",  3, FitContributor.DATA_TYPE_FLOAT,  { :mesgType => FitContributor.MESG_TYPE_RECORD, :units => "A" });
        fBateria   = createField("roda_bateria",   4, FitContributor.DATA_TYPE_UINT8,  { :mesgType => FitContributor.MESG_TYPE_RECORD, :units => "%" });
        fTempPlaca = createField("roda_temp_placa",5, FitContributor.DATA_TYPE_SINT8,  { :mesgType => FitContributor.MESG_TYPE_RECORD, :units => "C" });
        fTempMotor = createField("roda_temp_motor",6, FitContributor.DATA_TYPE_SINT8,  { :mesgType => FitContributor.MESG_TYPE_RECORD, :units => "C" });
        fPotencia  = createField("roda_potencia",  7, FitContributor.DATA_TYPE_SINT16, { :mesgType => FitContributor.MESG_TYPE_RECORD, :units => "W" });
        fTempBat   = createField("roda_temp_bateria",8, FitContributor.DATA_TYPE_SINT8, { :mesgType => FitContributor.MESG_TYPE_RECORD, :units => "C" });
        fPwmMax       = createField("roda_pwm_max",       10, FitContributor.DATA_TYPE_UINT8, { :mesgType => FitContributor.MESG_TYPE_SESSION, :units => "%" });
        fTempMotorMax = createField("roda_temp_motor_max",11, FitContributor.DATA_TYPE_SINT8, { :mesgType => FitContributor.MESG_TYPE_SESSION, :units => "C" });
        fVelMax       = createField("roda_vel_max",       12, FitContributor.DATA_TYPE_FLOAT, { :mesgType => FitContributor.MESG_TYPE_SESSION, :units => "km/h" });
    }

    // 1x por segundo: cuida da conexao e grava os campos (so contam com a atividade iniciada)
    function compute(info) {
        var b = getApp().ble;
        if (b == null) {
            return null;
        }
        b.tick();
        if (b.temDados()) {
            var p = (b.pwm < 0) ? 0 : b.pwm;
            fVel.setData(b.vel);
            fPwm.setData(p);
            fTensao.setData(b.tensao);
            fCorrente.setData(b.corrente);
            fBateria.setData(b.bateria());
            fTempPlaca.setData(b.tempPlaca.toNumber());
            if (b.tempMotor > -100) {
                fTempMotor.setData(b.tempMotor.toNumber());
                if (b.tempMotor > tempMotorMax) {
                    tempMotorMax = b.tempMotor.toNumber();
                    fTempMotorMax.setData(tempMotorMax);
                }
            }
            fPotencia.setData((b.tensao * b.corrente).toNumber());
            if (b.tempBat > -100) {
                fTempBat.setData(b.tempBat);
            }
            if (p > pwmMax) {
                pwmMax = p;
                fPwmMax.setData(pwmMax);
            }
            if (b.vel > velMax) {
                velMax = b.vel;
                fVelMax.setData(velMax);
            }
        }
        return null;
    }

    // ================= desenho =================
    // cor de um nivel de PWM (0..100)
    function corPwm(p) {
        if (p < 50) { return 0x00C040; }
        if (p < 65) { return 0xC0C000; }
        if (p < 80) { return 0xFF8000; }
        return 0xFF0000;
    }

    function onUpdate(dc) {
        var b = getApp().ble;
        var w = dc.getWidth();
        var h = dc.getHeight();
        dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_BLACK);
        dc.clear();
        if (b == null) {
            return;
        }
        largura = w;
        altura = h;
        if (h < 300) {
            menuAberto = false;
            compacto(dc, b, w, h);
        } else if (menuAberto && System.getTimer() - menuQuando < 10000) {
            menu(dc, b, w, h);
        } else {
            menuAberto = false;
            cheio(dc, b, w, h);
        }
    }

    // ================= toque =================
    // Coordenadas do toque -> do campo. Medido no Explore 2 (21/12): descontando a altura da barra de
    // status inteira, o ponto caia uma barra acima do dedo no topo do campo e certo na base. Por isso o
    // desconto cresce com a altura: 0 no topo, a barra inteira na base (= escala altura / tela).
    function toque(x, y) {
        if (altura < 300) {
            return false;                               // campo pequeno: deixa o toque para o Edge
        }
        var sh = System.getDeviceSettings().screenHeight;
        System.println("toque x=" + x + " y=" + y + " campo=" + largura + "x" + altura + " tela=" + sh);
        if (sh > altura) {
            y = y * altura / sh;
        }
        toqueX = x;
        toqueY = y;
        menuQuando = System.getTimer();
        if (!menuAberto) {
            menuAberto = true;                          // qualquer toque no painel abre o menu
            WatchUi.requestUpdate();
            return true;
        }
        for (var i = 0; i < botoes.size(); i++) {
            var bt = botoes[i];
            if (x >= bt[0] && x < bt[0] + bt[2] && y >= bt[1] && y < bt[1] + bt[3]) {
                apertado = bt[4];
                apertadoQuando = menuQuando;
                acao(bt[4]);
                break;
            }
        }
        WatchUi.requestUpdate();
        return true;
    }

    // comandos do canal (iguais aos do display): 2 pisca, 3 luz base, 6 teste freio, 8 modo fitas,
    // 12 som liga/desliga, 15 buzina (0x80 | n toca, 0 solta)
    function acao(id) {
        var b = getApp().ble;
        if (id == 7) {
            menuAberto = false;
            return;
        }
        if (b == null) {
            return;
        }
        if (id == 0) {
            var n = (b.luzBase < 0) ? 0 : (b.luzBase + 1) % 4;
            if (b.comando(3, n)) { b.luzBase = n; }
        } else if (id == 1) {
            var m = (b.ledModo < 0) ? 0 : (b.ledModo + 1) % 6;
            if (b.comando(8, m)) { b.ledModo = m; }
        } else if (id == 2) {
            b.comando(2, 1);
        } else if (id == 3) {
            b.comando(2, 2);
        } else if (id == 4) {
            b.comando(15, 0x85);                        // buzina 5 do C3 = Fon-fon (a 8 e o cachorro)
            b.comando(15, 0);                           // solta logo depois
        } else if (id == 5) {
            var v = (b.somLigado == 1) ? 0 : 1;
            if (b.comando(12, v)) { b.somLigado = v; }
        } else if (id == 6) {
            b.comando(6, 0);
        }
    }

    // menu: 2 colunas x 4 linhas de botoes grandes
    function menu(dc, b, w, h) {
        var c3 = b.temCanal();
        dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
        dc.drawText(w / 2, 4, Graphics.FONT_XTINY, c3 ? "MENU S16  (fecha sozinho em 10 s)" : "MENU S16  - sem C3, comandos parados",
            Graphics.TEXT_JUSTIFY_CENTER);
        var luzes = ["apagado", "laranja", "vermelho", "piscando"];
        var fitas = ["apagado", "cor fixa", "respirando", "arco-iris", "auto", "tracejado"];
        var luz = (b.luzBase >= 0 && b.luzBase < 4) ? luzes[b.luzBase] : "?";
        var fita = (b.ledModo >= 0 && b.ledModo < 6) ? fitas[b.ledModo] : "?";
        var som = (b.somLigado == 1) ? "ligado" : ((b.somLigado == 0) ? "desligado" : "?");
        var itens = [
            ["LUZ BASE", luz], ["FITAS", fita],
            ["PISCA", "< esquerda"], ["PISCA", "direita >"],
            ["BUZINA", "fon-fon"], ["SOM", som],
            ["FREIO", "testar"], ["", "FECHAR"]
        ];
        var y0 = 26;
        var bw = w / 2;
        var bh = (h - y0) / 4;
        var piscaFase = (System.getTimer() / 500) % 2 == 0;
        var azul = apertado >= 0 && System.getTimer() - apertadoQuando < 1200;
        botoes = [];
        for (var i = 0; i < 8; i++) {
            var x = (i % 2) * bw;
            var y = y0 + (i / 2) * bh;
            botoes.add([x, y, bw, bh, i]);
            var fundo = 0x202020;
            if (azul && apertado == i) {
                fundo = 0x0050C0;
            } else if ((i == 2 && b.pisca == 1) || (i == 3 && b.pisca == 2)) {
                fundo = piscaFase ? 0x008030 : 0x204020;
            } else if (i == 7) {
                fundo = 0x401010;
            }
            dc.setColor(fundo, Graphics.COLOR_TRANSPARENT);
            dc.fillRoundedRectangle(x + 3, y + 3, bw - 6, bh - 6, 8);
            dc.setColor(0x505050, Graphics.COLOR_TRANSPARENT);
            dc.drawRoundedRectangle(x + 3, y + 3, bw - 6, bh - 6, 8);
            var it = itens[i];
            dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
            if (!(it[0] as String).equals("")) {
                dc.drawText(x + 10, y + 6, Graphics.FONT_XTINY, it[0], Graphics.TEXT_JUSTIFY_LEFT);
            }
            dc.setColor((c3 || i == 7) ? Graphics.COLOR_WHITE : 0x606060, Graphics.COLOR_TRANSPARENT);
            dc.drawText(x + bw / 2, y + bh / 2 + 6, Graphics.FONT_SMALL, it[1],
                Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
        }
        if (toqueX >= 0) {                              // onde o ultimo toque caiu (para conferir o alinhamento)
            dc.setColor(0x00A0FF, Graphics.COLOR_TRANSPARENT);
            dc.fillCircle(toqueX, toqueY, 4);
        }
    }

    // campo pequeno: velocidade + PWM + bateria
    function compacto(dc, b, w, h) {
        var ok = b.temDados();
        dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
        dc.drawText(w / 2, h / 2, Graphics.FONT_NUMBER_MEDIUM, ok ? b.vel.format("%.0f") : "--",
            Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
        var p = (ok && b.pwm >= 0) ? b.pwm : 0;
        dc.setColor(corPwm(p), Graphics.COLOR_TRANSPARENT);
        dc.drawText(4, 2, Graphics.FONT_XTINY, ok ? ("PWM " + p + "%") : b.estado, Graphics.TEXT_JUSTIFY_LEFT);
        dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
        if (ok) {
            dc.drawText(w - 4, 2, Graphics.FONT_XTINY, b.bateria() + "%", Graphics.TEXT_JUSTIFY_RIGHT);
        }
    }

    // tela cheia
    function cheio(dc, b, w, h) {
        var ok = b.temDados();
        var p = (ok && b.pwm >= 0) ? b.pwm : 0;
        var piscaFase = (System.getTimer() / 1000) % 2 == 0;

        // ---- faixa de cima: situacao + bateria ----
        var cor = ok ? 0x00C040 : (b.conectado ? 0xFF8000 : 0xFF0000);
        dc.setColor(cor, Graphics.COLOR_TRANSPARENT);
        dc.fillCircle(10, 12, 5);
        dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
        var txt = ok ? (b.temCanal() ? "S16 + C3" : "S16 (sem canal)") : b.estado;
        dc.drawText(20, 2, Graphics.FONT_XTINY, txt, Graphics.TEXT_JUSTIFY_LEFT);
        if (ok) {
            var bat = b.bateria();
            dc.setColor(bat > 30 ? 0x00C040 : (bat > 15 ? 0xFF8000 : 0xFF0000), Graphics.COLOR_TRANSPARENT);
            dc.drawText(w - 4, 2, Graphics.FONT_XTINY, bat + (b.bateriaBms() ? "%  " : "%~ ") + b.tensao.format("%.1f") + "V", Graphics.TEXT_JUSTIFY_RIGHT);
        }

        // ---- arco do PWM: 20 blocos do verde ao vermelho ----
        var r = w / 2 - 14;
        var cx = w / 2;
        var cy = 28 + r;
        dc.setPenWidth(16);
        for (var i = 0; i < 20; i++) {
            var nivel = (i + 1) * 5;
            var a0 = 180 - i * 9;
            dc.setColor((ok && p >= nivel - 2) ? corPwm(nivel - 5) : 0x282828, Graphics.COLOR_TRANSPARENT);
            dc.drawArc(cx, cy, r, Graphics.ARC_CLOCKWISE, a0, a0 - 7);
        }
        dc.setPenWidth(1);

        // velocidade no meio do arco
        dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
        dc.drawText(cx, cy - r / 2 - 8, Graphics.FONT_NUMBER_THAI_HOT, ok ? b.vel.format("%.0f") : "--",
            Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
        dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
        var lim = (b.limite > 0) ? ("  lim " + b.limite.format("%.0f")) : "";
        dc.drawText(cx, cy - 22, Graphics.FONT_XTINY, "km/h" + lim, Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
        // PWM em texto, na base do arco
        dc.setColor(corPwm(p), Graphics.COLOR_TRANSPARENT);
        dc.drawText(cx, cy + 2, Graphics.FONT_MEDIUM, ok ? ("PWM " + p + "%") : "PWM --",
            Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);

        // piscas (setas piscando) e freio (barra vermelha)
        if (b.pisca == 1 && piscaFase) {
            dc.setColor(0x00E040, Graphics.COLOR_TRANSPARENT);
            dc.fillPolygon([[28, cy - 12], [50, cy - 26], [50, cy + 2]]);
        }
        if (b.pisca == 2 && piscaFase) {
            dc.setColor(0x00E040, Graphics.COLOR_TRANSPARENT);
            dc.fillPolygon([[w - 28, cy - 12], [w - 50, cy - 26], [w - 50, cy + 2]]);
        }
        if (b.freio) {
            dc.setColor(0xFF0000, Graphics.COLOR_TRANSPARENT);
            dc.fillRectangle(30, cy + 18, w - 60, 5);
        }

        // ---- grade: 3 linhas x 2 colunas ----
        var y0 = cy + 28;
        var lh = (h - y0 - 2) / 3;
        var cw = w / 2;
        var tm = (b.tempMotor > -100) ? (b.tempMotor.format("%.0f") + "°") : "--";
        caixa(dc, 0,  y0,          cw, lh, "BATERIA",  ok ? (b.bateria() + "%") : "--",
            ok ? ((b.bateriaBms() ? "" : "~ ") + b.tensao.format("%.1f") + " V") : "");
        caixa(dc, cw, y0,          cw, lh, "CORRENTE", ok ? (b.corrente.format("%.1f") + " A") : "--",
            ok ? ((b.tensao * b.corrente).format("%.0f") + " W") : "");
        caixa(dc, 0,  y0 + lh,     cw, lh, "PLACA",    ok ? (b.tempPlaca.format("%.0f") + "°") : "--",
            (b.tempBat > -100) ? ("bat " + b.tempBat + "°") : "");
        caixa(dc, cw, y0 + lh,     cw, lh, "MOTOR",    tm, "");
        caixa(dc, 0,  y0 + 2 * lh, cw, lh, "TRIP",     b.tripKm.format("%.2f"), "km");
        caixa(dc, cw, y0 + 2 * lh, cw, lh, "MAX",      b.maxRoda.format("%.1f"), "km/h");
    }

    function caixa(dc, x, y, cw, ch, rotulo, valor, extra) {
        dc.setColor(0x404040, Graphics.COLOR_TRANSPARENT);
        dc.drawRoundedRectangle(x + 2, y + 2, cw - 4, ch - 4, 6);
        dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
        dc.drawText(x + 8, y + 4, Graphics.FONT_XTINY, rotulo, Graphics.TEXT_JUSTIFY_LEFT);
        if (!extra.equals("")) {
            dc.drawText(x + cw - 8, y + 4, Graphics.FONT_XTINY, extra, Graphics.TEXT_JUSTIFY_RIGHT);
        }
        dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
        dc.drawText(x + cw / 2, y + ch / 2 + 8, Graphics.FONT_LARGE, valor,
            Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
    }
}

// Recebe os toques na tela (o Edge manda para o data field que esta na tela)
class PainelToque extends WatchUi.InputDelegate {
    var view;

    function initialize(v) {
        InputDelegate.initialize();
        view = v;
    }

    function onTap(evt) {
        var c = evt.getCoordinates();
        return view.toque(c[0], c[1]);
    }
}
