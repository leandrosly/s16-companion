// S16 Companion - teste BLE: a tela do data field (veja o cabecalho em S16TesteApp.mc)
import Toybox.Graphics;
import Toybox.Lang;
import Toybox.WatchUi;

class S16TesteView extends WatchUi.DataField {

    function initialize() {
        DataField.initialize();
    }

    function compute(info) {
        return null;
    }

    function onUpdate(dc) {
        var b = getApp().ble;
        var w = dc.getWidth();
        var h = dc.getHeight();
        dc.setColor(Graphics.COLOR_BLACK, Graphics.COLOR_WHITE);
        dc.clear();
        if (b == null) {
            dc.drawText(w / 2, h / 2, Graphics.FONT_SMALL, "sem BLE", Graphics.TEXT_JUSTIFY_CENTER | Graphics.TEXT_JUSTIFY_VCENTER);
            return;
        }
        var f = Graphics.FONT_XTINY;
        var lh = dc.getFontHeight(f) + 2;
        var y = 4;
        dc.drawText(4, y, f, "S16 teste BLE  " + VERSAO, Graphics.TEXT_JUSTIFY_LEFT); y += lh;
        dc.setColor(b.estado.equals("RECEBENDO") ? Graphics.COLOR_DK_GREEN : Graphics.COLOR_RED, Graphics.COLOR_TRANSPARENT);
        dc.drawText(4, y, Graphics.FONT_SMALL, b.estado, Graphics.TEXT_JUSTIFY_LEFT); y += dc.getFontHeight(Graphics.FONT_SMALL) + 2;
        dc.setColor(Graphics.COLOR_BLACK, Graphics.COLOR_TRANSPARENT);
        dc.drawText(4, y, f, "aparelho: " + b.achado, Graphics.TEXT_JUSTIFY_LEFT); y += lh;
        dc.drawText(4, y, f, "quadros: " + b.quadros + "   A9: " + b.a9, Graphics.TEXT_JUSTIFY_LEFT); y += lh;
        dc.drawText(4, y, f, "ultimo: " + b.ultimo, Graphics.TEXT_JUSTIFY_LEFT); y += lh + 4;
        if (b.a9 > 0 && y < h - 20) {
            dc.drawText(w / 2, y, Graphics.FONT_NUMBER_MEDIUM, b.vel.format("%.1f"), Graphics.TEXT_JUSTIFY_CENTER);
            y += dc.getFontHeight(Graphics.FONT_NUMBER_MEDIUM);
            dc.drawText(w / 2, y, Graphics.FONT_SMALL, "km/h   " + b.tensao.format("%.1f") + " V", Graphics.TEXT_JUSTIFY_CENTER);
        }
    }
}
