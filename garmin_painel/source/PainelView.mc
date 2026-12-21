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
    var pagina = 0;                    // 0 = painel, 1 e 2 = paginas do menu, 3 = calibrar o toque
    var menuQuando = 0;                // System.getTimer() do ultimo toque (o menu fecha sozinho em 10 s)
    var botoes = [];                   // [[x, y, w, h, id], ...] do ultimo desenho do menu
    var largura = 0;
    var altura = 0;
    var toqueX = -1;                   // ultimo toque (ponto azul no menu: confere se o toque cai no lugar)
    var toqueY = -1;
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
    const FITA_NOME = ["apagado", "cor fixa", "respirando", "arco-iris", "auto", "tracejado"];
    const COR_NOME = ["vermelho", "laranja", "amarelo", "verde", "ciano", "azul", "violeta", "branco"];
    const COR_RGB = [0xFF0000, 0xFF8000, 0xFFD000, 0x00FF00, 0x00FFC8, 0x3060FF, 0x9030FF, 0xFFFFFF];

    // ids dos botoes
    enum {
        B_LUZ, B_FITAS, B_BUZINA, B_SOM, B_FECHAR, B_PAGINA,
        B_MOTOR, B_PNEU, B_QUAL_BUZ, B_FREIO, B_COR, B_CALIBRAR,
        B_VOL_MENOS, B_VOL_MAIS, B_VOL_BARRA
    }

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
        if (pagina != 0 && System.getTimer() - menuQuando > (pagina == 3 ? 20000 : 10000)) {
            pagina = 0;
        }
        if (pagina == 3) {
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
        if (pagina == 3) {
            calibrarToque(cx, cy);
            WatchUi.requestUpdate();
            return true;
        }
        var x = (cal[0] * cx + cal[1]).toNumber();
        var y = (cal[2] * cy + cal[3]).toNumber();
        toqueX = x;
        toqueY = y;
        if (pagina == 0) {
            // cantos de cima = piscas; o resto da tela abre o menu
            var lado = (y < 140) ? ((x < 62) ? 1 : ((x >= largura - 62) ? 2 : 0)) : 0;
            if (lado != 0 && b != null && b.comando(2, lado)) {
                b.pisca = (b.pisca == lado) ? 0 : lado;
            } else {
                pagina = 1;                             // (sem C3, o pisca tambem abre o menu, que avisa)
                toqueX = -1;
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

    // comandos do canal (iguais aos do display): 2 pisca, 3 luz base, 6 teste freio, 8 modo fitas, 10 cor
    // das fitas, 12 som, 13 motor, 14 volume, 15 buzina (0x80 | n toca, 0 solta), 16 pneu
    function acao(b, id, x) {
        if (id == B_FECHAR) {
            pagina = 0;
            return;
        }
        if (id == B_PAGINA) {
            pagina = (pagina == 1) ? 2 : 1;
            return;
        }
        if (id == B_CALIBRAR) {
            pagina = 3;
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
        if (id == B_LUZ) {
            n = (b.luzBase + 1) % 4;
            if (b.comando(3, n)) { b.luzBase = n; }
        } else if (id == B_FITAS) {
            n = (b.ledModo + 1) % 6;
            if (b.comando(8, n)) { b.ledModo = n; }
        } else if (id == B_COR) {
            n = (b.ledCor < 0 || b.ledCor > 7) ? 0 : (b.ledCor + 1) % 8;
            if (b.comando(10, n)) { b.ledCor = n; }
        } else if (id == B_BUZINA) {
            b.comando(15, 0x80 | BUZ_C3[buzina]);
            b.comando(15, 0);                           // solta logo depois (o C3 toca o som inteiro)
        } else if (id == B_FREIO) {
            b.comando(6, 0);
        } else if (id == B_SOM) {
            n = (b.somLigado == 1) ? 0 : 1;
            if (b.comando(12, n)) { b.somLigado = n; b.somMexido = menuQuando; }
        } else if (id == B_MOTOR) {
            n = (b.somMotor + 1) % 4;
            if (b.comando(13, n)) { b.somMotor = n; b.somMexido = menuQuando; }
        } else if (id == B_PNEU) {
            n = (b.somPneu == 1) ? 0 : 1;
            if (b.comando(16, n)) { b.somPneu = n; b.somMexido = menuQuando; }
        } else if (b.somVol >= 0) {                     // volume (so depois que o C3 disse quanto e)
            var v = b.somVol;
            if (id == B_VOL_MENOS) {                    // passos finos embaixo, como no display
                v -= (v <= 10) ? 1 : ((v <= 30) ? 2 : 5);
            } else if (id == B_VOL_MAIS) {
                v += (v < 10) ? 1 : ((v < 30) ? 2 : 5);
            } else {                                    // barra: vai direto para o ponto tocado, de 5 em 5
                v = ((x - volX0()) * 100 / (volX1() - volX0()) + 2) / 5 * 5;
            }
            v = (v < 0) ? 0 : ((v > 100) ? 100 : v);
            if (b.comando(14, v)) { b.somVol = v; b.somMexido = menuQuando; }
        }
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
                pagina = 1;
                toqueX = -1;
                return;
            }
        }
        calMsg = "nao bateu, tente de novo";       // toque longe do alvo: nao guarda
    }

    // ================= menu =================
    function menu(dc, b, w, h) {
        var c3 = b.temCanal();
        dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
        dc.drawText(w / 2, 3, Graphics.FONT_XTINY, c3 ? ("MENU S16   " + pagina + "/2") : "sem C3: comandos parados",
            Graphics.TEXT_JUSTIFY_CENTER);
        botoes = [];
        var y0 = 22;
        var bh = (h - y0) / 4;
        if (pagina == 1) {
            volume(dc, b, c3, w, y0, bh);
            botao(dc, 0, y0 + bh, bh, B_LUZ, "LUZ BASE", nomeDe(LUZ_NOME, b.luzBase), c3, 0x202020);
            botao(dc, 1, y0 + bh, bh, B_FITAS, "FITAS", nomeDe(FITA_NOME, b.ledModo), c3, 0x202020);
            botao(dc, 0, y0 + 2 * bh, bh, B_BUZINA, "BUZINA", BUZ_NOME[buzina], c3, 0x202020);
            botao(dc, 1, y0 + 2 * bh, bh, B_SOM, "SOM", b.somLigado == 1 ? "ligado" : (b.somLigado == 0 ? "desligado" : "?"),
                c3, b.somLigado == 1 ? 0x104020 : 0x202020);
        } else {
            botao(dc, 0, y0, bh, B_MOTOR, "SOM MOTOR", nomeDe(MOTOR_NOME, b.somMotor), c3, 0x202020);
            botao(dc, 1, y0, bh, B_PNEU, "PNEU CANTA", b.somPneu == 1 ? "sim" : (b.somPneu == 0 ? "nao" : "?"),
                c3, b.somPneu == 1 ? 0x104020 : 0x202020);
            botao(dc, 0, y0 + bh, bh, B_QUAL_BUZ, "QUAL BUZINA", BUZ_NOME[buzina], true, 0x202020);
            botao(dc, 1, y0 + bh, bh, B_FREIO, "FREIO", "testar", c3, b.freio ? 0x801010 : 0x202020);
            botao(dc, 0, y0 + 2 * bh, bh, B_COR, "COR FITAS", nomeDe(COR_NOME, b.ledCor), c3, 0x202020);
            if (b.ledCor >= 0 && b.ledCor < 8) {
                dc.setColor(COR_RGB[b.ledCor], Graphics.COLOR_TRANSPARENT);
                dc.fillRectangle(14, y0 + 3 * bh - 16, w / 2 - 28, 5);
            }
            botao(dc, 1, y0 + 2 * bh, bh, B_CALIBRAR, "TOQUE", "calibrar", true, 0x202020);
        }
        botao(dc, 0, y0 + 3 * bh, bh, B_FECHAR, "", "FECHAR", true, 0x401010);
        botao(dc, 1, y0 + 3 * bh, bh, B_PAGINA, "", pagina == 1 ? "MAIS >" : "< VOLTA", true, 0x102848);
        if (toqueX >= 0) {                              // onde o ultimo toque caiu (para conferir o alinhamento)
            dc.setColor(0x00A0FF, Graphics.COLOR_TRANSPARENT);
            dc.fillCircle(toqueX, toqueY, 4);
        }
    }

    function nomeDe(lista, i) {
        return (i >= 0 && i < lista.size()) ? lista[i] : "?";
    }

    function tocado(id) {
        return apertado == id && System.getTimer() - apertadoQuando < 1200;
    }

    // botao grande: coluna 0 ou 1
    function botao(dc, col, y, bh, id, rotulo, valor, ativo, fundo) {
        var bw = largura / 2;
        var x = col * bw;
        botoes.add([x, y, bw, bh, id]);
        dc.setColor(tocado(id) ? 0x0050C0 : fundo, Graphics.COLOR_TRANSPARENT);
        dc.fillRoundedRectangle(x + 3, y + 3, bw - 6, bh - 6, 8);
        dc.setColor(0x505050, Graphics.COLOR_TRANSPARENT);
        dc.drawRoundedRectangle(x + 3, y + 3, bw - 6, bh - 6, 8);
        dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
        dc.drawText(x + bw / 2, y + 9, Graphics.FONT_TINY, rotulo, Graphics.TEXT_JUSTIFY_CENTER);
        dc.setColor(ativo ? Graphics.COLOR_WHITE : 0x606060, Graphics.COLOR_TRANSPARENT);
        dc.drawText(x + bw / 2, y + bh / 2 + (rotulo.equals("") ? 0 : 6), Graphics.FONT_MEDIUM, valor,
            Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
    }

    // volume: [-] trilho com cursor [+]
    function volume(dc, b, c3, w, y, bh) {
        var x0 = volX0();
        var x1 = volX1();
        var cy = y + bh / 2 + 10;
        botoes.add([0, y, 46, bh, B_VOL_MENOS]);
        botoes.add([w - 46, y, 46, bh, B_VOL_MAIS]);
        botoes.add([46, y, w - 92, bh, B_VOL_BARRA]);
        dc.setColor(0x505050, Graphics.COLOR_TRANSPARENT);
        dc.drawRoundedRectangle(3, y + 3, w - 6, bh - 6, 8);
        var v = b.somVol;
        dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
        dc.drawText(w / 2, y + 7, Graphics.FONT_MEDIUM, "VOLUME " + (v >= 0 ? (v + "%") : "?"), Graphics.TEXT_JUSTIFY_CENTER);
        // [-] e [+] desenhados (ficam iguais em qualquer fonte)
        for (var i = 0; i < 2; i++) {
            var bx = (i == 0) ? 8 : w - 46;
            dc.setColor(tocado(i == 0 ? B_VOL_MENOS : B_VOL_MAIS) ? 0x0050C0 : 0x303030, Graphics.COLOR_TRANSPARENT);
            dc.fillRoundedRectangle(bx, cy - 22, 38, 44, 6);
            dc.setColor(c3 ? Graphics.COLOR_WHITE : 0x606060, Graphics.COLOR_TRANSPARENT);
            dc.fillRectangle(bx + 10, cy - 2, 18, 4);
            if (i == 1) {
                dc.fillRectangle(bx + 17, cy - 9, 4, 18);
            }
        }
        dc.setColor(0x404040, Graphics.COLOR_TRANSPARENT);
        dc.fillRoundedRectangle(x0, cy - 5, x1 - x0, 10, 5);
        if (v >= 0) {
            var px = x0 + (x1 - x0) * v / 100;
            dc.setColor(c3 ? 0x00A0FF : 0x606060, Graphics.COLOR_TRANSPARENT);
            if (px - x0 >= 10) {
                dc.fillRoundedRectangle(x0, cy - 5, px - x0, 10, 5);
            }
            dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
            dc.fillCircle(px, cy, 11);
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

        // ---- piscas: setas nos cantos de cima (tocar liga/desliga) ----
        seta(dc, 6, 1, b.pisca == 1, piscaFase, b.temCanal());
        seta(dc, w - 6, 2, b.pisca == 2, piscaFase, b.temCanal());

        // ---- velocidade ----
        dc.setColor(Graphics.COLOR_WHITE, Graphics.COLOR_TRANSPARENT);
        dc.drawText(w / 2, 26, fonteVel, ok ? b.vel.format("%.0f") : "--", Graphics.TEXT_JUSTIFY_CENTER);
        dc.setColor(Graphics.COLOR_LT_GRAY, Graphics.COLOR_TRANSPARENT);
        var lim = (b.limite > 0) ? ("   lim " + b.limite.format("%.0f")) : "";
        dc.drawText(w / 2, 130, Graphics.FONT_XTINY, "km/h" + lim, Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);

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

        // ---- grade: bateria | corrente,  placa | motor | bateria (temperaturas),  trip | max ----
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
        caixa(dc, 0,  y0 + 2 * lh, cw, lh, "TRIP",     b.tripKm.format("%.2f"), "km", branco);
        caixa(dc, cw, y0 + 2 * lh, cw, lh, "MAX",      b.maxRoda.format("%.1f"), "km/h", branco);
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
