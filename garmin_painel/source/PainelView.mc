// S16 Companion - painel: a tela e a gravacao no .fit (veja o cabecalho em S16PainelApp.mc)
import Toybox.Activity;
import Toybox.Application;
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
    var pagina = 0;                    // 0 = painel, 1 a 4 = paginas do menu, 9 = calibrar o toque
    var gravando = 0;                  // estado do cronometro da atividade (Activity.TIMER_STATE_*)
    var menuQuando = 0;                // System.getTimer() do ultimo toque (o menu fecha sozinho em 10 s)
    var botoes = [];                   // [[x, y, w, h, id], ...] do ultimo desenho do menu
    var largura = 0;
    var altura = 0;
    var apertado = -1;                 // botao que acabou de ser tocado (fica azul um instante)
    var apertadoQuando = 0;
    var buzina = 5;                    // indice em BUZ_NOME (a que o botao BUZINA toca)
    // calibracao do toque: ponto na tela = a * cru + b, medida com 2 alvos
    var cal = [1.0, 0.0, 1.0, 0.0];    // [ax, bx, ay, by]
    var calPasso = 0;                  // 0 = primeiro alvo, 1 = segundo
    var calX = 0;
    var calY = 0;
    var calMsg = "";
    var fonteVel = null;

    const BUZ_NOME = ["Ahooga", "Latido", "Mustang", "Mega", "Trem", "Fon-fon", "Bici", "Fon 2 tons"];
    const BUZ_C3 = [0, 8, 2, 3, 4, 5, 6, 7];            // botao -> buzina do C3 (igual ao display)
    const MOTOR_NOME = ["VESS", "Harley", "Maquina", "V8"];
    const LUZ_NOME = ["apagado", "laranja", "vermelho", "piscando"];
    const FAROL_NOME = ["ligado", "desligado", "auto"];
    const FAROL_CMD = [0x12, 0x13, 0x14];
    const FITA_NOME = ["Apagado", "Fixa", "Respira", "Arco-iris", "Auto", "Tracejado"];
    const FITA_ORDEM = [0, 1, 2, 3, 5, 4];              // botao -> modo (igual ao display)
    const COR_RGB = [0xFF0000, 0xFF8000, 0xFFD000, 0x00FF00, 0x00FFC8, 0x3060FF, 0x9030FF, 0xFFFFFF];

    // ids dos botoes
    enum {
        B_LUZ, B_FITAS, B_BUZINA, B_SOM, B_FECHAR, B_ANTES, B_DEPOIS,
        B_MOTOR, B_PNEU, B_QUAL_BUZ, B_FREIO, B_CALIBRAR,
        B_VOL_MENOS, B_VOL_MAIS, B_VOL_BARRA,
        B_RODA_MENOS, B_RODA_MAIS,
        B_BRI_MENOS, B_BRI_MAIS, B_BRI_BARRA,
        B_MO_CON, B_MO_LIGA, B_MO_DESLIGA, B_MO_EF_MENOS, B_MO_EF_MAIS, B_MO_DEMO,
        B_MO_BRI_MENOS, B_MO_BRI_MAIS, B_MO_BRI_BARRA, B_MO_VEL_MENOS, B_MO_VEL_MAIS, B_MO_VEL_BARRA
    }
    const B_FAROL = 36;                                 // + 0..2
    const B_MODO = 40;                                  // + modo das fitas
    const B_COR = 50;                                   // + cor
    const B_OPCAO = 60;                                 // + bit das opcoes das fitas
    const B_MO_COR = 70;                                // + cor da mochila (0..5)
    const MO_COR_RGB = [0xFF0000, 0x00FF00, 0x0000FF, 0xFFB400, 0x00FFFF, 0xFFFFFF];

    function initialize() {
        DataField.initialize();
        fonteVel = WatchUi.loadResource(Rez.Fonts.Velocidade);
        var g = Application.Storage.getValue("cal");
        if (g instanceof Array && g.size() == 4) {
            cal = g;
        }
        g = Application.Storage.getValue("buzina");
        if (g instanceof Number && g >= 0 && g < 8) {
            buzina = g;
        }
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
        var bpm = (info != null) ? info.currentHeartRate : null;
        b.hr = (bpm != null && bpm > 0 && bpm < 255) ? bpm : 0;
        bpm = (info != null) ? info.maxHeartRate : null;
        b.hrMax = (bpm != null && bpm > 0 && bpm < 255) ? bpm : 0;
        b.tick();
        if (info != null && info.timerState != null) {
            gravando = info.timerState;
        }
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
    // cor de um nivel de PWM (0..100), igual ao display
    function corPwm(p) {
        if (p < 70) { return 0x00C040; }
        if (p < 85) { return 0xFFD000; }
        return 0xFF0000;
    }

    // cor de uma temperatura: branca, amarela a partir de "amarelo", vermelha a partir de "vermelho"
    function corTemp(t, amarelo, vermelho) {
        return (t >= vermelho) ? 0xFF0000 : ((t >= amarelo) ? 0xFFD000 : 0xFFFFFF);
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
            pagina = 0;
            compacto(dc, b, w, h);
            return;
        }
        if (pagina != 0 && System.getTimer() - menuQuando > (pagina == 9 ? 20000 : 10000)) {
            pagina = 0;
        }
        if (pagina == 9) {
            calibrar(dc, w, h);
        } else if (pagina != 0) {
            menu(dc, b, w, h);
        } else {
            cheio(dc, b, w, h);
        }
    }

    // ================= toque =================
    function toque(cx, cy) {
        if (altura < 300) {
            return false;                               // campo pequeno: deixa o toque para o Edge
        }
        var b = getApp().ble;
        menuQuando = System.getTimer();
        if (pagina == 9) {
            calibrarToque(cx, cy);
            WatchUi.requestUpdate();
            return true;
        }
        var x = (cal[0] * cx + cal[1]).toNumber();
        var y = (cal[2] * cy + cal[3]).toNumber();
        if (pagina == 0) {
            // cantos de cima = piscas; o resto da tela abre o menu
            var lado = (y < 140) ? ((x < 62) ? 1 : ((x >= largura - 62) ? 2 : 0)) : 0;
            if (lado != 0 && b != null && b.comando(2, lado)) {
                b.pisca = (b.pisca == lado) ? 0 : lado;
            } else {
                pagina = 1;                             // (sem C3, o pisca tambem abre o menu, que avisa)
            }
            WatchUi.requestUpdate();
            return true;
        }
        for (var i = 0; i < botoes.size(); i++) {
            var bt = botoes[i] as Array<Number>;
            if (x >= bt[0] && x < bt[0] + bt[2] && y >= bt[1] && y < bt[1] + bt[3]) {
                apertado = bt[4];
                apertadoQuando = menuQuando;
                acao(b, bt[4], x);
                break;
            }
        }
        WatchUi.requestUpdate();
        return true;
    }

    // comandos do canal (iguais aos do display): 2 pisca, 3 luz base, 6 teste freio, fitas: 8 modo 9 brilho
    // 10 cor 11 opcoes, 12 som, 13 motor, 14 volume, 15 buzina (0x80 | n toca, 0 solta), 16 pneu.
    // direto para a roda: 0x73 farol, 0x95 volume
    function acao(b, id, x) {
        if (id == B_FECHAR) {
            pagina = 0;
            return;
        }
        if (id == B_ANTES || id == B_DEPOIS) {
            pagina = (id == B_DEPOIS) ? (pagina % 4 + 1) : ((pagina == 1) ? 4 : pagina - 1);
            return;
        }
        if (id == B_CALIBRAR) {
            pagina = 9;
            calPasso = 0;
            calMsg = "";
            return;
        }
        if (id == B_QUAL_BUZ) {
            buzina = (buzina + 1) % 8;
            Application.Storage.setValue("buzina", buzina);
            return;
        }
        if (b == null) {
            return;
        }
        var n;
        if (id >= B_MO_COR || (id >= B_MO_CON && id <= B_MO_VEL_BARRA)) {
            acaoMochila(b, id, x);
        } else if (id >= B_OPCAO) {
            if (b.ledFlags >= 0) {
                n = b.ledFlags ^ (1 << (id - B_OPCAO));
                if (b.comando(11, n)) { b.ledFlags = n; b.ledMexido = menuQuando; }
            }
        } else if (id >= B_COR) {
            n = id - B_COR;
            if (b.comando(10, n)) {
                b.ledCor = n;
                if (b.ledModo == 0) { b.ledModo = 1; }  // o C3 acende na cor fixa
                b.ledMexido = menuQuando;
            }
        } else if (id >= B_MODO) {
            modoFitas(b, id - B_MODO);
        } else if (id >= B_FAROL) {
            n = id - B_FAROL;
            if (b.comandoRoda(0x73, FAROL_CMD[n], 0)) { b.farol = n; }
        } else if (id == B_FITAS) {
            modoFitas(b, (b.ledModo > 0) ? 0 : b.ledAntes);
        } else if (id == B_LUZ) {
            n = (b.luzBase + 1) % 4;
            if (b.comando(3, n)) { b.luzBase = n; }
        } else if (id == B_BUZINA) {
            b.comando(15, 0x80 | BUZ_C3[buzina]);
            b.comando(15, 0);                           // solta logo depois (o C3 toca o som inteiro)
        } else if (id == B_FREIO) {
            b.comando(6, 0);
        } else if (id == B_RODA_MAIS) {
            b.comandoRoda(0x95, 0xFF, 0);
        } else if (id == B_RODA_MENOS) {
            b.comandoRoda(0x95, 0, 0xFF);
        } else if (id == B_SOM) {
            n = (b.somLigado == 1) ? 0 : 1;
            if (b.comando(12, n)) { b.somLigado = n; b.somMexido = menuQuando; }
        } else if (id == B_MOTOR) {
            n = (b.somMotor + 1) % 4;
            if (b.comando(13, n)) { b.somMotor = n; b.somMexido = menuQuando; }
        } else if (id == B_PNEU) {
            n = (b.somPneu == 1) ? 0 : 1;
            if (b.comando(16, n)) { b.somPneu = n; b.somMexido = menuQuando; }
        } else if (id == B_BRI_MENOS || id == B_BRI_MAIS || id == B_BRI_BARRA) {
            if (b.ledBrilho >= 0) {                     // brilho: 0 a 80 %, de 5 em 5 (como no display)
                n = b.ledBrilho;
                n = (id == B_BRI_MENOS) ? n - 5 : ((id == B_BRI_MAIS) ? n + 5 : noTrilho(x, 80));
                n = (n < 0) ? 0 : ((n > 80) ? 80 : n);
                if (b.comando(9, n)) { b.ledBrilho = n; b.ledMexido = menuQuando; }
            }
        } else if (b.somVol >= 0) {                     // volume (so depois que o C3 disse quanto e)
            var v = b.somVol;
            if (id == B_VOL_MENOS) {                    // passos finos embaixo, como no display
                v -= (v <= 10) ? 1 : ((v <= 30) ? 2 : 5);
            } else if (id == B_VOL_MAIS) {
                v += (v < 10) ? 1 : ((v < 30) ? 2 : 5);
            } else {
                v = noTrilho(x, 100);
            }
            v = (v < 0) ? 0 : ((v > 100) ? 100 : v);
            if (b.comando(14, v)) { b.somVol = v; b.somMexido = menuQuando; }
        }
    }

    // mochila (so o C3 conecta nela): 20 conecta/solta, 21 liga, 22 cor, 23 brilho, 24 efeito, 25 veloc, 26 demo
    function acaoMochila(b, id, x) {
        var n;
        var ok = false;
        if (b.moEstado < 0) {
            return;                                     // C3 antigo, sem a mochila
        }
        if (id >= B_MO_COR) {
            n = id - B_MO_COR;
            ok = b.comando(22, n);
            if (ok) { b.moCor = n; b.moModo = 0; b.moLigada = true; b.moDemo = false; }
        } else if (id == B_MO_CON) {
            n = (b.moEstado == 0) ? 1 : 0;
            ok = b.comando(20, n);
            if (ok) { b.moEstado = n; }
        } else if (id == B_MO_LIGA || id == B_MO_DESLIGA) {
            n = (id == B_MO_LIGA) ? 1 : 0;
            ok = b.comando(21, n);
            if (ok) { b.moLigada = n == 1; if (n == 0) { b.moDemo = false; } }
        } else if (id == B_MO_EF_MENOS || id == B_MO_EF_MAIS) {
            n = b.moEfeito;
            if (b.moModo == 1) { n += (id == B_MO_EF_MAIS) ? 1 : -1; }   // vindo da cor fixa: volta no mesmo efeito
            n = (n < 0) ? 0 : ((n > 255) ? 255 : n);
            ok = b.comando(24, n);
            if (ok) { b.moEfeito = n; b.moModo = 1; b.moLigada = true; b.moDemo = false; }
        } else if (id == B_MO_DEMO) {
            ok = b.comando(26, b.moDemo ? 0 : 1);
            if (ok) { b.moDemo = !b.moDemo; if (b.moDemo) { b.moModo = 1; b.moLigada = true; } }
        } else if (id >= B_MO_VEL_MENOS) {
            n = b.moVel;
            n = (id == B_MO_VEL_MENOS) ? n - 5 : ((id == B_MO_VEL_MAIS) ? n + 5 : noTrilho(x, 100));
            n = (n < 1) ? 1 : ((n > 100) ? 100 : n);
            ok = b.comando(25, n * 255 / 100);
            if (ok) { b.moVel = n; }
        } else {
            n = b.moBrilho;
            n = (id == B_MO_BRI_MENOS) ? n - 5 : ((id == B_MO_BRI_MAIS) ? n + 5 : noTrilho(x, 100));
            n = (n < 0) ? 0 : ((n > 100) ? 100 : n);
            ok = b.comando(23, n * 255 / 100);
            if (ok) { b.moBrilho = n; }
        }
        if (ok) { b.moMexido = menuQuando; }
    }

    function modoFitas(b, m) {
        if (b.comando(8, m)) {
            b.ledModo = m;
            if (m > 0) { b.ledAntes = m; }
            b.ledMexido = menuQuando;
        }
    }

    // toque na barra: valor do ponto tocado, de 5 em 5
    function noTrilho(x, max) {
        return ((x - volX0()) * max / (volX1() - volX0()) + 2) / 5 * 5;
    }

    // comeco e fim do trilho do volume
    function volX0() { return 60; }
    function volX1() { return largura - 60; }

    // ================= calibracao do toque: 2 alvos =================
    function alvoX(i) { return (i == 0) ? 40 : largura - 40; }
    function alvoY(i) { return (i == 0) ? 50 : altura - 50; }

    function calibrar(dc, w, h) {
        dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
        dc.drawText(w / 2, h / 2 - 40, Graphics.FONT_SMALL, "Toque no centro", Graphics.TEXT_JUSTIFY_CENTER);
        dc.drawText(w / 2, h / 2 - 16, Graphics.FONT_SMALL, "do alvo (" + (calPasso + 1) + " de 2)", Graphics.TEXT_JUSTIFY_CENTER);
        dc.setColor(0xFF8000, Graphics.COLOR_TRANSPARENT);
        dc.drawText(w / 2, h / 2 + 16, Graphics.FONT_XTINY, calMsg, Graphics.TEXT_JUSTIFY_CENTER);
        var x = alvoX(calPasso);
        var y = alvoY(calPasso);
        dc.setColor(0x00A0FF, Graphics.COLOR_TRANSPARENT);
        dc.setPenWidth(2);
        dc.drawCircle(x, y, 18);
        dc.drawLine(x - 26, y, x + 27, y);
        dc.drawLine(x, y - 26, x, y + 27);
        dc.setPenWidth(1);
    }

    function calibrarToque(cx, cy) {
        if (calPasso == 0) {
            calX = cx;
            calY = cy;
            calPasso = 1;
            calMsg = "";
            return;
        }
        calPasso = 0;
        var dx = cx - calX;
        var dy = cy - calY;
        if (dx > 0 && dy > 0) {
            var ax = (alvoX(1) - alvoX(0)).toFloat() / dx;
            var ay = (alvoY(1) - alvoY(0)).toFloat() / dy;
            var bx = alvoX(0) - ax * calX;
            var by = alvoY(0) - ay * calY;
            if (ax > 0.75 && ax < 1.3 && ay > 0.75 && ay < 1.3 && bx.abs() < 60 && by.abs() < 60) {
                cal = [ax, bx, ay, by];
                Application.Storage.setValue("cal", cal);
                pagina = 2;
                return;
            }
        }
        calMsg = "nao bateu, tente de novo";       // toque longe do alvo: nao guarda
    }

    // ================= menu =================
    function menu(dc, b, w, h) {
        var c3 = b.temCanal();
        var titulo = (pagina == 1) ? "MENU S16   1/4" : ((pagina == 2) ? "SOM E AJUSTES   2/4"
            : ((pagina == 3) ? "MOCHILA   3/4" : "FITAS DA RODA   4/4"));
        dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
        dc.drawText(w / 2, 3, Graphics.FONT_XTINY, c3 ? titulo : "sem C3: comandos parados", Graphics.TEXT_JUSTIFY_CENTER);
        botoes = [];
        var y = 20;
        var m = w / 2;
        var t = w / 3;
        var cinza = 0x202020;
        var verde = 0x104020;
        var i;
        if (pagina == 1) {
            deslizante(dc, c3, y, 85, "VOLUME", b.somVol, 100, B_VOL_MENOS, B_VOL_MAIS, B_VOL_BARRA);
            y += 85;
            var bh = (h - y) / 4;
            for (i = 0; i < 3; i++) {
                botao(dc, i * t, y, t, bh, B_FAROL + i, "FAROL", FAROL_NOME[i], c3, b.farol == i ? 0x705000 : cinza);
            }
            y += bh;
            botao(dc, 0, y, m, bh, B_LUZ, "LUZ BASE", nomeDe(LUZ_NOME, b.luzBase), c3, cinza);
            botao(dc, m, y, m, bh, B_FITAS, "FITAS", b.ledModo > 0 ? "ligadas" : (b.ledModo == 0 ? "desligadas" : "?"),
                c3, b.ledModo > 0 ? verde : cinza);
            y += bh;
            botao(dc, 0, y, m, bh, B_BUZINA, "BUZINA", BUZ_NOME[buzina], c3, cinza);
            botao(dc, m, y, m, bh, B_SOM, "SOM", b.somLigado == 1 ? "ligado" : (b.somLigado == 0 ? "desligado" : "?"),
                c3, b.somLigado == 1 ? verde : cinza);
            y += bh;
        } else if (pagina == 2) {
            var bh2 = (h - y) / 5;
            // volume da propria roda: so + e - (ela nao informa em quanto esta)
            dc.setColor(0x505050, Graphics.COLOR_TRANSPARENT);
            dc.drawRoundedRectangle(3, y + 3, w - 6, bh2 - 6, 8);
            dc.setColor(c3 ? Graphics.COLOR_WHITE : 0x606060, Graphics.COLOR_TRANSPARENT);
            dc.drawText(m, y + bh2 / 2 - 9, Graphics.FONT_SMALL, "VOLUME", Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
            dc.drawText(m, y + bh2 / 2 + 10, Graphics.FONT_SMALL, "DA RODA", Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
            maisMenos(dc, c3, 8, y + bh2 / 2 - 26, 60, 52, B_RODA_MENOS, false);
            maisMenos(dc, c3, w - 68, y + bh2 / 2 - 26, 60, 52, B_RODA_MAIS, true);
            botoes.add([0, y, 80, bh2, B_RODA_MENOS]);
            botoes.add([w - 80, y, 80, bh2, B_RODA_MAIS]);
            y += bh2;
            botao(dc, 0, y, m, bh2, B_MOTOR, "SOM MOTOR", nomeDe(MOTOR_NOME, b.somMotor), c3, cinza);
            botao(dc, m, y, m, bh2, B_PNEU, "PNEU CANTA", b.somPneu == 1 ? "sim" : (b.somPneu == 0 ? "nao" : "?"),
                c3, b.somPneu == 1 ? verde : cinza);
            y += bh2;
            botao(dc, 0, y, m, bh2, B_QUAL_BUZ, "QUAL BUZINA", BUZ_NOME[buzina], true, cinza);
            botao(dc, m, y, m, bh2, B_FREIO, "FREIO", "testar", c3, b.freio ? 0x801010 : cinza);
            y += bh2;
            botao(dc, 0, y, w, bh2, B_CALIBRAR, "TOQUE", "calibrar", true, cinza);
            y += bh2;
        } else if (pagina == 3) {
            var e = b.moEstado;
            var tem4 = c3 && e >= 0;
            botao(dc, 0, y, w, 48, B_MO_CON, e == 3 ? "conectada" : (e == 2 ? "conectando" : (e == 1 ? "procurando" : (e == 0 ? "solta" : "precisa do C3 novo"))),
                e == 0 || e < 0 ? "CONECTAR" : (e == 3 ? "DESCONECTAR" : "CANCELAR"), tem4, e == 3 ? verde : (e > 0 ? 0x505000 : cinza));
            y += 48;
            botao(dc, 0, y, m, 42, B_MO_LIGA, "", "LIGA", tem4, b.moLigada ? verde : cinza);
            botao(dc, m, y, m, 42, B_MO_DESLIGA, "", "DESLIGA", tem4, b.moLigada ? cinza : 0x501010);
            y += 42;
            for (i = 0; i < 6; i++) {
                corBotao(dc, (i % 3) * t, y + (i / 3) * 38, t, 38, B_MO_COR + i, MO_COR_RGB[i], tem4,
                    b.moLigada && b.moModo == 0 && b.moCor == i);
            }
            y += 76;
            deslizante(dc, tem4, y, 56, "BRILHO", b.moBrilho, 100, B_MO_BRI_MENOS, B_MO_BRI_MAIS, B_MO_BRI_BARRA);
            y += 56;
            maisMenos(dc, tem4, 4, y + 3, 50, 42, B_MO_EF_MENOS, false);
            maisMenos(dc, tem4, 58, y + 3, 50, 42, B_MO_EF_MAIS, true);
            botoes.add([0, y, 56, 48, B_MO_EF_MENOS]);
            botoes.add([56, y, 54, 48, B_MO_EF_MAIS]);
            dc.setColor(b.moLigada && b.moModo == 1 ? 0xFFD000 : 0x909090, Graphics.COLOR_TRANSPARENT);
            dc.drawText(139, y + 15, Graphics.FONT_TINY, "efeito", Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
            dc.drawText(139, y + 33, Graphics.FONT_MEDIUM, b.moEfeito.toString(), Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
            botao(dc, 170, y, w - 170, 48, B_MO_DEMO, "", b.moDemo ? "PARAR" : "DEMO", tem4, b.moDemo ? 0x801010 : 0x502060);
            y += 48;
            deslizante(dc, tem4, y, 56, "VELOC", b.moVel, 100, B_MO_VEL_MENOS, B_MO_VEL_MAIS, B_MO_VEL_BARRA);
            y += 56;
        } else {
            for (i = 0; i < 6; i++) {                   // modos
                var md = FITA_ORDEM[i];
                botao(dc, (i % 3) * t, y + (i / 3) * 48, t, 48, B_MODO + md, "", FITA_NOME[md], c3,
                    b.ledModo == md ? 0x902090 : cinza);
            }
            y += 96;
            for (i = 0; i < 8; i++) {                   // cores
                corBotao(dc, (i % 4) * 60, y + (i / 4) * 38, 60, 38, B_COR + i, COR_RGB[i], c3, b.ledCor == i);
            }
            y += 76;
            deslizante(dc, c3, y, 58, "BRILHO", b.ledBrilho, 80, B_BRI_MENOS, B_BRI_MAIS, B_BRI_BARRA);
            y += 58;
            var f = b.ledFlags;
            var tem = f >= 0;
            botao(dc, 0, y, m, 48, B_OPCAO, "PISCAS", !tem ? "?" : ((f & 1) != 0 ? "sim" : "nao"), c3, tem && (f & 1) != 0 ? verde : cinza);
            botao(dc, m, y, m, 48, B_OPCAO + 1, "FREIO", !tem ? "?" : ((f & 2) != 0 ? "sim" : "nao"), c3, tem && (f & 2) != 0 ? verde : cinza);
            y += 48;
            botao(dc, 0, y, m, 48, B_OPCAO + 2, "BLOCOS", !tem ? "?" : ((f & 4) != 0 ? "arco-iris" : "cor"), c3, cinza);
            botao(dc, m, y, m, 48, B_OPCAO + 3, "ANDANDO", !tem ? "?" : ((f & 8) != 0 ? "tracejado" : "arco-iris"), c3, cinza);
            y += 48;
        }
        // rodape: pagina anterior | fechar | proxima
        botao(dc, 0, y, 64, h - y, B_ANTES, "", "<", true, 0x102848);
        botao(dc, 64, y, w - 128, h - y, B_FECHAR, "", "FECHAR", true, 0x401010);
        botao(dc, w - 64, y, 64, h - y, B_DEPOIS, "", ">", true, 0x102848);
    }

    function nomeDe(lista, i) {
        return (i >= 0 && i < lista.size()) ? lista[i] : "?";
    }

    function tocado(id) {
        return apertado == id && System.getTimer() - apertadoQuando < 1200;
    }

    function botao(dc, x, y, bw, bh, id, rotulo, valor, ativo, fundo) {
        botoes.add([x, y, bw, bh, id]);
        dc.setColor(tocado(id) ? 0x0050C0 : fundo, Graphics.COLOR_TRANSPARENT);
        dc.fillRoundedRectangle(x + 2, y + 2, bw - 4, bh - 4, 7);
        dc.setColor(0x505050, Graphics.COLOR_TRANSPARENT);
        dc.drawRoundedRectangle(x + 2, y + 2, bw - 4, bh - 4, 7);
        var sem = rotulo.equals("");
        var baixo = bh < 56;                            // botao baixinho: rotulo e valor mais juntos
        dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
        if (!sem) {
            dc.drawText(x + bw / 2, y + (baixo ? 5 : 8), baixo ? Graphics.FONT_XTINY : Graphics.FONT_TINY, rotulo, Graphics.TEXT_JUSTIFY_CENTER);
        }
        dc.setColor(ativo ? Graphics.COLOR_WHITE : 0x606060, Graphics.COLOR_TRANSPARENT);
        var f = Graphics.FONT_MEDIUM;
        if (dc.getTextWidthInPixels(valor, f) > bw - 10) {
            f = Graphics.FONT_SMALL;
            if (dc.getTextWidthInPixels(valor, f) > bw - 8) {
                f = Graphics.FONT_TINY;
            }
        }
        dc.drawText(x + bw / 2, y + bh / 2 + (sem ? 0 : (baixo ? 7 : 9)), f, valor,
            Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
    }

    // botao de cor; a escolhida ganha moldura branca
    function corBotao(dc, x, y, bw, bh, id, rgb, ativo, escolhida) {
        botoes.add([x, y, bw, bh, id]);
        if (escolhida) {
            dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
            dc.fillRoundedRectangle(x + 1, y + 1, bw - 2, bh - 2, 8);
            dc.setColor(Graphics.COLOR_BLACK, Graphics.COLOR_TRANSPARENT);
            dc.fillRoundedRectangle(x + 4, y + 4, bw - 8, bh - 8, 6);
        }
        dc.setColor(ativo ? rgb : 0x404040, Graphics.COLOR_TRANSPARENT);
        dc.fillRoundedRectangle(x + 6, y + 6, bw - 12, bh - 12, 5);
    }

    // [-] ou [+] desenhado (fica igual em qualquer fonte)
    function maisMenos(dc, c3, x, y, bw, bh, id, mais) {
        dc.setColor(tocado(id) ? 0x0050C0 : 0x303030, Graphics.COLOR_TRANSPARENT);
        dc.fillRoundedRectangle(x, y, bw, bh, 6);
        dc.setColor(c3 ? Graphics.COLOR_WHITE : 0x606060, Graphics.COLOR_TRANSPARENT);
        dc.fillRectangle(x + bw / 2 - 9, y + bh / 2 - 2, 18, 4);
        if (mais) {
            dc.fillRectangle(x + bw / 2 - 2, y + bh / 2 - 9, 4, 18);
        }
    }

    // linha com [-] trilho com cursor [+]; v de 0 a max (-1 = ainda nao chegou)
    function deslizante(dc, c3, y, bh, nome, v, max, idMenos, idMais, idBarra) {
        var w = largura;
        var x0 = volX0();
        var x1 = volX1();
        var alto = bh > 70;                             // linha baixa: titulo e trilho entre os botoes
        var ba = 44;
        var cy = alto ? (y + bh - 28) : (y + bh / 2);
        botoes.add([0, y, 48, bh, idMenos]);
        botoes.add([w - 48, y, 48, bh, idMais]);
        botoes.add([48, y, w - 96, bh, idBarra]);
        dc.setColor(0x505050, Graphics.COLOR_TRANSPARENT);
        dc.drawRoundedRectangle(3, y + 2, w - 6, bh - 4, 8);
        dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
        dc.drawText(w / 2, y + (alto ? 11 : 6), alto ? Graphics.FONT_MEDIUM : Graphics.FONT_SMALL,
            nome + " " + (v >= 0 ? (v + "%") : "?"), Graphics.TEXT_JUSTIFY_CENTER);
        maisMenos(dc, c3, 8, cy - ba / 2, 38, ba, idMenos, false);
        maisMenos(dc, c3, w - 46, cy - ba / 2, 38, ba, idMais, true);
        if (!alto) {
            cy += 13;
        }
        dc.setColor(0x404040, Graphics.COLOR_TRANSPARENT);
        dc.fillRoundedRectangle(x0, cy - 5, x1 - x0, 10, 5);
        if (v >= 0) {
            var px = x0 + (x1 - x0) * v / max;
            dc.setColor(c3 ? 0x00A0FF : 0x606060, Graphics.COLOR_TRANSPARENT);
            if (px - x0 >= 10) {
                dc.fillRoundedRectangle(x0, cy - 5, px - x0, 10, 5);
            }
            dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
            dc.fillCircle(px, cy, alto ? 11 : 9);
        }
    }

    // ================= barra de cima: icones, como no display =================
    // roda | C3 | celular | gravando | controle | radar | mochila | bateria do Edge | hora
    // (cinza escuro = desligado / nao tem)
    function barraTopo(dc, b, w, ok, c3) {
        var off = 0x484848;
        var fase = (System.getTimer() / 1000) % 2 == 0;
        dc.setColor(0x1C1C1C, Graphics.COLOR_TRANSPARENT);
        dc.fillRectangle(0, 0, w, 22);
        // roda: aro duplo + cubo. Verde = dados chegando, vermelho = nao
        cor(dc, ok ? 0x00E040 : 0xFF0000);
        dc.drawCircle(11, 11, 7);
        dc.drawCircle(11, 11, 6);
        dc.fillCircle(11, 11, 2);
        // C3: chip com perninhas. Verde = canal respondendo, laranja = conectado sem canal, vermelho = nao
        cor(dc, c3 ? 0x00E040 : (b.conectado ? 0xFF8000 : 0xFF0000));
        dc.fillRectangle(27, 6, 10, 10);
        for (var i = 0; i < 3; i++) {
            dc.fillRectangle(24, 7 + i * 3, 16, 1);
        }
        // celular: outro app (fora este painel) conectado no C3
        cor(dc, (c3 && b.apps > 1) ? 0x00E0FF : off);
        dc.drawRoundedRectangle(47, 3, 10, 16, 2);
        dc.fillRectangle(50, 15, 4, 1);
        // atividade do Edge: vermelho gravando, laranja pausada
        cor(dc, gravando == Activity.TIMER_STATE_ON ? 0xFF0000
            : ((gravando == Activity.TIMER_STATE_PAUSED || gravando == Activity.TIMER_STATE_STOPPED) ? 0xFF9000 : off));
        dc.fillCircle(74, 11, 4);
        // controle de dedo: anel com o botao em cima
        cor(dc, corAparelho(c3 ? b.ctrlEstado : 0, b.ctrlBat, fase, off));
        dc.drawCircle(95, 13, 5);
        dc.drawCircle(95, 13, 4);
        dc.fillRectangle(92, 2, 7, 5);
        // radar: ponto + 2 arcos (laranja com veiculo atras)
        cor(dc, (c3 && b.radarAtivo()) ? 0xFF9000 : corAparelho(c3 ? b.radarEstado : 0, b.radarBat, fase, off));
        dc.fillCircle(120, 16, 2);
        dc.setPenWidth(2);
        dc.drawArc(120, 16, 7, Graphics.ARC_COUNTER_CLOCKWISE, 45, 135);
        dc.drawArc(120, 16, 12, Graphics.ARC_COUNTER_CLOCKWISE, 45, 135);
        dc.setPenWidth(1);
        // mochila: 3 bolinhas. RGB conectada, amarelo piscando procurando, cinza solta
        var mo = c3 ? b.moEstado : 0;
        var am = (mo == 1 || mo == 2) ? (fase ? 0xFFD000 : 0x504000) : off;
        cor(dc, mo == 3 ? 0xFF0000 : am);
        dc.fillCircle(142, 7, 3);
        cor(dc, mo == 3 ? 0x00E040 : am);
        dc.fillCircle(138, 14, 3);
        cor(dc, mo == 3 ? 0x3060FF : am);
        dc.fillCircle(146, 14, 3);
        // bateria do Edge
        var bat = System.getSystemStats().battery.toNumber();
        cor(dc, bat > 40 ? 0x00E040 : (bat > 15 ? 0xFFD000 : 0xFF0000));
        dc.drawRectangle(158, 6, 22, 11);
        dc.fillRectangle(180, 9, 2, 5);
        dc.fillRectangle(160, 8, (18 * bat / 100 > 0) ? 18 * bat / 100 : 1, 7);
        // hora
        var r = System.getClockTime();
        cor(dc, Graphics.COLOR_WHITE);
        dc.drawText(w - 4, 11, Graphics.FONT_SMALL, r.hour.format("%02d") + ":" + r.min.format("%02d"),
            Graphics.TEXT_JUSTIFY_RIGHT | Graphics.TEXT_JUSTIFY_VCENTER);
    }

    function cor(dc, c) {
        dc.setColor(c, Graphics.COLOR_TRANSPARENT);
    }

    // controle e radar: verde conectado (amarelo com bateria <= 20 %), vermelho escuro longe, piscando pareando
    function corAparelho(estado, bat, fase, off) {
        if (estado == 2) { return (bat <= 20) ? 0xFFD000 : 0x00E040; }
        if (estado == 1) { return 0xA00000; }
        if (estado == 3) { return fase ? 0x00E0FF : 0x1C1C1C; }
        return off;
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

        barraTopo(dc, b, w, ok, b.temCanal());

        // ---- piscas: setas nos cantos de cima (tocar liga/desliga) ----
        seta(dc, 6, 1, b.pisca == 1, piscaFase, b.temCanal());
        seta(dc, w - 6, 2, b.pisca == 2, piscaFase, b.temCanal());

        // ---- velocidade ----
        dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
        dc.drawText(w / 2, 26, fonteVel, ok ? b.vel.format("%.0f") : "--", Graphics.TEXT_JUSTIFY_CENTER);
        dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
        var lim = (b.limite > 0) ? ("   lim " + b.limite.format("%.0f")) : "";
        dc.drawText(w / 2, 130, Graphics.FONT_XTINY, ok ? ("km/h" + lim) : b.estado, Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);

        // ---- barra do PWM, com o pico (igual ao display) ----
        var by = 144;
        var bh = 36;
        dc.setColor(0x505050, Graphics.COLOR_TRANSPARENT);
        dc.drawRoundedRectangle(6, by, w - 12, bh, 6);
        var cheia = w - 16;
        if (p > 0) {
            dc.setColor(corPwm(p), Graphics.COLOR_TRANSPARENT);
            dc.fillRectangle(8, by + 2, cheia * (p > 100 ? 100 : p) / 100, bh - 4);
        }
        var pico = ok ? b.picoPwm() : 0;
        if (pico > p) {
            dc.setColor(corPwm(pico), Graphics.COLOR_TRANSPARENT);
            var xp = 8 + cheia * (pico > 100 ? 100 : pico) / 100;
            dc.fillRectangle(xp - 4, by + 2, 4, bh - 4);
            dc.drawText(w - 6, 130, Graphics.FONT_XTINY, "pico " + pico + "%", Graphics.TEXT_JUSTIFY_RIGHT | Graphics.TEXT_JUSTIFY_VCENTER);
        }
        var tp = (ok && b.pwm >= 0) ? ("PWM " + p + "%") : "PWM --";
        dc.setColor(Graphics.COLOR_BLACK, Graphics.COLOR_TRANSPARENT);      // sombra: le bem sobre a barra
        dc.drawText(w / 2 + 1, by + bh / 2 + 1, Graphics.FONT_MEDIUM, tp, Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
        dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
        dc.drawText(w / 2, by + bh / 2, Graphics.FONT_MEDIUM, tp, Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);

        // freio: barra vermelha entre o PWM e a grade
        if (b.freio) {
            dc.setColor(0xFF0000, Graphics.COLOR_TRANSPARENT);
            dc.fillRectangle(6, by + bh + 5, w - 12, 7);
        }

        // ---- grade: bateria | corrente,  placa | motor | bateria (temperaturas),  trip | batimentos | max ----
        var y0 = by + bh + 17;
        var lh = (h - y0 - 1) / 3;
        var cw = w / 2;
        var c3 = w / 3;
        var branco = Graphics.COLOR_WHITE;
        caixa(dc, 0,  y0,      cw, lh, "BATERIA",  ok ? (b.bateria() + "%") : "--",
            ok ? ((b.bateriaBms() ? "" : "~ ") + b.tensao.format("%.1f") + " V") : "", branco);
        caixa(dc, cw, y0,      cw, lh, "CORRENTE", ok ? (b.corrente.format("%.1f") + " A") : "--",
            ok ? ((b.tensao * b.corrente).format("%.0f") + " W") : "", branco);
        caixa(dc, 0,      y0 + lh, c3, lh, "PLACA", ok ? (b.tempPlaca.format("%.0f") + "°") : "--", "",
            corTemp(b.tempPlaca, 65, 80));
        caixa(dc, c3,     y0 + lh, c3, lh, "MOTOR", (ok && b.tempMotor > -100) ? (b.tempMotor.format("%.0f") + "°") : "--", "",
            corTemp(b.tempMotor, 80, 100));
        caixa(dc, 2 * c3, y0 + lh, c3, lh, "BATERIA", (ok && b.tempBat > -100) ? (b.tempBat + "°") : "--", "",
            corTemp(b.tempBat, 45, 55));
        var y2 = y0 + 2 * lh;
        caixa(dc, 0,      y2, c3, lh, "TRIP", b.tripKm.format(b.tripKm < 10 ? "%.2f" : "%.1f"), "km", branco);
        caixa(dc, c3,     y2, c3, lh, "",     b.hr > 0 ? b.hr.toString() : "--",
            b.hrMax > 0 ? ("max " + b.hrMax) : "bpm", branco);   // sem maximo ainda (antes do play): "bpm"
        caixa(dc, 2 * c3, y2, c3, lh, "MAX",  b.maxRoda.format("%.1f"), "km/h", branco);
        // coracao no lugar do rotulo (cinza sem sensor)
        cor(dc, b.hr > 0 ? 0xFF2020 : 0x484848);
        dc.fillCircle(c3 + 12, y2 + 10, 3);
        dc.fillCircle(c3 + 18, y2 + 10, 3);
        dc.fillPolygon([[c3 + 9, y2 + 11], [c3 + 21, y2 + 11], [c3 + 15, y2 + 18]]);
    }

    // seta do pisca encostada em xp (ponta), lado 1 = esquerda, 2 = direita
    function seta(dc, xp, lado, ligado, fase, c3) {
        var d = (lado == 1) ? 1 : -1;
        var cy = 72;
        var pts = [[xp, cy], [xp + d * 22, cy - 22], [xp + d * 22, cy - 9], [xp + d * 40, cy - 9],
                   [xp + d * 40, cy + 9], [xp + d * 22, cy + 9], [xp + d * 22, cy + 22]];
        var cor = 0x303030;                             // apagada: so marca onde tocar
        if (ligado) {
            cor = fase ? 0x00E040 : 0x006020;
        } else if (!c3) {
            cor = 0x181818;
        }
        dc.setColor(cor, Graphics.COLOR_TRANSPARENT);
        dc.fillPolygon(pts);
    }

    function caixa(dc, x, y, cw, ch, rotulo, valor, extra, cor) {
        dc.setColor(0x404040, Graphics.COLOR_TRANSPARENT);
        dc.drawRoundedRectangle(x + 2, y + 2, cw - 4, ch - 4, 6);
        dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
        dc.drawText(x + 8, y + 4, Graphics.FONT_XTINY, rotulo, Graphics.TEXT_JUSTIFY_LEFT);
        if (!extra.equals("")) {
            dc.drawText(x + cw - 8, y + 4, Graphics.FONT_XTINY, extra, Graphics.TEXT_JUSTIFY_RIGHT);
        }
        dc.setColor(cor, Graphics.COLOR_TRANSPARENT);
        var f = Graphics.FONT_LARGE;
        if (dc.getTextWidthInPixels(valor, f) > cw - 8) {
            f = Graphics.FONT_MEDIUM;                   // nao cabe (ex.: 3 digitos na coluna estreita)
        }
        dc.drawText(x + cw / 2, y + ch / 2 + 8, f, valor,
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
