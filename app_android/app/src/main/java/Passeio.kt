package systems.leandro.s16

// Gravador de passeio: um CSV por passeio, no formato do EUC World (mesmas colunas, na mesma ordem e
// com os mesmos nomes), para abrir no eucviewer (eucviewer.ried.no) como se fosse do EUC World.
// Depois da coluna "extra" do EUC World vem o que so a gente tem:
//   PWM                o eucviewer le essa coluna pelo nome e mostra o PWM
//   c3, pisca, freio   o C3 respondendo, piscas (0/1 esq/2 dir) e luz de freio
//   radar_*            carros atras: quantos, o mais perto (distancia, velocidade de aproximacao e a
//                      absoluta = aproximacao + a nossa) e a lista "id:dist:vel;..."
//   evento             o que mudou nessa linha (pisca, freio, carro chegou/passou, C3 caiu/voltou)
// Junto vai um .txt com tudo que o C3 escreveu no terminal durante o passeio (hora + linha).
//
// Como no EUC World: depois de comecar (sozinho, quando chegam dados da roda, ou pelo botao "Gravar agora"),
// o MESMO arquivo continua ate o usuario mandar parar, mesmo que a roda desligue ou desconecte no meio
// (parada para um lanche, por exemplo); as linhas so param enquanto nao ha dados. Por seguranca, fecha
// sozinho depois de 6 h sem dados (esqueceu gravando).
// Enquanto grava, os arquivos ficam na pasta do app; ao fechar vao para Downloads/S16/Passeios.
// Se o app morrer no meio, o que ficou e levado para la na proxima vez que o servico subir.
//
// Economia de energia: com ela ligada o Android costuma cortar o GPS quando a tela apaga. Se estiver ligada ao
// comecar (ou for ligada no meio), o app mostra uma notificacao com som e, com o app
// aberto, um aviso no meio da tela (Telas.kt); os dois levam a tela do Android para desligar.
// Tambem toca 3 bipes no fone/comunicador, na hora e a cada 2 min, ate desligar a economia ou tocar em "Ignorar"
// (que cala tudo). Com carro no radar os bipes esperam, para nao confundir com o bipe do radar.
//
// Tudo de arquivo e GPS roda numa thread propria ("passeio"); quem chama de fora so faz post.

import android.Manifest
import android.annotation.SuppressLint
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.ContentValues
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.media.AudioManager
import android.media.ToneGenerator
import android.os.Build
import android.os.Bundle
import android.os.Environment
import android.os.Handler
import android.os.HandlerThread
import android.os.PowerManager
import android.provider.MediaStore
import android.provider.Settings
import android.util.Log
import androidx.core.app.NotificationCompat
import androidx.core.content.ContextCompat
import kotlinx.coroutines.flow.MutableStateFlow
import java.io.BufferedWriter
import java.io.File
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

/** Situacao do gravador, para a tela. */
data class EstadoPasseio(
    val gravando: Boolean = false,
    val nome: String = "",
    val inicio: Long = 0,
    val linhas: Int = 0,
    val km: Float = 0f,
    val gps: Boolean = false,          // GPS com posicao recente
    val economia: Boolean = false,     // gravando com a economia de energia do celular ligada
    val economiaIgnorada: Boolean = false,   // o usuario tocou em "Ignorar" (vale ate ela desligar, ou o proximo passeio)
    val semDadosDesde: Long = 0,       // >0: gravando, mas a roda nao manda dados desde esta hora (pausa)
)

object Passeio {
    private const val TAG = "Passeio"
    const val PREF_GRAVAR = "passeio_gravar"          // gravar sozinho (padrao: sim)
    const val PREF_TERMINAL = "passeio_terminal"      // gravar o terminal do C3 junto (padrao: sim)
    const val PASTA = "S16/Passeios"                  // dentro de Downloads
    private const val INTERVALO = 500L                // ms entre linhas (o EUC World grava 2 a 4 por segundo)
    private const val FECHA_APOS = 6 * 3_600_000L     // seguranca: 6 h sem dados da roda fecha o passeio
    private const val REARMA_APOS = 120_000L          // depois de "Parar": so volta a gravar sozinho quando a roda
                                                      // ficar 2 min sem dados (desligou) e voltar
    private const val R_BATERIA = 0.09f               // ohm, para a "battery_corrected_voltage" (igual ao EUC World)

    private const val CANAL_AVISOS = "avisos"
    private const val ID_ECONOMIA = 17                // (16 e a notificacao fixa do ConexaoService)

    val estado = MutableStateFlow(EstadoPasseio())
    /** Pedido manual de gravar (com o automatico desligado): abre o passeio quando a roda mandar dados. */
    val pedido = MutableStateFlow(false)

    private val thread = HandlerThread("passeio").apply { start() }
    private val h = Handler(thread.looper)
    private var ctx: Context? = null
    private var link: C3Link? = null
    private var rodando = false

    // ---- arquivos do passeio atual ----
    private var csv: BufferedWriter? = null
    private var txt: BufferedWriter? = null
    private var arqCsv: File? = null
    private var arqTxt: File? = null
    private var linhasDesdeFlush = 0

    // ---- contas do passeio ----
    private var t0 = 0L
    private var ultimoDado = 0L
    private var paradoPeloUsuario = false             // apertou "Parar": nao recomeca sozinho ate a roda desligar
    private var ultimoFresco = 0L
    private var ultimaLinha = 0L
    private var segAndando = 0.0
    private var distKm = 0.0
    private var total0 = -1f
    private var velMax = 0f
    private var energiaWh = 0.0
    private var vAnt = -1f
    private var acel = 0f
    private val extras = ArrayDeque<String>()
    private var nomeAnotado = false
    // eventos
    private var piscaAnt = 0
    private var freioAnt = false
    private var c3Ant = false
    private var economiaVista = 0L                    // hora da ultima conferida na economia de energia
    private var economiaBipe = 0L                     // hora dos ultimos 3 bipes (0 = ainda nao tocou)
    private const val ECONOMIA_REPETE = 120_000L      // repete os bipes a cada 2 min
    private var eventoEconomia: String? = null        // vai na proxima linha do CSV
    private var idsAnt = emptyMap<Int, VeiculoRadar>()

    // ---- GPS ----
    private var loc: Location? = null
    private var locAnt: Location? = null
    private var gps0 = 0L
    private var gpsAndando = 0.0
    private var gpsDistKm = 0.0
    private var gpsMax = 0f
    private var ouvindoGps = false
    private val ouvinte = object : LocationListener {
        override fun onLocationChanged(l: Location) = novaPosicao(l)
        @Deprecated("Deprecated in Java") override fun onStatusChanged(p: String?, s: Int, e: Bundle?) {}
        override fun onProviderEnabled(p: String) {}
        override fun onProviderDisabled(p: String) {}
    }

    private val fmtData = SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss.SSSZ", Locale.US)   // 2026-12-15T18:35:45.531-0300
    private val fmtNome = SimpleDateFormat("yyyy-MM-dd_HHmmss", Locale.US)
    private val fmtHora = SimpleDateFormat("HH:mm:ss.SSS", Locale.US)

    // As colunas do EUC World, na ordem dele (nao mexer: o eucviewer e outros leem por estes nomes)
    private val COLUNAS_EUC = listOf(
        "datetime", "duration", "duration_riding", "distance", "distance_total", "speed", "speed_avg",
        "speed_avg_riding", "speed_max", "speed_limit", "acceleration", "voltage", "current", "current_phase",
        "power", "energy_consumption", "energy_consumed", "battery", "battery_corrected_voltage", "temp",
        "temp_motor", "temp_batt", "temp_cpu", "temp_imu", "safety_margin", "cpu_load", "tilt", "roll", "fan",
        "alert", "alarm", "gps_datetime", "gps_duration", "gps_duration_riding", "gps_distance", "gps_lat",
        "gps_lon", "gps_speed", "gps_speed_avg", "gps_speed_avg_riding", "gps_speed_max", "gps_alt",
        "gps_bearing", "gps_acc", "hr", "extra",
    )
    private val COLUNAS_NOSSAS = listOf(
        "PWM", "c3", "pisca", "freio", "radar", "radar_n", "radar_dist", "radar_vel", "radar_vel_abs",
        "radar_veiculos", "radar_bat", "ctrl_bat", "evento",
    )

    // ================= chamado de fora =================

    /** O servico chama ao subir: comeca a vigiar os dados da roda. */
    fun iniciar(c: Context, l: C3Link) {
        ctx = c.applicationContext
        link = l
        h.post {
            if (rodando) return@post
            rodando = true
            recuperarSobras()
            h.post(vigia)
        }
    }

    /** O servico chama ao parar: fecha o passeio que estiver aberto. */
    fun parar() {
        h.post {
            rodando = false
            h.removeCallbacks(vigia)
            fechar()
        }
    }

    /** Fecha o passeio atual agora (botao na tela). Com o automatico ligado e a roda mandando, abre outro. */
    fun fecharAgora() { h.post { pedido.value = false; if (csv != null) paradoPeloUsuario = true; fechar() } }

    /** Comeca a gravar agora (ou assim que a roda mandar dados), mesmo com o automatico desligado. */
    fun gravarAgora() { pedido.value = true }

    /** Uma linha que o C3 escreveu no terminal (vem do C3Link). */
    fun linhaTerminal(s: String) {
        val agora = System.currentTimeMillis()
        h.post {
            val w = txt ?: return@post
            try { w.write(fmtHora.format(Date(agora))); w.write(' '.code); w.write(s); w.newLine() } catch (_: Exception) {}
        }
    }

    // ================= laco principal =================

    private val vigia = object : Runnable {
        override fun run() {
            if (!rodando) return
            try { passo() } catch (e: Exception) { Log.w(TAG, "passo: $e") }
            h.postDelayed(this, INTERVALO)
        }
    }

    private fun passo() {
        val l = link ?: return
        val c = ctx ?: return
        val agora = System.currentTimeMillis()
        val r = l.roda.value
        val fresco = r.quando != 0L && agora - r.quando < 3_000 && l.conexao.value == Conexao.CONECTADO
        val prefs = c.getSharedPreferences("s16", Context.MODE_PRIVATE)

        if (fresco) ultimoFresco = agora
        else if (paradoPeloUsuario && agora - ultimoFresco > REARMA_APOS) paradoPeloUsuario = false

        if (csv == null) {
            val auto = prefs.getBoolean(PREF_GRAVAR, true) && !paradoPeloUsuario
            if (fresco && (pedido.value || auto)) { pedido.value = false; paradoPeloUsuario = false; abrir(agora) }
            return
        }
        l.terminalGravar(prefs.getBoolean(PREF_TERMINAL, true))
        conferirEconomia(c, agora)
        if (fresco) lembrarEconomia(l, agora)
        if (!fresco) {
            val st = estado.value
            if (st.semDadosDesde == 0L && agora - ultimoDado > 3_000) estado.value = st.copy(semDadosDesde = ultimoDado)
            if (agora - ultimoDado > FECHA_APOS) fechar()
            return
        }
        if (estado.value.semDadosDesde != 0L) estado.value = estado.value.copy(semDadosDesde = 0)
        ultimoDado = agora
        escreverLinha(agora, r, l)
    }

    // ================= economia de energia =================

    /** A cada 2 s, gravando: avisa quando a economia de energia esta ligada (uma vez por vez que ela liga). */
    private fun conferirEconomia(c: Context, agora: Long) {
        if (agora - economiaVista < 2_000) return
        economiaVista = agora
        val ligada = c.getSystemService(PowerManager::class.java)?.isPowerSaveMode == true
        if (ligada == estado.value.economia) return
        estado.value = estado.value.copy(economia = ligada, economiaIgnorada = false)
        economiaBipe = 0
        eventoEconomia = if (ligada) "economia de energia=on" else "economia de energia=off"
        if (ligada) avisarEconomia(c) else tirarAviso(c)
    }

    /** 3 bipes na hora e depois a cada 2 min, ate desligar a economia ou ignorar. Carro no radar: espera. */
    private fun lembrarEconomia(l: C3Link, agora: Long) {
        val st = estado.value
        if (!st.economia || st.economiaIgnorada) return
        if (economiaBipe != 0L && agora - economiaBipe < ECONOMIA_REPETE) return
        if (l.radar.value.isNotEmpty()) return
        economiaBipe = agora
        l.bipesAviso()
    }

    /** Botao "Ignorar" do aviso: cala os bipes e tira a notificacao. */
    fun ignorarEconomia() {
        h.post {
            estado.value = estado.value.copy(economiaIgnorada = true)
            link?.bipesAvisoPara()
            ctx?.let { tirarAviso(it) }
        }
    }

    /** Tela do Android onde se desliga a economia de energia (ou as configuracoes, se o celular nao tiver essa). */
    fun telaEconomia(c: Context): Intent {
        var tela = Intent(Settings.ACTION_BATTERY_SAVER_SETTINGS)
        if (tela.resolveActivity(c.packageManager) == null) tela = Intent(Settings.ACTION_SETTINGS)
        return tela.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
    }

    @SuppressLint("MissingPermission")                // sem a permissao de notificacao o Android so ignora
    private fun avisarEconomia(c: Context) {
        try {
            val nm = c.getSystemService(NotificationManager::class.java) ?: return
            nm.createNotificationChannel(
                NotificationChannel(CANAL_AVISOS, "Avisos do passeio", NotificationManager.IMPORTANCE_HIGH).apply {
                    description = "Economia de energia ligada durante a gravação"
                    enableVibration(true)
                })
            val abrir = PendingIntent.getActivity(c, ID_ECONOMIA, telaEconomia(c),
                PendingIntent.FLAG_UPDATE_CURRENT or PendingIntent.FLAG_IMMUTABLE)
            nm.notify(ID_ECONOMIA, NotificationCompat.Builder(c, CANAL_AVISOS)
                .setSmallIcon(R.drawable.ic_notificacao)
                .setContentTitle("Economia de energia ligada")
                .setContentText("O GPS do passeio pode falhar. Toque para desligar.")
                .setContentIntent(abrir)
                .setCategory(NotificationCompat.CATEGORY_REMINDER)
                .setPriority(NotificationCompat.PRIORITY_HIGH)
                .setVisibility(NotificationCompat.VISIBILITY_PUBLIC)
                .build())
        } catch (e: Exception) { Log.w(TAG, "aviso da economia: $e") }
    }

    private fun tirarAviso(c: Context) {
        try { c.getSystemService(NotificationManager::class.java)?.cancel(ID_ECONOMIA) } catch (_: Exception) {}
    }

    // ================= abrir / fechar =================

    private fun pastaTrabalho(): File = File(ctx!!.filesDir, "passeios").apply { mkdirs() }

    private fun abrir(agora: Long) {
        val base = "S16_passeio_" + fmtNome.format(Date(agora))
        try {
            arqCsv = File(pastaTrabalho(), "$base.csv")
            arqTxt = File(pastaTrabalho(), "${base}_c3.txt")
            csv = arqCsv!!.bufferedWriter()
            txt = arqTxt!!.bufferedWriter()
            csv!!.write((COLUNAS_EUC + COLUNAS_NOSSAS).joinToString(","))
            csv!!.newLine()
            txt!!.write("# S16 Companion - terminal do C3 durante o passeio $base"); txt!!.newLine()
        } catch (e: Exception) {
            Log.w(TAG, "nao consegui abrir o passeio: $e")
            csv = null; txt = null
            return
        }
        t0 = agora; ultimoDado = agora; ultimaLinha = 0
        segAndando = 0.0; distKm = 0.0; total0 = -1f; velMax = 0f; energiaWh = 0.0; vAnt = -1f; acel = 0f
        loc = null; locAnt = null; gps0 = 0; gpsAndando = 0.0; gpsDistKm = 0.0; gpsMax = 0f
        piscaAnt = 0; freioAnt = false; c3Ant = false; idsAnt = emptyMap()
        extras.clear(); nomeAnotado = false
        economiaVista = 0; economiaBipe = 0; eventoEconomia = null
        extras += "app=S16 Companion"
        extras += "euc.make=King Song"
        extras += "euc.type=KINGSONG"
        linhasDesdeFlush = 0
        ligarGps()
        estado.value = EstadoPasseio(true, base, agora, 0, 0f, false)
        Log.i(TAG, "gravando $base")
    }

    private fun fechar() {
        val w = csv ?: return
        try { w.flush(); w.close() } catch (_: Exception) {}
        try { txt?.flush(); txt?.close() } catch (_: Exception) {}
        csv = null; txt = null
        desligarGps()
        ctx?.let { tirarAviso(it) }
        link?.terminalGravar(false)
        val linhas = estado.value.linhas
        listOfNotNull(arqCsv, arqTxt).forEach { f ->
            if (linhas < 4) f.delete()                           // passeio vazio (liga/desliga): nao guarda
            else if (exportar(f)) f.delete()
        }
        arqCsv = null; arqTxt = null
        estado.value = EstadoPasseio()
    }

    /** Passeios que ficaram na pasta do app (o app morreu gravando): leva para Downloads. */
    private fun recuperarSobras() {
        pastaTrabalho().listFiles()?.forEach { f ->
            if (f == arqCsv || f == arqTxt) return@forEach
            if (f.length() < 600) { f.delete(); return@forEach }
            if (exportar(f)) f.delete()
        }
    }

    /** Copia um arquivo para Downloads/S16/Passeios (Android 10+) ou para a pasta externa do app. */
    private fun exportar(f: File): Boolean {
        val c = ctx ?: return false
        return try {
            if (Build.VERSION.SDK_INT >= 29) {
                val cv = ContentValues().apply {
                    put(MediaStore.MediaColumns.DISPLAY_NAME, f.name)
                    put(MediaStore.MediaColumns.MIME_TYPE, if (f.name.endsWith(".csv")) "text/csv" else "text/plain")
                    put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/" + PASTA)
                }
                val uri = c.contentResolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, cv) ?: return false
                c.contentResolver.openOutputStream(uri)?.use { o -> f.inputStream().use { it.copyTo(o) } } ?: return false
            } else {
                val dir = File(c.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS), "Passeios").apply { mkdirs() }
                f.copyTo(File(dir, f.name), overwrite = true)
            }
            true
        } catch (e: Exception) {
            Log.w(TAG, "exportar ${f.name}: $e")
            false
        }
    }

    // ================= GPS =================

    @SuppressLint("MissingPermission")
    private fun ligarGps() {
        val c = ctx ?: return
        if (ContextCompat.checkSelfPermission(c, Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED) return
        val lm = c.getSystemService(LocationManager::class.java) ?: return
        try {
            lm.requestLocationUpdates(LocationManager.GPS_PROVIDER, 1_000L, 0f, ouvinte, thread.looper)
            ouvindoGps = true
        } catch (e: Exception) { Log.w(TAG, "GPS: $e") }
    }

    private fun desligarGps() {
        if (!ouvindoGps) return
        try { ctx?.getSystemService(LocationManager::class.java)?.removeUpdates(ouvinte) } catch (_: Exception) {}
        ouvindoGps = false
    }

    private fun novaPosicao(l: Location) {
        if (csv == null) return
        val ant = locAnt
        if (gps0 == 0L) gps0 = l.time
        val vel = if (l.hasSpeed()) l.speed * 3.6f else 0f
        if (ant != null && l.accuracy < 25f) {
            val dt = (l.time - ant.time) / 1000.0
            if (dt in 0.0..10.0 && vel > 2f) {
                gpsAndando += dt
                gpsDistKm += ant.distanceTo(l) / 1000.0
            }
        }
        if (l.accuracy < 25f && vel > gpsMax) gpsMax = vel
        locAnt = l
        loc = l
    }

    // ================= uma linha =================

    private fun f(x: Double, n: Int) = String.format(Locale.US, "%.${n}f", x)
    private fun f(x: Float, n: Int) = f(x.toDouble(), n)

    private fun escreverLinha(agora: Long, r: DadosRoda, l: C3Link) {
        val w = csv ?: return
        val dtReal = if (ultimaLinha == 0L) 0.0 else (agora - ultimaLinha) / 1000.0
        ultimaLinha = agora
        val dt = if (dtReal > 3.0) 0.0 else dtReal           // voltou de uma pausa: nao integra o buraco
        val v = r.velocidade
        // distancia: pelo hodometro da roda (igual ao EUC World); sem ele, integra a velocidade
        if (r.totalKm > 0f) {
            if (total0 < 0f) total0 = r.totalKm
            distKm = (r.totalKm - total0).toDouble()
        } else distKm += v * dt / 3600.0
        if (v > 2f) segAndando += dt
        if (v > velMax) velMax = v
        energiaWh += r.tensao * r.corrente * dt / 3600.0
        if (vAnt >= 0f && dt > 0) acel = 0.7f * acel + 0.3f * (((v - vAnt) / 3.6f) / dt.toFloat())
        vAnt = v
        val dur = (agora - t0) / 1000.0

        if (!nomeAnotado && r.nome.isNotEmpty()) {
            nomeAnotado = true
            extras += "euc.name=${r.nome}"
            extras += "euc.model=${r.nome.substringBeforeLast('-', r.nome)}"
        }

        val e = l.estado.value
        val ctl = l.controle.value
        val carros = l.radar.value
        val c3 = e.recebido && agora - e.quando < 5_000
        val evs = mutableListOf<String>()
        if (dtReal > 3.0) evs += "roda voltou (%d min sem dados)".format(Math.round(dtReal / 60))
        eventoEconomia?.let { evs += it; eventoEconomia = null }
        if (c3 != c3Ant) evs += if (c3) "c3=ok" else "c3=sem resposta"
        if (c3 && e.pisca != piscaAnt) evs += "pisca=" + when (e.pisca) { 1 -> "esquerda"; 2 -> "direita"; else -> "off" }
        if (c3 && e.freio != freioAnt) evs += if (e.freio) "freio=on" else "freio=off"
        val ids = carros.associateBy { it.id }
        ids.values.filter { it.id !in idsAnt }.forEach { evs += "radar+#${it.id} ${it.dist}m ${it.vel}km/h" }
        idsAnt.values.filter { it.id !in ids }.forEach { evs += "radar-#${it.id} (ultimo ${it.dist}m)" }
        c3Ant = c3; if (c3) { piscaAnt = e.pisca; freioAnt = e.freio }; idsAnt = ids

        val g = loc                                                     // (repete a ultima posicao, como o EUC World)
        val sb = StringBuilder(400)
        fun c(x: Any?) { if (sb.isNotEmpty()) sb.append(','); if (x != null) sb.append(x.toString().replace(',', ';')) }

        c(fmtData.format(Date(agora)))                                 // datetime
        c(dur.toInt())                                                 // duration
        c(segAndando.toInt())                                          // duration_riding
        c(f(distKm, 3))                                                // distance
        c(if (r.totalKm > 0f) f(r.totalKm, 3) else null)               // distance_total
        c(f(v, 2))                                                     // speed
        c(f(if (dur > 0) distKm / dur * 3600 else 0.0, 2))             // speed_avg
        c(f(if (segAndando > 0) distKm / segAndando * 3600 else 0.0, 2)) // speed_avg_riding
        c(f(velMax, 2))                                                // speed_max
        c(if (r.limite > 0f) f(r.limite, 2) else null)                 // speed_limit
        c(f(acel, 2))                                                  // acceleration (m/s2)
        c(f(r.tensao, 2))                                              // voltage
        c(f(r.corrente, 2))                                            // current
        c(null)                                                        // current_phase
        c(Math.round(r.tensao * r.corrente))                           // power
        c(if (distKm > 0.1) f(energiaWh / distKm, 1) else null)        // energy_consumption (Wh/km)
        c(f(energiaWh, 1))                                             // energy_consumed (Wh)
        c(r.bateria)                                                   // battery
        c(f(r.tensao + r.corrente * R_BATERIA, 2))                     // battery_corrected_voltage
        c(Math.round(r.temperatura))                                   // temp
        c(if (r.tempMotor > -100f) Math.round(r.tempMotor) else null)  // temp_motor
        c(if (r.tempBat > -100f) Math.round(r.tempBat) else null)      // temp_batt
        c(null); c(null)                                               // temp_cpu, temp_imu
        c(if (r.pwm >= 0) 100 - r.pwm else null)                       // safety_margin
        c(null); c(null); c(null)                                      // cpu_load, tilt, roll
        c(if (r.ventoinha >= 0) r.ventoinha else null)                 // fan
        c(null); c(null)                                               // alert, alarm
        if (g != null) {
            val gd = if (gps0 > 0) (g.time - gps0) / 1000.0 else 0.0
            c(fmtData.format(Date(g.time - g.time % 1000)))            // gps_datetime
            c(gd.toInt())                                              // gps_duration
            c(gpsAndando.toInt())                                      // gps_duration_riding
            c(f(gpsDistKm, 3))                                         // gps_distance
            c(f(g.latitude, 7)); c(f(g.longitude, 7))                  // gps_lat, gps_lon
            c(f(if (g.hasSpeed()) g.speed * 3.6f else 0f, 2))          // gps_speed
            c(f(if (gd > 0) gpsDistKm / gd * 3600 else 0.0, 2))        // gps_speed_avg
            c(f(if (gpsAndando > 0) gpsDistKm / gpsAndando * 3600 else 0.0, 2)) // gps_speed_avg_riding
            c(f(gpsMax, 2))                                            // gps_speed_max
            c(if (g.hasAltitude()) f(g.altitude, 1) else null)         // gps_alt
            c(if (g.hasBearing()) Math.round(g.bearing) else null)     // gps_bearing
            c(if (g.hasAccuracy()) Math.round(g.accuracy) else null)   // gps_acc
        } else repeat(13) { c(null) }
        c(l.batimentos.value.agora(agora))                             // hr (sensor do Garmin, pelo C3)
        c(extras.removeFirstOrNull())                                  // extra (uma informacao por linha, como o EUC World)
        // ---- nossas ----
        c(if (r.pwm >= 0) r.pwm else null)                             // PWM
        c(if (c3) 1 else 0)                                            // c3
        c(if (c3) e.pisca else null)                                   // pisca
        c(if (c3) (if (e.freio) 1 else 0) else null)                   // freio
        c(ctl.radar)                                                   // radar (0 nenhum, 1 configurado/longe, 2 conectado, 3 pareando)
        c(carros.size)                                                 // radar_n
        val p = carros.firstOrNull()
        c(p?.dist); c(p?.vel); c(p?.let { it.vel + Math.round(v) })    // radar_dist, radar_vel, radar_vel_abs
        c(carros.joinToString(";") { "${it.id}:${it.dist}:${it.vel}" }) // radar_veiculos
        c(if (ctl.radarBat >= 0) ctl.radarBat else null)               // radar_bat
        c(if (ctl.bateria >= 0) ctl.bateria else null)                 // ctrl_bat
        c(evs.joinToString(" / "))                                     // evento
        // (a primeira chamada de c() nao poe virgula: a linha comeca no datetime)

        try {
            w.write(sb.toString()); w.newLine()
            if (++linhasDesdeFlush >= 10) { w.flush(); txt?.flush(); linhasDesdeFlush = 0 }
        } catch (ex: Exception) { Log.w(TAG, "escrever: $ex") }
        val st = estado.value
        estado.value = st.copy(linhas = st.linhas + 1, km = distKm.toFloat(), gps = g != null && agora - g.time < 5_000)
    }
}
