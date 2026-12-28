package systems.leandro.s16

// Conexao BLE com o C3 que fica dentro da roda.
//
// O C3 e um "clone" da roda: tem o mesmo servico FFE0 e a mesma caracteristica FFE1.
// Os apps (EUC World etc.) conversam por ali com a roda; o nosso app usa o mesmo caminho,
// mas com quadros marcados que o C3 executa e NAO repassa para a roda:
//
//   app -> C3:  AA 55 01 [cmd] [arg] 00 ... 00 EE 53 31 36          (20 bytes)
//   C3 -> app:  AA 55 02 [luz] [pisca] [freio] [freioAuto] [teste433] [botao] [seq]
//               [radioOk] [apps] [ledModo] [ledBrilho] [ledCor] [ledFlags] EE 53 31 36
//               AA 55 03 ... estado do som;  AA 55 04 [ctrl] [bateria] [radar] [controles] ... controle BLE
//               AA 55 0B [bpm] ... batimentos que o painel do Garmin mandou (0 = sem sensor)
//   terminal:   app -> C3  AA 55 05 [n] [ate 12 bytes de texto] ... EE 53 31 36   (n = FF: fecha)
//               C3 -> app  AA 55 06 [n] [ate 12 bytes de texto] ... EE 53 31 36   (o Serial do C3)
//
// O primeiro comando e um HELLO com arg 1 ("sou o app"); a partir dai o C3 manda o estado
// sempre que algo muda e a cada 2 s.
//
// Detalhe do Android: se o EUC World ja estiver conectado no C3, o nosso app usa a MESMA
// conexao (o Android compartilha). Por isso o app nunca desliga as notificacoes da FFE1:
// isso cortaria os dados da roda para o EUC World.

import android.annotation.SuppressLint
import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothGatt
import android.bluetooth.BluetoothGattCallback
import android.bluetooth.BluetoothGattCharacteristic
import android.bluetooth.BluetoothGattDescriptor
import android.bluetooth.BluetoothManager
import android.bluetooth.BluetoothProfile
import android.bluetooth.BluetoothStatusCodes
import android.bluetooth.le.ScanCallback
import android.bluetooth.le.ScanResult
import android.bluetooth.le.ScanSettings
import android.content.Context
import android.media.AudioManager
import android.media.ToneGenerator
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.util.Log
import kotlinx.coroutines.flow.MutableStateFlow
import java.util.UUID

/** O que o C3 informa (bytes 3..15 do quadro de estado). */
data class EstadoC3(
    val recebido: Boolean = false,      // ja chegou pelo menos um quadro de estado
    val luzBase: Int = 0,               // lanternas paradas: 0 apagadas, 1 laranja, 2 vermelhas, 3 piscando
    val pisca: Int = 0,                 // 0 nenhum, 1 esquerda, 2 direita
    val freio: Boolean = false,         // luz de freio acesa agora
    val freioAuto: Boolean = false,     // freio automatico pela desaceleracao da roda
    val teste433: Boolean = false,      // rajadas de teste do 433 ligadas
    val evBotao: Int = 0,               // ultimo botao do controle 433
    val evSeq: Int = 0,                 // contador de apertos (muda a cada botao)
    val radioOk: Boolean = false,       // transmissor 433 funcionando
    val apps: Int = 0,                  // conexoes de apps no C3 (sem contar o display)
    val ledModo: Int = 4,               // fitas: 0 apagadas, 1 fixa, 2 respira, 3 arco-iris, 4 auto, 5 tracejado
    val ledBrilho: Int = 40,            // 0..80 (%)
    val ledCor: Int = 6,                // indice da paleta (255 = cor fora da paleta)
    val ledPiscas: Boolean = true,      // piscas aparecem nas fitas
    val ledFreio: Boolean = true,       // freio aparece nas fitas
    val ledTracArco: Boolean = false,   // tracejado: blocos arco-iris (senao na cor escolhida)
    val ledAutoTrac: Boolean = true,    // automatico andando: tracejado (senao arco-iris)
    val quando: Long = 0,               // hora em que chegou (ms)
) {
    /** byte de flags das fitas, para mandar mudando so um bit */
    val ledFlags: Int get() = (if (ledPiscas) 1 else 0) or (if (ledFreio) 2 else 0) or
        (if (ledTracArco) 4 else 0) or (if (ledAutoTrac) 8 else 0)
}

/** Um veiculo atras, visto pelo radar (quadro AA 55 08 do C3). vel = velocidade de APROXIMACAO. */
data class VeiculoRadar(val id: Int, val dist: Int, val vel: Int) {
    /** segundos para chegar em voce (null = nao esta se aproximando) */
    val segundos: Float? get() = if (vel >= 5) dist / (vel / 3.6f) else null
}

/** Controle BLE de dedo (quadro AA 55 04 do C3). */
data class ControleC3(
    val recebido: Boolean = false,
    val estado: Int = 0,                // 0 nenhum configurado, 1 configurado e desligado, 2 conectado, 3 pareando
    val bateria: Int = -1,              // % (-1 = sem leitura)
    val radar: Int = 0,                 // radar Varia: mesmos codigos do estado acima
    val lembrados: Int = 0,             // controles guardados no C3
    val radarBat: Int = -1,             // % (-1 = sem leitura)
    val farol: Int = -1,                // ultimo farol pedido por qualquer lado: 0 liga, 1 desliga, 2 auto (-1 = nao sabe)
)

/** Dados da roda, tirados dos mesmos quadros que o EUC World recebe (repassados pelo C3). */
data class DadosRoda(
    val tensao: Float = 0f,             // V
    val velocidade: Float = 0f,         // km/h
    val corrente: Float = 0f,           // A (negativa = regenerando)
    val temperatura: Float = 0f,        // graus C (placa)
    val tripKm: Float = 0f,             // km desde que ligou
    val maxima: Float = 0f,             // km/h maxima da viagem
    val pwm: Int = -1,                  // % de uso do motor
    val limite: Float = 0f,             // km/h (alarme de velocidade da roda)
    val soc: Float = -1f,               // % da bateria pelo BMS (-1 = nao chegou)
    val quando: Long = 0,               // hora do ultimo quadro A9 (ms)
    val totalKm: Float = 0f,            // hodometro da roda (km)
    val tempMotor: Float = -100f,       // graus C (-100 = nao chegou)
    val ventoinha: Int = -1,            // 0/1 (-1 = nao chegou)
    val tempBat: Float = -100f,         // graus C: maior entre os packs (sem o sensor com defeito), -100 = nao chegou
    val nome: String = "",              // nome da roda (ex.: KS-S16P-0254)
) {
    /** % da bateria: o do BMS quando chega; senao uma estimativa pela tensao (20 celulas, 3,3 a 4,2 V). */
    val bateria: Int get() =
        if (soc >= 0) soc.toInt() else ((tensao / 20f - 3.3f) / 0.9f * 100f).coerceIn(0f, 100f).toInt()
    val bateriaPeloBms: Boolean get() = soc >= 0
}

/** Batimentos do sensor pareado no Garmin, repassados pelo C3 (quadro AA 55 0B). */
data class Batimentos(val bpm: Int = 0, val quando: Long = 0) {
    /** bpm se a leitura e recente (o Garmin repete a cada 3 s); null = sem sensor ou parou de chegar */
    fun agora(ms: Long): Int? = if (bpm > 0 && ms - quando < 10_000) bpm else null
}

enum class Conexao { DESCONECTADO, PROCURANDO, CONECTANDO, CONECTADO, DEMO }   // DEMO = sem C3, so para ver as telas

data class Achado(val nome: String, val mac: String, val rssi: Int)

/** Comandos do canal (iguais ao enum do ponte_c3.ino). */
object Cmd {
    const val HELLO = 1
    const val PISCA = 2
    const val LUZBASE = 3
    const val BUZEXT = 4
    const val FREIOAUTO = 5
    const val FREIOTESTE = 6
    const val TESTE433 = 7
    const val LED_MODO = 8
    const val LED_BRILHO = 9
    const val LED_COR = 10
    const val LED_FLAGS = 11
    const val SOM = 12           // 1 liga / 0 desliga o som do C3
    const val SOM_MOTOR = 13     // 0 VESS, 1 Harley, 2 A Maquina, 3 V8
    const val SOM_VOL = 14       // 0..100
    const val SOM_BUZ = 15       // 0x80 | indice = aperta, 0 = solta
    const val SOM_PNEU = 16      // pneu cantando 1/0
}

/** Estado do som que o C3 manda (quadro AA 55 03). */
data class SomC3(
    val recebido: Boolean = false,
    val ligado: Boolean = false,
    val motor: Int = 0,
    val volume: Int = 70,
    val pneu: Boolean = true,
    val tocando: Boolean = false,
    val cpu: Int = 0,
)
val MOTORES_C3 = listOf("Elétrico VESS", "Harley estúdio", "A Máquina", "V8 americano")
/** Buzinas do C3 na tela: (nome, indice no C3). O "Carro antigo" (1) saiu para dar lugar ao cachorro (8). */
val BUZINAS_C3 = listOf("Ahooga" to 0, "Cachorro brabo" to 8, "Mustang" to 2, "Mega" to 3,
    "Trem" to 4, "Fon-fon" to 5, "Bicicleta" to 6, "Fon-fon 2 tons" to 7)

/** MAC da roda de verdade: aparece na busca quando o C3 nao esta conectado nela. */
const val MAC_RODA = "C5:39:32:38:4C:4B"

@SuppressLint("MissingPermission")   // as permissoes sao pedidas na PainelActivity antes de usar
class C3Link private constructor(private val ctx: Context) {

    companion object {
        private const val TAG = "C3Link"
        private val SERVICO: UUID = UUID.fromString("0000ffe0-0000-1000-8000-00805f9b34fb")
        private val CARAC: UUID = UUID.fromString("0000ffe1-0000-1000-8000-00805f9b34fb")
        private val CCCD: UUID = UUID.fromString("00002902-0000-1000-8000-00805f9b34fb")
        private val MARCA = byteArrayOf(0xEE.toByte(), 0x53, 0x31, 0x36)
        /** Preferencia: o usuario quer ficar conectado (o servico reconecta se for recriado). */
        const val PREF_QUER = "quer_conexao"

        // Uma conexao so para o app inteiro (sobrevive a girar a tela)
        @Volatile private var unico: C3Link? = null
        fun obter(ctx: Context): C3Link =
            unico ?: synchronized(this) { unico ?: C3Link(ctx.applicationContext).also { unico = it } }
    }

    val estado = MutableStateFlow(EstadoC3())
    val som = MutableStateFlow(SomC3())
    val controle = MutableStateFlow(ControleC3())
    /** batimentos do sensor pareado no Garmin (o painel manda ao C3, que repassa) */
    val batimentos = MutableStateFlow(Batimentos())
    /** veiculos atras (mais perto primeiro) e quando chegou o ultimo quadro do radar */
    val radar = MutableStateFlow<List<VeiculoRadar>>(emptyList())
    val radarTotal = MutableStateFlow(0)
    private val avisados = mutableSetOf<Int>()
    private var bip: ToneGenerator? = null
    /** Terminal do C3: as linhas que ele escreveu no Serial desde que o terminal abriu. */
    val terminal = MutableStateFlow<List<String>>(emptyList())
    val terminalAberto = MutableStateFlow(false)
    /** O gravador de passeio quer o terminal aberto no C3 (mesmo com a janela fechada). */
    @Volatile var terminalGravando = false
        private set
    private val termParcial = StringBuilder()
    val roda = MutableStateFlow(DadosRoda())
    private val socPack = floatArrayOf(-1f, -1f)
    private val tempPack = floatArrayOf(-100f, -100f)
    val conexao = MutableStateFlow(Conexao.DESCONECTADO)
    /** Conectado direto na roda (sem C3): chegam dados da roda, mas o C3 nunca respondeu. */
    val direto = MutableStateFlow(false)
    private var quandoPronto = 0L
    val achados = MutableStateFlow<List<Achado>>(emptyList())

    private val adaptador: BluetoothAdapter? =
        (ctx.getSystemService(Context.BLUETOOTH_SERVICE) as BluetoothManager).adapter
    private val main = Handler(Looper.getMainLooper())
    private fun prefs() = ctx.getSharedPreferences("s16", Context.MODE_PRIVATE)

    // tudo abaixo so e mexido na thread principal (os callbacks do Bluetooth fazem main.post)
    private var gatt: BluetoothGatt? = null
    private var carac: BluetoothGattCharacteristic? = null
    private val fila = ArrayDeque<ByteArray>()
    private var ocupado = false
    private var tokenEscrita = 0
    private var querConectado = false
    /** true depois de um conectar/reconectar, ate o "Desconectar". */
    val querendoConexao: Boolean get() = querConectado
    private var macAtual: String? = null

    // ---------------- busca ----------------
    private val scanCb = object : ScanCallback() {
        override fun onScanResult(callbackType: Int, r: ScanResult) {
            val nome = r.scanRecord?.deviceName ?: r.device.name ?: return
            val temFfe0 = r.scanRecord?.serviceUuids?.any { it.uuid == SERVICO } == true
            if (!nome.startsWith("KS") && !temFfe0) return
            val mac = r.device.address
            val lista = achados.value.filter { it.mac != mac } + Achado(nome, mac, r.rssi)
            achados.value = lista.sortedByDescending { it.rssi }
        }
    }

    fun procurar() {
        val sc = adaptador?.bluetoothLeScanner ?: return
        if (conexao.value == Conexao.DEMO) sairDemo()
        if (conexao.value == Conexao.CONECTADO || conexao.value == Conexao.CONECTANDO) desconectar()
        achados.value = emptyList()
        conexao.value = Conexao.PROCURANDO
        val cfg = ScanSettings.Builder().setScanMode(ScanSettings.SCAN_MODE_LOW_LATENCY).build()
        try { sc.startScan(null, cfg, scanCb) } catch (e: Exception) { Log.w(TAG, "startScan: $e") }
        main.postDelayed({ pararBusca() }, 10_000)
    }

    fun pararBusca() {
        try { adaptador?.bluetoothLeScanner?.stopScan(scanCb) } catch (_: Exception) {}
        if (conexao.value == Conexao.PROCURANDO) conexao.value = Conexao.DESCONECTADO
    }

    // ---------------- conexao ----------------
    /** Conecta pedido pelo usuario: tambem liga o servico (notificacao + conexao com a tela apagada). */
    fun conectar(mac: String) {
        prefs().edit().putBoolean(PREF_QUER, true).apply()
        ConexaoService.iniciar(ctx)
        reconectar(mac)
    }

    /** Conecta sem mexer no servico (usado nas novas tentativas e pelo proprio servico).
     *  pendente = true: em vez de tentar por 30 s e desistir, deixa um pedido de conexao com o Android, que
     *  conecta sozinho assim que o C3 aparecer (roda religada), mesmo com a tela apagada. */
    fun reconectar(mac: String, pendente: Boolean = false) {
        querConectado = true                                     // ja marca (o servico consulta isto)
        macAtual = mac
        main.post {
            if (conexao.value == Conexao.DEMO) sairDemo()
            pararBusca()
            achados.value = emptyList()
            macAtual = mac
            querConectado = true
            val dev: BluetoothDevice = adaptador?.getRemoteDevice(mac) ?: return@post
            gatt?.close()
            carac = null
            conexao.value = Conexao.CONECTANDO
            gatt = dev.connectGatt(ctx, pendente, gattCb, BluetoothDevice.TRANSPORT_LE)
        }
    }

    fun desconectar() {
        querConectado = false
        prefs().edit().putBoolean(PREF_QUER, false).apply()
        if (!Som.ligado.value) ConexaoService.parar(ctx)        // com o som ligado, o servico continua
        main.post {
            querConectado = false
            gatt?.disconnect()
            gatt?.close()
            gatt = null
            carac = null
            fila.clear()
            ocupado = false
            direto.value = false
            conexao.value = Conexao.DESCONECTADO
        }
    }

    private val gattCb = object : BluetoothGattCallback() {
        override fun onConnectionStateChange(g: BluetoothGatt, status: Int, novo: Int) {
            main.post {
                if (g != gatt) return@post                       // conexao antiga
                if (novo == BluetoothProfile.STATE_CONNECTED) {
                    Log.i(TAG, "conectado, procurando servicos")
                    g.discoverServices()
                } else if (novo == BluetoothProfile.STATE_DISCONNECTED) {
                    Log.i(TAG, "desconectado (status $status)")
                    g.close()
                    gatt = null
                    carac = null
                    fila.clear()
                    ocupado = false
                    direto.value = false
                    conexao.value = Conexao.DESCONECTADO
                    if (querConectado) {                         // roda desligou? tenta de novo
                        main.postDelayed({
                            if (querConectado && gatt == null) macAtual?.let { reconectar(it, pendente = true) }
                        }, 3_000)
                    }
                }
            }
        }

        override fun onServicesDiscovered(g: BluetoothGatt, status: Int) {
            main.post {
                if (g != gatt) return@post
                val c = g.getService(SERVICO)?.getCharacteristic(CARAC)
                if (c == null) {
                    Log.w(TAG, "FFE1 nao encontrada: isto nao e o C3?")
                    g.disconnect()
                    return@post
                }
                carac = c
                g.setCharacteristicNotification(c, true)
                val d = c.getDescriptor(CCCD)
                if (d == null) aposAssinar() else escreverCccd(g, d)
            }
        }

        override fun onDescriptorWrite(g: BluetoothGatt, d: BluetoothGattDescriptor, status: Int) {
            main.post { if (g == gatt) aposAssinar() }
        }

        override fun onMtuChanged(g: BluetoothGatt, mtu: Int, status: Int) {
            Log.i(TAG, "MTU $mtu")
            main.post { if (g == gatt) pronto() }
        }

        override fun onCharacteristicWrite(g: BluetoothGatt, c: BluetoothGattCharacteristic, status: Int) {
            main.post { ocupado = false; proximo() }
        }

        // Android 13 em diante
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic, value: ByteArray) {
            recebeu(value)
        }

        // Android 12 e anteriores
        @Suppress("OVERRIDE_DEPRECATION", "DEPRECATION")
        override fun onCharacteristicChanged(g: BluetoothGatt, c: BluetoothGattCharacteristic) {
            if (Build.VERSION.SDK_INT < 33) c.value?.let { recebeu(it.copyOf()) }
        }
    }

    @Suppress("DEPRECATION")
    private fun escreverCccd(g: BluetoothGatt, d: BluetoothGattDescriptor) {
        val v = BluetoothGattDescriptor.ENABLE_NOTIFICATION_VALUE
        if (Build.VERSION.SDK_INT >= 33) {
            g.writeDescriptor(d, v)
        } else {
            d.value = v                                          // jeito antigo (ate o Android 12)
            g.writeDescriptor(d)
        }
    }

    // Pede pacotes maiores (os quadros do BMS passam de 20 bytes); depois manda o HELLO.
    // Se o EUC World ja tiver pedido, o Android so confirma o que ja esta valendo.
    private fun aposAssinar() {
        val g = gatt ?: return
        if (conexao.value == Conexao.CONECTADO) return
        if (!g.requestMtu(247)) { pronto(); return }
        main.postDelayed({ pronto() }, 1_500)                    // se a resposta nao vier
    }

    private fun pronto() {
        if (gatt == null || conexao.value == Conexao.CONECTADO) return
        Log.i(TAG, "pronto: mandando HELLO")
        quandoPronto = System.currentTimeMillis()
        direto.value = false
        estado.value = EstadoC3()                                // (o de uma conexao anterior nao vale)
        controle.value = ControleC3()
        radar.value = emptyList()
        conexao.value = Conexao.CONECTADO
        enviar(Cmd.HELLO, 1)                                     // "sou o app": o C3 manda o estado
        if (terminalAberto.value || terminalGravando) terminalEnviar("")   // terminal estava aberto: avisa o C3 de novo
        enviarRoda(0x9B)                                         // pede o nome da roda (como os outros apps):
                                                                 // conectado direto na roda, faz ela comecar a mandar
    }

    // ---------------- envio ----------------
    /** Manda um comando do canal ao C3 (fila: o Android so aceita uma escrita por vez). */
    fun enviar(cmd: Int, arg: Int) {
        if (conexao.value == Conexao.DEMO) { simular(cmd, arg); return }
        val p = ByteArray(20)
        p[0] = 0xAA.toByte(); p[1] = 0x55; p[2] = 0x01
        p[3] = cmd.toByte(); p[4] = arg.toByte()
        for (i in 0..3) p[16 + i] = MARCA[i]
        main.post { fila.addLast(p); proximo() }
    }

    @Suppress("DEPRECATION")
    /**
     * Comando direto para a RODA, no formato da KingSong (o C3 repassa como faz com os apps):
     *   AA 55 [b2] [b3] 00 ... [16]=cmd 14 5A 5A
     */
    fun enviarRoda(cmd: Int, b2: Int = 0, b3: Int = 0) {
        if (conexao.value == Conexao.DEMO) return
        val p = ByteArray(20)
        p[0] = 0xAA.toByte(); p[1] = 0x55
        p[2] = b2.toByte(); p[3] = b3.toByte()
        p[16] = cmd.toByte(); p[17] = 0x14; p[18] = 0x5A; p[19] = 0x5A
        main.post { fila.addLast(p); proximo() }
    }

    private fun proximo() {
        val g = gatt ?: return
        val c = carac ?: return
        if (ocupado) return
        val d = fila.removeFirstOrNull() ?: return
        ocupado = true
        val meu = ++tokenEscrita
        val tipo = if ((c.properties and BluetoothGattCharacteristic.PROPERTY_WRITE_NO_RESPONSE) != 0)
            BluetoothGattCharacteristic.WRITE_TYPE_NO_RESPONSE else BluetoothGattCharacteristic.WRITE_TYPE_DEFAULT
        val ok = if (Build.VERSION.SDK_INT >= 33) {
            g.writeCharacteristic(c, d, tipo) == BluetoothStatusCodes.SUCCESS
        } else {
            c.writeType = tipo                                   // jeito antigo (ate o Android 12)
            c.value = d
            g.writeCharacteristic(c)
        }
        if (!ok) {                                               // ocupado no Android: tenta a fila depois
            Log.w(TAG, "escrita recusada, descartando ${d[3]}")
            ocupado = false
            main.postDelayed({ proximo() }, 100)
            return
        }
        // se o callback de escrita nao vier, nao trava a fila
        main.postDelayed({ if (ocupado && tokenEscrita == meu) { ocupado = false; proximo() } }, 600)
    }

    // ---------------- recepcao ----------------
    private fun recebeu(v: ByteArray) {
        if (v.size < 20 || v[0] != 0xAA.toByte() || v[1] != 0x55.toByte()) return
        var canal = true
        for (i in 0..3) if (v[16 + i] != MARCA[i]) canal = false
        if (!canal) { dadosDaRoda(v); return }
        fun u(i: Int) = v[i].toInt() and 0xFF
        if (v[2] == 0x03.toByte()) {                             // estado do som do C3
            som.value = SomC3(true, u(3) != 0, u(4), u(5), u(6) != 0, u(7) != 0, u(8))
            return
        }
        if (v[2] == 0x08.toByte()) {                             // veiculos do radar (com id)
            val n = u(3)
            val lista = (0 until minOf(n, 4)).map { VeiculoRadar(u(4 + it * 3), u(5 + it * 3), u(6 + it * 3)) }
            main.post { radar.value = lista; radarTotal.value = n; radarAviso(lista) }
            return
        }
        if (v[2] == 0x04.toByte()) {                             // controle BLE de dedo
            controle.value = ControleC3(true, u(3), if (u(4) == 255) -1 else u(4), u(5), u(6), if (u(7) == 255) -1 else u(7),
                if (u(8) in 1..3) u(8) - 1 else -1)
            return
        }
        if (v[2] == 0x0B.toByte()) {                             // batimentos do Garmin
            batimentos.value = Batimentos(u(3), System.currentTimeMillis())
            return
        }
        if (v[2] == 0x06.toByte()) {                             // texto do terminal
            val n = u(3).coerceAtMost(12)
            val txt = String(v, 4, n, Charsets.ISO_8859_1)
            main.post { terminalRecebe(txt) }
            return
        }
        if (v[2] != 0x02.toByte()) return
        if (direto.value) direto.value = false                   // o C3 respondeu, afinal
        estado.value = EstadoC3(
            recebido = true,
            luzBase = u(3), pisca = u(4), freio = u(5) != 0, freioAuto = u(6) != 0,
            teste433 = u(7) != 0, evBotao = u(8), evSeq = u(9), radioOk = u(10) != 0, apps = u(11),
            ledModo = u(12), ledBrilho = u(13), ledCor = u(14),
            ledPiscas = (u(15) and 1) != 0, ledFreio = (u(15) and 2) != 0,
            ledTracArco = (u(15) and 4) != 0, ledAutoTrac = (u(15) and 8) != 0,
            quando = System.currentTimeMillis(),
        )
    }

    // Quadros da KingSong (mesma leitura do display, ks_s16_ponte_v5_midia.ino: parseFrame)
    private fun dadosDaRoda(d: ByteArray) {
        fun u8(i: Int) = d[i].toInt() and 0xFF
        fun u16(i: Int) = u8(i) or (u8(i + 1) shl 8)
        fun s16(i: Int) = u16(i).toShort().toInt()
        fun u32r(i: Int) = (u16(i).toLong() shl 16) or u16(i + 2).toLong()
        val r = roda.value
        // dados da roda chegando e o C3 calado: estamos conectados direto na roda
        if (!direto.value && conexao.value == Conexao.CONECTADO && !estado.value.recebido &&
            System.currentTimeMillis() - quandoPronto > 2_500) {
            Log.i(TAG, "sem resposta do C3, mas a roda manda dados: conexao direta")
            direto.value = true
        }
        when (u8(16)) {
            0xA9 -> roda.value = r.copy(
                tensao = u16(2) / 100f, velocidade = u16(4) / 100f,
                totalKm = u32r(6) / 1000f,
                corrente = s16(10) / 100f, temperatura = u16(12) / 100f,
                quando = System.currentTimeMillis(),
            )
            0xB9 -> roda.value = r.copy(tripKm = u32r(2) / 1000f, maxima = u16(8) / 100f,
                ventoinha = u8(12), tempMotor = u16(14) / 100f)
            0xBB -> {                                                   // resposta do 9B: nome da roda
                val nome = StringBuilder()
                for (i in 2 until 16) { val c = u8(i); if (c == 0) break; if (c in 32..126) nome.append(c.toChar()) }
                if (nome.isNotEmpty()) roda.value = r.copy(nome = nome.toString())
            }
            0xF6 -> roda.value = r.copy(limite = u16(2) / 100f)
            0xF5 -> roda.value = r.copy(pwm = u8(15))
            0xF1, 0xF2 -> if (d.size > 20 && u8(17) == 0xD0) {          // BMS de cada pacote
                val n = u8(21).coerceAtMost(24)
                val base = 22 + 2 * n
                if (d.size < base + 1) return
                val nt = u8(base).coerceAtMost(8)
                val depois = base + 1 + 2 * nt
                if (d.size < depois + 6) return
                val k = if (u8(16) == 0xF1) 0 else 1
                socPack[k] = u16(depois + 4) / 10f
                tempPack[k] = tempConfiavel((0 until nt).map { u16(base + 1 + 2 * it) }.filter { it != 0 }.map { (it - 2731) / 10f })
                val validos = socPack.filter { it >= 0 }
                val tb = tempPack.filter { it > -100f }.maxOrNull() ?: -100f
                roda.value = r.copy(soc = if (validos.isNotEmpty()) validos.average().toFloat() else r.soc, tempBat = tb)
            }
        }
    }

    // Temperatura de um pack: a maior entre os sensores, descartando o que estiver mais de 8 C acima da
    // mediana (o T1 do pack 2 da S16 ja ficou parado em ~46 C; mesma regra do display)
    private fun tempConfiavel(t: List<Float>): Float {
        val v = t.filter { it > -30f && it < 100f }
        if (v.isEmpty()) return -100f
        val s = v.sorted()
        val med = if (s.size % 2 == 1) s[s.size / 2] else (s[s.size / 2 - 1] + s[s.size / 2]) / 2
        return v.filter { s.size < 3 || it <= med + 8f }.maxOrNull() ?: -100f
    }

    // ---------------- bipe do radar ----------------
    // Um bipe no celular (sai no comunicador do capacete) quando um veiculo fica a menos de X segundos
    // de chegar em voce (distancia / velocidade de aproximacao). Uma vez por veiculo; 2 bipes se vier rapido.
    object RadarPrefs {
        const val PREF_BIPE = "radar_bipe"          // liga/desliga
        const val PREF_BIPE_S = "radar_bipe_s"      // segundos (padrao 5)
        const val PREF_BIPE_VOL = "radar_bipe_vol"  // volume 10..100 (padrao 60)
    }

    private fun radarAviso(lista: List<VeiculoRadar>) {
        avisados.retainAll(lista.map { it.id }.toSet())          // quem passou pode avisar de novo depois
        val p = prefs()
        if (!p.getBoolean(RadarPrefs.PREF_BIPE, true)) return
        val limite = p.getInt(RadarPrefs.PREF_BIPE_S, 5)
        val novo = lista.firstOrNull { v -> v.id !in avisados && (v.segundos ?: 99f) <= limite } ?: return
        lista.filter { (it.segundos ?: 99f) <= limite }.forEach { avisados += it.id }
        bipe(if (novo.vel >= 40) 2 else 1)
    }

    /** toca o bipe (1 = um, 2 = dois, para veiculo rapido). Publico para o botao "testar". */
    fun bipe(quantos: Int = 1) {
        try {
            val vol = prefs().getInt(RadarPrefs.PREF_BIPE_VOL, 60).coerceIn(10, 100)
            bip?.release()
            bip = ToneGenerator(AudioManager.STREAM_MUSIC, vol)
            bip?.startTone(if (quantos >= 2) ToneGenerator.TONE_PROP_BEEP2 else ToneGenerator.TONE_PROP_BEEP, 400)
        } catch (e: Exception) { Log.w("C3Link", "bipe: ${e.message}") }
    }

    // 3 bipes seguidos (aviso da economia de energia, Passeio.kt). Gerador separado: nao corta o bipe do radar.
    private var bipAviso: ToneGenerator? = null
    private val tocaAviso = Runnable {
        try { bipAviso?.startTone(ToneGenerator.TONE_PROP_BEEP, 200) } catch (e: Exception) { Log.w("C3Link", "aviso: ${e.message}") }
    }
    private val soltaAviso = Runnable { bipAviso?.release(); bipAviso = null }

    fun bipesAviso() {
        main.post {
            main.removeCallbacks(tocaAviso); main.removeCallbacks(soltaAviso)
            soltaAviso.run()
            try {
                val vol = prefs().getInt(RadarPrefs.PREF_BIPE_VOL, 60).coerceIn(10, 100)
                bipAviso = ToneGenerator(AudioManager.STREAM_MUSIC, vol)
                for (i in 0L..2L) main.postDelayed(tocaAviso, i * 450)
                main.postDelayed(soltaAviso, 1_800)
            } catch (e: Exception) { Log.w("C3Link", "aviso: ${e.message}") }
        }
    }

    fun bipesAvisoPara() {
        main.post { main.removeCallbacks(tocaAviso); main.removeCallbacks(soltaAviso); soltaAviso.run() }
    }

    // ---------------- terminal ----------------
    /** Abre o terminal: o C3 passa a mandar o que escreve no Serial para este app. */
    fun terminalAbrir() {
        terminalAberto.value = true
        terminalEnviar("")                                       // so avisa o C3 (linha vazia nao faz nada la)
    }

    fun terminalFechar() {
        terminalAberto.value = false
        if (terminalGravando) return                             // o gravador de passeio continua ouvindo
        if (conexao.value != Conexao.CONECTADO) return
        val p = ByteArray(20)
        p[0] = 0xAA.toByte(); p[1] = 0x55; p[2] = 0x05; p[3] = 0xFF.toByte()
        for (i in 0..3) p[16 + i] = MARCA[i]
        main.post { fila.addLast(p); proximo() }
    }

    /** Gravador de passeio: mantem (ou nao) o terminal do C3 aberto para guardar o que ele escreve. */
    fun terminalGravar(sim: Boolean) {
        if (sim == terminalGravando) return
        terminalGravando = sim
        if (sim) { if (conexao.value == Conexao.CONECTADO) terminalEnviar("") }
        else if (!terminalAberto.value) terminalFechar()
    }

    /** Manda uma linha como se fosse digitada no Serial do C3 (em pedacos de 12 bytes). */
    fun terminalEnviar(linha: String) {
        if (linha.isNotEmpty()) main.post { terminalRecebe("> $linha\n") }
        if (conexao.value == Conexao.DEMO) {
            if (linha.isNotEmpty()) main.post { terminalRecebe("(demonstração: nada vai para o C3)\n") }
            return
        }
        if (conexao.value != Conexao.CONECTADO) {                // desconectado: nao acumula na fila
            if (linha.isNotEmpty()) main.post { terminalRecebe("(desconectado: não foi para o C3)\n") }
            return
        }
        val b = (linha + "\n").toByteArray(Charsets.ISO_8859_1)
        var i = 0
        while (i < b.size) {
            val n = minOf(12, b.size - i)
            val p = ByteArray(20)
            p[0] = 0xAA.toByte(); p[1] = 0x55; p[2] = 0x05; p[3] = n.toByte()
            System.arraycopy(b, i, p, 4, n)
            for (k in 0..3) p[16 + k] = MARCA[k]
            main.post { fila.addLast(p); proximo() }
            i += n
        }
    }

    fun terminalLimpar() { terminal.value = emptyList() }

    private fun terminalRecebe(txt: String) {
        val novas = mutableListOf<String>()
        for (c in txt) {
            when (c) {
                '\r' -> {}
                '\n' -> { novas += termParcial.toString(); termParcial.clear() }
                else -> termParcial.append(c)
            }
        }
        if (novas.isNotEmpty()) {
            terminal.value = (terminal.value + novas).takeLast(3000)
            novas.forEach { Passeio.linhaTerminal(it) }          // vai junto para o arquivo do passeio
        }
    }

    // ---------------- demonstracao (sem C3) ----------------
    /** Finge um C3 conectado: os comandos mudam um estado local, como o C3 faria. */
    fun entrarDemo() {
        if (!Som.ligado.value) ConexaoService.parar(ctx)
        main.post {
            pararBusca()
            querConectado = false
            gatt?.disconnect(); gatt?.close(); gatt = null; carac = null
            fila.clear(); ocupado = false
            estado.value = EstadoC3(recebido = true, radioOk = true, apps = 1, quando = System.currentTimeMillis())
            som.value = SomC3(recebido = true)
            controle.value = ControleC3(true, 2, 87, 0, 1)
            conexao.value = Conexao.DEMO
            main.post(demoRoda)
        }
    }

    // roda de mentirinha andando, so para ver a tela de dados
    private val demoRoda = object : Runnable {
        override fun run() {
            if (conexao.value != Conexao.DEMO) return
            val t = System.currentTimeMillis() / 1000.0
            val vel = (18 + 12 * Math.sin(t / 4)).toFloat()
            val r = roda.value
            roda.value = r.copy(
                tensao = 79.4f, velocidade = vel, corrente = (6 + 10 * Math.cos(t / 4)).toFloat(),
                temperatura = 38.5f, tripKm = 12.3f + (t % 1000).toFloat() / 200f,
                maxima = maxOf(r.maxima, vel), pwm = (vel * 1.4f).toInt(), limite = 45f, soc = 78f,
                quando = System.currentTimeMillis(),
            )
            main.postDelayed(this, 200)
        }
    }

    fun sairDemo() {
        if (conexao.value != Conexao.DEMO) return
        estado.value = EstadoC3()
        som.value = SomC3()
        controle.value = ControleC3()
        radar.value = emptyList()
        roda.value = DadosRoda()
        conexao.value = Conexao.DESCONECTADO
    }

    private fun simular(cmd: Int, arg: Int) {
        val s = som.value
        when (cmd) {
            Cmd.SOM -> { som.value = s.copy(ligado = arg != 0); return }
            Cmd.SOM_MOTOR -> { som.value = s.copy(motor = arg); return }
            Cmd.SOM_VOL -> { som.value = s.copy(volume = arg); return }
            Cmd.SOM_PNEU -> { som.value = s.copy(pneu = arg != 0); return }
        }
        val e = estado.value
        estado.value = when (cmd) {
            Cmd.PISCA -> e.copy(pisca = if (e.pisca == arg) 0 else arg)
            Cmd.LUZBASE -> e.copy(luzBase = arg)
            Cmd.FREIOAUTO -> e.copy(freioAuto = arg != 0)
            Cmd.FREIOTESTE -> {
                main.postDelayed({ if (conexao.value == Conexao.DEMO) estado.value = estado.value.copy(freio = false) }, 2_500)
                e.copy(freio = true)
            }
            Cmd.LED_MODO -> e.copy(ledModo = arg)
            Cmd.LED_BRILHO -> e.copy(ledBrilho = arg.coerceAtMost(80))
            Cmd.LED_COR -> e.copy(ledCor = arg, ledModo = if (e.ledModo == 0) 1 else e.ledModo)
            Cmd.LED_FLAGS -> e.copy(ledPiscas = (arg and 1) != 0, ledFreio = (arg and 2) != 0,
                ledTracArco = (arg and 4) != 0, ledAutoTrac = (arg and 8) != 0)
            else -> e                                            // buzina etc.: nada para mostrar
        }.copy(quando = System.currentTimeMillis())
    }

    // Se o estado parar de chegar (C3 reiniciou e esqueceu o app), manda o HELLO de novo
    private val vigia = object : Runnable {
        override fun run() {
            if (conexao.value == Conexao.CONECTADO && !direto.value &&
                System.currentTimeMillis() - estado.value.quando > 5_000) {
                enviar(Cmd.HELLO, 1)
                if (terminalAberto.value || terminalGravando) terminalEnviar("")   // o C3 reiniciou: reabre o terminal
            }
            main.postDelayed(this, 3_000)
        }
    }

    init { main.postDelayed(vigia, 3_000) }
}
