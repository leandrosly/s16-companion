package systems.leandro.s16

// Telas do app (Jetpack Compose): barra com a conexao no topo e as paginas embaixo, que trocam tocando
// nos botoes ou arrastando para o lado:
//   com o C3:              Roda, Piscas, Fitas, Buzina, Sons
//   (no menu do Bluetooth, com o C3: "Controle BLE" e "Terminal do C3", em janelas por cima)
//   (no botao de lista ao lado, sempre: "Passeios gravados" e o "Terminal do C3", mesmo desconectado)
//   direto na roda:        Roda, Sons
//   sem conexao:           Sons (com a simulacao de velocidade)

import androidx.compose.animation.core.RepeatMode
import androidx.compose.animation.core.animateFloat
import androidx.compose.animation.core.infiniteRepeatable
import androidx.compose.animation.core.rememberInfiniteTransition
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.pager.HorizontalPager
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.text.KeyboardActions
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.TextButton
import androidx.compose.runtime.DisposableEffect
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.window.DialogProperties
import android.content.ContentUris
import android.content.ContentValues
import android.net.Uri
import android.content.Context
import android.content.Intent
import android.os.Build
import android.os.Environment
import android.provider.MediaStore
import android.widget.Toast
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import androidx.compose.foundation.pager.rememberPagerState
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.safeDrawingPadding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.DropdownMenu
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Slider
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.draw.clip
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Dialog
import kotlinx.coroutines.launch
import kotlin.math.roundToInt

// ---------------- cores ----------------
private val Laranja = Color(0xFFF2A23A)
private val Fundo = Color(0xFF14171B)
private val Painel = Color(0xFF1D2126)
private val Texto = Color(0xFFE5E8EC)
private val Apagado = Color(0xFF8D97A3)
private val Vermelho = Color(0xFFFF5B4B)

private val esquema = darkColorScheme(
    primary = Laranja, onPrimary = Color(0xFF1B1200),
    secondary = Color(0xFF4FC3CC),
    background = Fundo, onBackground = Texto,
    surface = Painel, onSurface = Texto,
)

// mesma paleta do C3 (LED_PAL no ponte_c3.ino), na mesma ordem
private val PALETA = listOf(
    Color(255, 0, 0), Color(255, 90, 0), Color(255, 200, 0), Color(0, 255, 0),
    Color(0, 255, 200), Color(0, 0, 255), Color(0x4E, 0, 0x8F), Color(200, 200, 200),
)
private val NOMES_COR = listOf("vermelho", "laranja", "amarelo", "verde", "ciano", "azul", "violeta", "branco")
// botoes das fitas em 2 linhas de 3: (nome, modo no C3). O tracejado (5) fica no meio da 2a linha.
private val MODOS_FITA = listOf("Apagadas" to 0, "Cor fixa" to 1, "Respirando" to 2,
    "Arco-íris" to 3, "Tracejado" to 5, "Automático" to 4)
private val LUZES = listOf("Apagadas", "Laranja", "Vermelhas", "Piscando")

// buzina externa: mesmos codigos do display (BX_CMD)
private val BUZINA = listOf(
    "Volume −" to 0xCC, "Volume +" to 0x99,
    "◀ Som" to 0x66, "Som ▶" to 0xFF,
    "Alarme liga" to 0x55, "Alarme desliga" to 0x33,
)

// ---------------- estrutura ----------------
@Composable
fun App(
    link: C3Link,
    macSalvo: String?,
    temPermissao: Boolean,
    btLigado: Boolean,
    pedirPermissao: () -> Unit,
    salvarMac: (String) -> Unit,
) {
    MaterialTheme(colorScheme = esquema) {
        Surface(Modifier.fillMaxSize(), color = Fundo) {
            Column(
                Modifier.fillMaxSize().safeDrawingPadding().padding(horizontal = 16.dp, vertical = 12.dp),
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                if (!temPermissao || !btLigado) Text("S16 Companion", fontSize = 22.sp, fontWeight = FontWeight.Bold, color = Texto)
                when {
                    !temPermissao -> Aviso("O app precisa da permissão de Bluetooth para achar o C3 na roda.", "Permitir", pedirPermissao)
                    !btLigado -> Aviso("O Bluetooth está desligado. Ligue e volte para o app.", null) {}
                    else -> {
                        BarraTopo(link, macSalvo, salvarMac)
                        Principal(link)                          // (dentro da Column: ocupa o resto da tela)
                    }
                }
            }
            AvisoEconomia()
        }
    }
}

/** Balao no meio da tela: gravando com a economia de energia ligada. Fecha sozinho quando ela e desligada;
 *  "Ignorar" cala tambem os bipes e a notificacao, e vale ate ela ser desligada e ligada de novo, ou ate o proximo passeio. */
@Composable
private fun AvisoEconomia() {
    val p by Passeio.estado.collectAsState()
    val ctx = LocalContext.current
    if (!p.economia || p.economiaIgnorada) return
    AlertDialog(
        onDismissRequest = {},                                   // toque fora nao fecha: precisa escolher
        title = { Text("Economia de energia ligada", color = Laranja, fontWeight = FontWeight.Bold) },
        text = { Text("O GPS do passeio pode parar quando a tela apagar. Desligue antes de sair.", fontSize = 16.sp) },
        confirmButton = {
            Button(onClick = {
                try { ctx.startActivity(Passeio.telaEconomia(ctx)) }
                catch (e: Exception) { Toast.makeText(ctx, "Desligue pelos atalhos do Android", Toast.LENGTH_LONG).show() }
            }) { Text("Desligar") }
        },
        dismissButton = { TextButton(onClick = { Passeio.ignorarEconomia() }) { Text("Ignorar") } },
    )
}

@Composable
private fun ColumnScope.Principal(link: C3Link) {
    val con by link.conexao.collectAsState()
    val est by link.estado.collectAsState()
    val direto by link.direto.collectAsState()

    val comC3 = (con == Conexao.CONECTADO && est.recebido) || con == Conexao.DEMO
    val naRoda = con == Conexao.CONECTADO && direto
    val paginas = when {
        comC3 -> listOf("Roda", "Piscas", "Fitas", "Buzina", "Sons")
        naRoda -> listOf("Roda", "Sons")
        else -> listOf("Sons")
    }
    run {
        val pager = rememberPagerState(pageCount = { paginas.size })
        val escopo = rememberCoroutineScope()
        Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            paginas.forEachIndexed { i, nome ->
                Botao(nome, Modifier.weight(1f), selecionado = pager.currentPage == i) {
                    escopo.launch { pager.animateScrollToPage(i) }
                }
            }
        }
        HorizontalPager(
            state = pager,
            modifier = Modifier.fillMaxWidth().weight(1f),
            pageSpacing = 16.dp,
            verticalAlignment = Alignment.Top,
        ) { pagina ->
            Column(
                Modifier.fillMaxSize().verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(12.dp),
            ) {
                when (paginas.getOrNull(pagina)) {
                    "Roda" -> TelaRoda(link, direto)
                    "Piscas" -> TelaPiscas(link, est)
                    "Fitas" -> TelaFitas(link, est)
                    "Buzina" -> TelaBuzina(link)
                    "Sons" -> TelaSons()
                }
            }
        }
    }
}

// ---------------- barra do topo: nome, estado da conexao e o botao do Bluetooth ----------------
// Icone do Bluetooth:  cinza = desconectado (toque: conecta)  ·  piscando = tentando (toque: para)
//                      colorido = conectado (toque: menu com detalhes, trocar e desconectar)
// O "+" ao lado (so desconectado) abre a lista para escolher o C3 ou a roda.
@Composable
private fun BarraTopo(link: C3Link, macSalvo: String?, salvarMac: (String) -> Unit) {
    val con by link.conexao.collectAsState()
    val est by link.estado.collectAsState()
    val direto by link.direto.collectAsState()
    var lista by remember { mutableStateOf(false) }
    var menu by remember { mutableStateOf(false) }
    var janelaControle by remember { mutableStateOf(false) }
    var janelaTerminal by remember { mutableStateOf(false) }
    var janelaPasseios by remember { mutableStateOf(false) }
    var menuLista by remember { mutableStateOf(false) }
    val passeio by Passeio.estado.collectAsState()
    val tentando = con == Conexao.CONECTANDO || (con == Conexao.DESCONECTADO && link.querendoConexao)

    val estado = when {
        con == Conexao.DEMO -> "demonstração"
        con == Conexao.CONECTADO && direto -> "na roda (sem C3)"
        con == Conexao.CONECTADO && est.recebido -> if (est.radioOk) "conectado" else "conectado · rádio 433 com problema"
        con == Conexao.CONECTADO -> "esperando resposta..."
        tentando -> "conectando..."
        con == Conexao.PROCURANDO -> "procurando..."
        macSalvo == null -> "toque no + para achar a roda"
        else -> "desconectado"
    }
    val corEstado = if (con == Conexao.CONECTADO && est.recebido && !est.radioOk) Laranja else Apagado

    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Column(Modifier.weight(1f)) {
            Text("S16 Companion", fontSize = 22.sp, fontWeight = FontWeight.Bold, color = Texto, maxLines = 1)
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(estado, fontSize = 13.sp, color = corEstado, maxLines = 1, modifier = Modifier.weight(1f, fill = false))
                if (passeio.gravando) {
                    val pausa = passeio.semDadosDesde > 0
                    Text(if (pausa) "  ● gravação em pausa" else if (passeio.economia) "  ● gravando · economia ligada" else "  ● gravando",
                        fontSize = 13.sp, color = if (pausa || passeio.economia) Laranja else Vermelho, maxLines = 1)
                }
            }
        }
        Box(Modifier.padding(end = 8.dp)) {
            IconeRedondo(Modifier, ativo = false, onClick = { menuLista = true }) { cor -> DesenhoLista(cor) }
            DropdownMenu(expanded = menuLista, onDismissRequest = { menuLista = false }) {
                DropdownMenuItem(
                    text = { Text(if (passeio.gravando) "Parar a gravação" else "Gravar passeio agora") },
                    onClick = { menuLista = false; if (passeio.gravando) Passeio.fecharAgora() else Passeio.gravarAgora() })
                DropdownMenuItem(text = { Text("Passeios gravados") }, onClick = { menuLista = false; janelaPasseios = true })
                DropdownMenuItem(text = { Text("Terminal do C3") }, onClick = { menuLista = false; janelaTerminal = true })
            }
        }
        if (con == Conexao.DESCONECTADO && !tentando || con == Conexao.PROCURANDO) {
            IconeRedondo(Modifier.padding(end = 8.dp), ativo = false, onClick = { lista = true }) { cor -> DesenhoMais(cor) }
        }
        Box {
            val alfa = if (tentando) {
                val pisca = rememberInfiniteTransition(label = "pisca")
                pisca.animateFloat(
                    initialValue = 1f, targetValue = 0.25f,
                    animationSpec = infiniteRepeatable(tween(600), RepeatMode.Reverse), label = "alfa",
                ).value
            } else 1f
            val ativo = con == Conexao.CONECTADO || con == Conexao.DEMO || tentando
            IconeRedondo(Modifier.alpha(alfa), ativo = ativo, onClick = {
                when {
                    con == Conexao.CONECTADO || con == Conexao.DEMO -> menu = true
                    tentando -> link.desconectar()                                // para de tentar
                    macSalvo != null -> link.conectar(macSalvo)
                    else -> lista = true
                }
            }) { cor -> DesenhoBluetooth(cor) }
            DropdownMenu(expanded = menu, onDismissRequest = { menu = false }) {
                val info = when {
                    con == Conexao.DEMO -> "Demonstração: nada é enviado de verdade."
                    direto -> "Direto na roda: dados e sons funcionam; piscas e fitas precisam do C3."
                    else -> "C3 · rádio 433 ${if (est.radioOk) "ok" else "com problema"} · apps no C3: ${est.apps}"
                }
                Text(info, Modifier.padding(horizontal = 16.dp, vertical = 8.dp), fontSize = 13.sp, color = Apagado)
                if (con == Conexao.DEMO) {
                    DropdownMenuItem(text = { Text("Controle BLE (botões)") }, onClick = { menu = false; janelaControle = true })
                    DropdownMenuItem(text = { Text("Terminal do C3") }, onClick = { menu = false; janelaTerminal = true })
                    DropdownMenuItem(text = { Text("Sair da demonstração") }, onClick = { menu = false; link.sairDemo() })
                } else {
                    if (!direto && est.recebido) {
                        DropdownMenuItem(text = { Text("Controle BLE (botões)") }, onClick = { menu = false; janelaControle = true })
                        DropdownMenuItem(text = { Text("Terminal do C3") }, onClick = { menu = false; janelaTerminal = true })
                    }
                    DropdownMenuItem(text = { Text("Trocar de roda / C3") }, onClick = { menu = false; link.desconectar(); lista = true })
                    DropdownMenuItem(text = { Text("Desconectar") }, onClick = { menu = false; link.desconectar() })
                }
            }
        }
    }
    if (lista) SeletorConexao(link, salvarMac) { lista = false }
    if (janelaControle) JanelaControle(link) { janelaControle = false }
    if (janelaTerminal) JanelaTerminal(link) { janelaTerminal = false }
    if (janelaPasseios) JanelaPasseios { janelaPasseios = false }
}

/** Janela com a busca: lista o C3 e a roda que aparecerem. */
@Composable
private fun SeletorConexao(link: C3Link, salvarMac: (String) -> Unit, fechar: () -> Unit) {
    val achados by link.achados.collectAsState()
    val con by link.conexao.collectAsState()
    var buscou by remember { mutableStateOf(false) }
    LaunchedEffect(con) { if (!buscou && con == Conexao.DESCONECTADO) { buscou = true; link.procurar() } }
    val sair = { link.pararBusca(); fechar() }
    Dialog(onDismissRequest = sair) {
        Card(colors = CardDefaults.cardColors(containerColor = Painel), modifier = Modifier.fillMaxWidth()) {
            Column(Modifier.fillMaxWidth().padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Text("Conectar", fontSize = 20.sp, fontWeight = FontWeight.Bold, color = Texto)
                Text(
                    if (con == Conexao.PROCURANDO) "Procurando... ligue a roda: aparece o C3 (com o nome da roda, KS-...) ou a própria roda."
                    else "Busca parada.",
                    color = Apagado, fontSize = 13.sp,
                )
                achados.forEach { a ->
                    val ehRoda = a.mac.equals(MAC_RODA, ignoreCase = true)
                    Row(
                        Modifier.fillMaxWidth()
                            .clip(RoundedCornerShape(8.dp))
                            .background(Fundo)
                            .clickable { salvarMac(a.mac); link.conectar(a.mac); fechar() }
                            .padding(12.dp),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        Column(Modifier.weight(1f)) {
                            Text(a.nome, color = Texto)
                            Text(
                                a.mac + if (ehRoda) "  ·  a roda em si (direto, sem o C3)" else "",
                                fontSize = 12.sp, color = Apagado,
                            )
                        }
                        Text("${a.rssi} dBm", fontSize = 12.sp, color = Apagado)
                    }
                }
                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                    Text(
                        "Demonstração",
                        Modifier.clickable { link.pararBusca(); link.entrarDemo(); fechar() }.padding(vertical = 8.dp),
                        color = Laranja, fontSize = 14.sp,
                    )
                    Spacer(Modifier.weight(1f))
                    if (con != Conexao.PROCURANDO) OutlinedButton(onClick = { link.procurar() }) { Text("Procurar de novo") }
                    else OutlinedButton(onClick = sair) { Text("Fechar") }
                }
            }
        }
    }
}

@Composable
private fun IconeRedondo(modifier: Modifier, ativo: Boolean, onClick: () -> Unit, desenho: @Composable (Color) -> Unit) {
    Box(
        modifier
            .size(44.dp)
            .clip(CircleShape)
            .background(if (ativo) Laranja else Painel)
            .clickable(onClick = onClick),
        contentAlignment = Alignment.Center,
    ) { desenho(if (ativo) Color(0xFF1B1200) else Apagado) }
}

/** O simbolo do Bluetooth (a runa), desenhado na mao para nao depender da biblioteca de icones. */
@Composable
private fun DesenhoBluetooth(cor: Color) {
    Canvas(Modifier.size(22.dp)) {
        val w = size.width; val h = size.height
        val p = Path().apply {
            moveTo(w * 0.28f, h * 0.30f)
            lineTo(w * 0.72f, h * 0.70f)
            lineTo(w * 0.50f, h * 0.90f)
            lineTo(w * 0.50f, h * 0.10f)
            lineTo(w * 0.72f, h * 0.30f)
            lineTo(w * 0.28f, h * 0.70f)
        }
        drawPath(p, cor, style = Stroke(width = w * 0.10f, cap = StrokeCap.Round, join = StrokeJoin.Round))
    }
}

/** Tres linhas (menu de passeios e terminal). */
@Composable
private fun DesenhoLista(cor: Color) {
    Canvas(Modifier.size(18.dp)) {
        val w = size.width; val h = size.height; val e = w * 0.12f
        for (y in listOf(0.2f, 0.5f, 0.8f)) drawLine(cor, Offset(0f, h * y), Offset(w, h * y), strokeWidth = e, cap = StrokeCap.Round)
    }
}

@Composable
private fun DesenhoMais(cor: Color) {
    Canvas(Modifier.size(18.dp)) {
        val w = size.width; val h = size.height; val e = w * 0.12f
        drawLine(cor, Offset(w / 2, 0f), Offset(w / 2, h), strokeWidth = e, cap = StrokeCap.Round)
        drawLine(cor, Offset(0f, h / 2), Offset(w, h / 2), strokeWidth = e, cap = StrokeCap.Round)
    }
}

// ---------------- dados e comandos da roda ----------------
@Composable
private fun TelaRoda(link: C3Link, direto: Boolean) {
    val r by link.roda.collectAsState()
    val temDados = r.quando != 0L && System.currentTimeMillis() - r.quando < 3_000
    Secao("Roda") {
        if (!temDados) {
            Text("Sem dados da roda ainda.", color = Apagado)
        } else {
            Row(verticalAlignment = Alignment.Bottom) {
                Text("%.1f".format(r.velocidade), fontSize = 56.sp, fontWeight = FontWeight.Bold, color = Texto)
                Text("  km/h", fontSize = 18.sp, color = Apagado, modifier = Modifier.padding(bottom = 10.dp))
            }
            val corBat = when {
                r.bateria > 40 -> Texto
                r.bateria > 15 -> Laranja
                else -> Vermelho
            }
            val dados = listOf(
                // (o "%" da bateria fica FORA do format: dentro dele, "% ·" e lido como codigo de formatacao)
                Triple("Bateria", "${r.bateria}%" + (if (r.bateriaPeloBms) "" else " (≈)") + " · " + "%.1f V".format(r.tensao), corBat),
                Triple("Corrente", "%.1f A".format(r.corrente), Texto),
                Triple("Temperatura", "%.0f °C".format(r.temperatura), Texto),
                Triple("PWM", if (r.pwm >= 0) "${r.pwm}%" else "—", if (r.pwm >= 80) Vermelho else Texto),
                Triple("Viagem", "%.1f km".format(r.tripKm), Texto),
                Triple("Máxima", "%.1f km/h".format(r.maxima), Texto),
            )
            dados.chunked(2).forEach { par ->
                Row(Modifier.fillMaxWidth()) {
                    par.forEach { (rotulo, valor, cor) ->
                        Column(Modifier.weight(1f)) {
                            Text(rotulo, fontSize = 12.sp, color = Apagado)
                            Text(valor, fontSize = 18.sp, color = cor, fontWeight = FontWeight.SemiBold)
                        }
                    }
                }
            }
        }
    }
    Secao("Comandos da roda") {
        BotaoGrande("Buzina da roda", Modifier.fillMaxWidth(), selecionado = true) { link.enviarRoda(0x88) }
        Text("Volume dos alto-falantes", color = Apagado, fontSize = 13.sp)
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Botao("Volume −", Modifier.weight(1f)) { link.enviarRoda(0x95, 0, 0xFF) }
            Botao("Volume +", Modifier.weight(1f)) { link.enviarRoda(0x95, 0xFF, 0) }
        }
        Text("Farol", color = Apagado, fontSize = 13.sp)
        val farol = link.controle.collectAsState().value.farol     // o C3 avisa o ultimo pedido, de qualquer lado
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Botao("Liga", Modifier.weight(1f), selecionado = farol == 0) { link.enviarRoda(0x73, 0x12) }
            Botao("Desliga", Modifier.weight(1f), selecionado = farol == 1) { link.enviarRoda(0x73, 0x13) }
            Botao("Auto", Modifier.weight(1f), selecionado = farol == 2) { link.enviarRoda(0x73, 0x14) }
        }
    }
    if (!direto) SecaoRadar(link)
    Secao("Notificação") {
        val prefs = LocalContext.current.getSharedPreferences("s16", android.content.Context.MODE_PRIVATE)
        var qual by remember { mutableStateOf(prefs.getString(ConexaoService.PREF_BUZINA, "roda") ?: "roda") }
        Text("Botão \"Buzina\" da notificação toca:", color = Apagado, fontSize = 13.sp)
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            val opcoes = if (direto) listOf("roda" to "Da roda", "celular" to "Do celular")
                         else listOf("roda" to "Da roda", "externa" to "Externa", "celular" to "Do celular")
            opcoes.forEach { (chave, nome) ->
                Botao(nome, Modifier.weight(1f), selecionado = qual == chave) {
                    qual = chave
                    prefs.edit().putString(ConexaoService.PREF_BUZINA, chave).apply()
                }
            }
        }
        Text("A do celular é a última que você tocou na página Sons. A notificação mantém a conexão mesmo com o app fechado. Para encerrar, use \"Desconectar\".",
            color = Apagado, fontSize = 13.sp)
    }
}

// ---------------- piscas e lanternas ----------------
@Composable
private fun TelaPiscas(link: C3Link, est: EstadoC3) {
    Secao("Piscas") {
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            BotaoGrande("◀  Esquerda", Modifier.weight(1f), est.pisca == 1) { link.enviar(Cmd.PISCA, 1) }
            BotaoGrande("Direita  ▶", Modifier.weight(1f), est.pisca == 2) { link.enviar(Cmd.PISCA, 2) }
        }
        Text("Toque de novo no mesmo lado para desligar.", color = Apagado, fontSize = 13.sp)
    }
    Secao("Lanternas com a roda parada") {
        LUZES.chunked(2).forEachIndexed { linha, par ->
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                par.forEachIndexed { j, nome ->
                    val i = linha * 2 + j
                    Botao(nome, Modifier.weight(1f), selecionado = est.luzBase == i) { link.enviar(Cmd.LUZBASE, i) }
                }
            }
        }
    }
    Secao("Freio") {
        LinhaSwitch("Freio automático (pela desaceleração)", est.freioAuto) {
            link.enviar(Cmd.FREIOAUTO, if (it) 1 else 0)
        }
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text(
                if (est.freio) "FREANDO" else "Luz de freio apagada",
                Modifier.weight(1f),
                color = if (est.freio) Vermelho else Apagado,
                fontWeight = if (est.freio) FontWeight.Bold else FontWeight.Normal,
            )
            OutlinedButton(onClick = { link.enviar(Cmd.FREIOTESTE, 1) }) { Text("Testar") }
        }
    }
}

// ---------------- fitas de LED ----------------
@Composable
private fun TelaFitas(link: C3Link, est: EstadoC3) {
    Secao("Efeito") {
        MODOS_FITA.chunked(3).forEach { trio ->
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                trio.forEach { (nome, modo) ->
                    Botao(nome, Modifier.weight(1f), selecionado = est.ledModo == modo) { link.enviar(Cmd.LED_MODO, modo) }
                }
            }
        }
        Text("Automático: respira com a roda parada e, andando, " +
            (if (est.ledAutoTrac) "faz o tracejado." else "vira arco-íris."), color = Apagado, fontSize = 13.sp)
    }

    Secao("Tracejado") {
        LinhaSwitch("Blocos em arco-íris (senão, na cor escolhida)", est.ledTracArco) {
            link.enviar(Cmd.LED_FLAGS, (est.ledFlags and 4.inv()) or (if (it) 4 else 0))
        }
        LinhaSwitch("Automático andando usa o tracejado (senão, arco-íris)", est.ledAutoTrac) {
            link.enviar(Cmd.LED_FLAGS, (est.ledFlags and 8.inv()) or (if (it) 8 else 0))
        }
    }

    Secao("Cor") {
        PALETA.chunked(4).forEachIndexed { linha, cores ->
            Row(horizontalArrangement = Arrangement.spacedBy(14.dp)) {
                cores.forEachIndexed { j, cor ->
                    val i = linha * 4 + j
                    val sel = est.ledCor == i
                    Box(
                        Modifier.size(44.dp)
                            .clip(CircleShape)
                            .background(cor)
                            .border(if (sel) 3.dp else 1.dp, if (sel) Texto else Apagado, CircleShape)
                            .clickable { link.enviar(Cmd.LED_COR, i) },
                    )
                }
            }
        }
        val nomeCor = if (est.ledCor in NOMES_COR.indices) NOMES_COR[est.ledCor] else "personalizada"
        Text("Cor atual: $nomeCor", color = Apagado, fontSize = 13.sp)
    }

    Secao("Brilho") {
        // o slider mexe localmente e so manda ao soltar (cada envio grava na flash do C3)
        var brilho by remember { mutableFloatStateOf(est.ledBrilho.toFloat()) }
        var arrastando by remember { mutableStateOf(false) }
        LaunchedEffect(est.ledBrilho) { if (!arrastando) brilho = est.ledBrilho.toFloat() }
        Text("${brilho.roundToInt()}% (máximo 80%)", color = Texto)
        Slider(
            value = brilho,
            onValueChange = { arrastando = true; brilho = it },
            valueRange = 0f..80f,
            steps = 15,                                          // de 5 em 5
            onValueChangeFinished = { arrastando = false; link.enviar(Cmd.LED_BRILHO, brilho.roundToInt()) },
        )
    }

    Secao("Junto com as luzes") {
        LinhaSwitch("Piscas nas fitas", est.ledPiscas) {
            link.enviar(Cmd.LED_FLAGS, (est.ledFlags and 1.inv()) or (if (it) 1 else 0))
        }
        LinhaSwitch("Freio nas fitas", est.ledFreio) {
            link.enviar(Cmd.LED_FLAGS, (est.ledFlags and 2.inv()) or (if (it) 2 else 0))
        }
    }
}

// ---------------- buzina externa (433) ----------------
@Composable
private fun TelaBuzina(link: C3Link) {
    Secao("Buzina externa") {
        BotaoGrande("BUZINA", Modifier.fillMaxWidth(), selecionado = true) { link.enviar(Cmd.BUZEXT, 0xAA) }
        BUZINA.chunked(2).forEach { par ->
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                par.forEach { (nome, codigo) ->
                    Botao(nome, Modifier.weight(1f)) { link.enviar(Cmd.BUZEXT, codigo) }
                }
            }
        }
        Text("O som e o volume ficam guardados na própria buzina.", color = Apagado, fontSize = 13.sp)
    }
}

// ---------------- sons do motor e buzinas no celular ----------------
@Composable
private fun TelaSons() {
    val ctx = LocalContext.current
    Som.iniciar(ctx)
    val ligado by Som.ligado.collectAsState()
    val aj by Som.ajustes.collectAsState()
    val p by Som.painel.collectAsState()
    val alvo by Som.alvoSim.collectAsState()
    val auto by Som.autoSim.collectAsState()
    val def = MOTORES.firstOrNull { it.id == aj.motor } ?: MOTORES[0]
    val link = remember { C3Link.obter(ctx) }
    val con by link.conexao.collectAsState()
    val est by link.estado.collectAsState()
    val direto by link.direto.collectAsState()
    val comC3 = (con == Conexao.CONECTADO || con == Conexao.DEMO) && !direto && est.recebido
    val destino = if (comC3) aj.destino else 0
    val noCelular = destino != 1
    val noC3 = comC3 && destino != 0

    if (comC3) {
        Secao("Onde tocar") {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                listOf("Celular" to "fone / BT", "C3" to "falante da roda", "Os dois" to "celular + roda").forEachIndexed { i, (n, s) ->
                    Escolha(n, s, Modifier.weight(1f), destino == i) {
                        Som.ajustar(aj.copy(destino = i))
                        if (i == 1 && ligado) Som.desligar()            // so no C3: o celular fica quieto
                    }
                }
            }
        }
    }
    if (noC3) SomDoC3(link)
    if (!noCelular) return

    Secao(if (comC3) "Som do motor no celular" else "Som do motor") {
        BotaoGrande(if (ligado) "Desligar motor" else "Ligar motor", Modifier.fillMaxWidth(), selecionado = ligado) {
            Som.alternar(ctx)
        }
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.Bottom) {
            Text("%.0f".format(p.velocidade), fontSize = 44.sp, fontWeight = FontWeight.Bold, color = Texto)
            Text("  km/h", fontSize = 16.sp, color = Apagado, modifier = Modifier.padding(bottom = 8.dp))
            Spacer(Modifier.weight(1f))
            val giro = if (def.rpm) "%.0f rpm · %dª".format(p.rpm, p.marcha + 1) else "%.0f%%".format(p.rpm)
            Text(giro, fontSize = 16.sp, color = Texto, modifier = Modifier.padding(bottom = 8.dp))
        }
        Text(
            if (p.daRoda) "Velocidade vindo da roda." else "Sem dados da roda: usando a simulação abaixo.",
            color = Apagado, fontSize = 13.sp,
        )
    }

    Secao("Motor") {
        MOTORES.chunked(2).forEach { par ->
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                par.forEach { m ->
                    Escolha(m.nome, m.sub, Modifier.weight(1f), m.id == aj.motor) { Som.ajustar(aj.copy(motor = m.id)) }
                }
                if (par.size == 1) Box(Modifier.weight(1f))
            }
        }
        Text(def.desc, color = Apagado, fontSize = 13.sp)
    }

    if (!p.daRoda || aj.simular) {
        Secao("Simulação") {
            Text("Velocidade: %.0f km/h".format(alvo), color = Texto)
            Slider(value = alvo, onValueChange = { Som.alvoSim.value = it }, valueRange = 0f..50f)
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                BotaoSegurar("Acelerar", Modifier.weight(1f), { Som.segurar(true, false) }, { Som.segurar(false, false) })
                BotaoSegurar("Frear", Modifier.weight(1f), { Som.segurar(false, true) }, { Som.segurar(false, false) })
            }
            LinhaSwitch("Passeio automático", auto) { Som.autoSim.value = it }
        }
    }

    Secao("Buzinas do celular") {
        val prefs = ctx.getSharedPreferences("s16", android.content.Context.MODE_PRIVATE)
        BUZINAS.chunked(2).forEach { par ->
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                par.forEach { b ->
                    BotaoSegurar(b.nome, Modifier.weight(1f), {
                        Som.apertaBuzina(ctx, b.chave)
                        prefs.edit().putString(ConexaoService.PREF_BUZINA_CEL, b.chave).apply()
                    }, { Som.soltaBuzina() })
                }
                if (par.size == 1) Box(Modifier.weight(1f))
            }
        }
        Text("Segure para buzinar: as longas tocam enquanto o dedo estiver em cima.", color = Apagado, fontSize = 13.sp)
    }

    Secao("Ajustes do som") {
        Text("Volume: ${(aj.volume * 100).roundToInt()}%", color = Texto)
        Slider(value = aj.volume, onValueChange = { Som.ajustar(aj.copy(volume = it)) }, valueRange = 0f..1f)
        Text("Timbre: " + (if (aj.timbre > 0) "+" else "") + "${aj.timbre.roundToInt()} dB (mais grave ↔ mais agudo)", color = Texto)
        Slider(value = aj.timbre, onValueChange = { Som.ajustar(aj.copy(timbre = it.roundToInt().toFloat())) }, valueRange = -12f..12f)
        Text("Reação ao acelerar: " + "%.1f×".format(aj.reacao), color = Texto)
        Slider(value = aj.reacao, onValueChange = { Som.ajustar(aj.copy(reacao = (it * 10).roundToInt() / 10f)) }, valueRange = 0.5f..3f)
        if (def.rpm && !def.cvt) LinhaSwitch("Trocar marchas", aj.marchas) { Som.ajustar(aj.copy(marchas = it)) }
        if (def.tipo == "banco") LinhaSwitch("Estouros no escapamento", aj.estouros) { Som.ajustar(aj.copy(estouros = it)) }
        LinhaSwitch("Pneu cantando nas freadas fortes", aj.pneu) { Som.ajustar(aj.copy(pneu = it)) }
        LinhaSwitch("Ligar o motor sozinho ao conectar", aj.ligarJunto) { Som.ajustar(aj.copy(ligarJunto = it)) }
        LinhaSwitch("Simular mesmo com a roda conectada", aj.simular) { Som.ajustar(aj.copy(simular = it)) }
        Text("O som segue tocando com a tela apagada e o celular no bolso (pela notificação).",
            color = Apagado, fontSize = 13.sp)
    }
}

/** Som gerado no C3 e tocado no falante da roda (comandos pelo canal do C3). */
@Composable
private fun SomDoC3(link: C3Link) {
    val s by link.som.collectAsState()
    Secao("Som no falante da roda (C3)") {
        if (!s.recebido) {
            Text("O C3 ainda não mandou o estado do som (firmware sem som?).", color = Apagado, fontSize = 13.sp)
            return@Secao
        }
        BotaoGrande(if (s.ligado) "Desligar motor no C3" else "Ligar motor no C3", Modifier.fillMaxWidth(), selecionado = s.ligado) {
            link.enviar(Cmd.SOM, if (s.ligado) 0 else 1)
        }
        MOTORES_C3.withIndex().chunked(2).forEach { par ->
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                par.forEach { (i, n) ->
                    Escolha(n, if (i == 1) "gravações" else "sintetizado", Modifier.weight(1f), s.motor == i) { link.enviar(Cmd.SOM_MOTOR, i) }
                }
            }
        }
        var vol by remember(s.volume) { mutableStateOf(s.volume.toFloat()) }
        Text("Volume no C3: ${vol.roundToInt()}%", color = Texto)
        Slider(value = vol, onValueChange = { vol = it }, valueRange = 0f..100f,
            onValueChangeFinished = { link.enviar(Cmd.SOM_VOL, vol.roundToInt()) })
        LinhaSwitch("Pneu cantando nas freadas fortes", s.pneu) { link.enviar(Cmd.SOM_PNEU, if (it) 1 else 0) }
        Text("Buzinas no falante da roda", color = Texto, fontWeight = FontWeight.SemiBold)
        BUZINAS_C3.chunked(2).forEach { par ->
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                par.forEach { (nome, idx) ->
                    BotaoSegurar(nome, Modifier.weight(1f), { link.enviar(Cmd.SOM_BUZ, 0x80 or idx) }, { link.enviar(Cmd.SOM_BUZ, 0) })
                }
            }
        }
        Text("CPU do som no C3: ${s.cpu}%" + if (s.tocando) " · tocando" else "", color = Apagado, fontSize = 13.sp)
    }
}

@Composable
private fun Escolha(nome: String, sub: String, modifier: Modifier, selecionado: Boolean, onClick: () -> Unit) {
    val forma = RoundedCornerShape(12.dp)
    Column(
        modifier
            .clip(forma)
            .background(if (selecionado) Laranja else Fundo)
            .border(1.dp, if (selecionado) Laranja else Apagado, forma)
            .clickable(onClick = onClick)
            .padding(horizontal = 10.dp, vertical = 8.dp),
    ) {
        val cor = if (selecionado) Color(0xFF1B1200) else Texto
        Text(nome, color = cor, fontWeight = FontWeight.SemiBold, fontSize = 14.sp, maxLines = 1)
        Text(sub, color = if (selecionado) cor else Apagado, fontSize = 12.sp, maxLines = 1)
    }
}

/** Botao que age enquanto esta apertado (buzina, acelerar). */
@Composable
private fun BotaoSegurar(texto: String, modifier: Modifier = Modifier, aperta: () -> Unit, solta: () -> Unit) {
    var apertado by remember { mutableStateOf(false) }
    val ap by rememberUpdatedState(aperta)
    val so by rememberUpdatedState(solta)
    val forma = RoundedCornerShape(24.dp)
    Box(
        modifier
            .height(48.dp)
            .clip(forma)
            .background(if (apertado) Laranja else Fundo)
            .border(1.dp, if (apertado) Laranja else Apagado, forma)
            .pointerInput(Unit) {
                detectTapGestures(onPress = {
                    apertado = true
                    ap()
                    try { tryAwaitRelease() } finally { apertado = false; so() }
                })
            },
        contentAlignment = Alignment.Center,
    ) {
        Text(texto, color = if (apertado) Color(0xFF1B1200) else Texto, fontSize = 14.sp, maxLines = 1)
    }
}

// ---------------- pecas ----------------
@Composable
private fun Secao(titulo: String, conteudo: @Composable ColumnScope.() -> Unit) {
    Card(colors = CardDefaults.cardColors(containerColor = Painel), modifier = Modifier.fillMaxWidth()) {
        Column(Modifier.fillMaxWidth().padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            Text(
                titulo.uppercase(),
                fontSize = 12.sp, letterSpacing = 1.5.sp,
                color = Apagado, fontWeight = FontWeight.SemiBold,
            )
            conteudo()
        }
    }
}

@Composable
private fun Botao(texto: String, modifier: Modifier = Modifier, selecionado: Boolean = false, onClick: () -> Unit) {
    val pad = PaddingValues(horizontal = 6.dp, vertical = 10.dp)
    if (selecionado) Button(onClick = onClick, modifier = modifier, contentPadding = pad) { Text(texto, maxLines = 1) }
    else OutlinedButton(onClick = onClick, modifier = modifier, contentPadding = pad) { Text(texto, color = Texto, maxLines = 1) }
}

@Composable
private fun BotaoGrande(texto: String, modifier: Modifier = Modifier, selecionado: Boolean = false, onClick: () -> Unit) {
    val cores = if (selecionado) ButtonDefaults.buttonColors()
                else ButtonDefaults.buttonColors(containerColor = Fundo, contentColor = Texto)
    Button(onClick = onClick, modifier = modifier.height(64.dp), colors = cores) {
        Text(texto, fontSize = 18.sp, fontWeight = FontWeight.SemiBold)
    }
}

@Composable
private fun LinhaSwitch(texto: String, valor: Boolean, mudou: (Boolean) -> Unit) {
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(texto, Modifier.weight(1f), color = Texto)
        Switch(checked = valor, onCheckedChange = mudou)
    }
}

@Composable
private fun Aviso(texto: String, botao: String?, acao: () -> Unit) {
    Secao("Atenção") {
        Text(texto, color = Texto)
        if (botao != null) Button(onClick = acao) { Text(botao) }
    }
}

// ---------------- controle BLE de dedo (janela aberta pelo menu) ----------------
// Usa o terminal do C3 por baixo: manda "ctrl ..." e le a resposta dele para montar a tela.
private data class AcaoCtrl(val nome: String, val desc: String)
// mesma lista e ordem do C3 (ACAO_NOME / ACAO_DESC no ponte_c3_v2.ino), sem o "nada"
private val ACOES_CTRL = listOf(
    AcaoCtrl("pisca_esq", "Pisca esquerdo"), AcaoCtrl("pisca_dir", "Pisca direito"),
    AcaoCtrl("buz_roda", "Buzina da roda"), AcaoCtrl("buz_ext", "Buzina externa (433)"),
    AcaoCtrl("buz0", "Buzina C3: Ahooga"), AcaoCtrl("buz1", "Buzina C3: Carro antigo"),
    AcaoCtrl("buz2", "Buzina C3: Mustang"), AcaoCtrl("buz3", "Buzina C3: Mega"),
    AcaoCtrl("buz4", "Buzina C3: Trem"), AcaoCtrl("buz5", "Buzina C3: Fon-fon"),
    AcaoCtrl("buz6", "Buzina C3: Bicicleta"), AcaoCtrl("buz7", "Buzina C3: Fon-fon 2 tons"),
    AcaoCtrl("buz8", "Buzina C3: Cachorro brabo"),
    AcaoCtrl("som", "Som do motor liga/desliga"), AcaoCtrl("vol+", "Volume do C3 +"),
    AcaoCtrl("vol-", "Volume do C3 −"), AcaoCtrl("motor+", "Próximo som de motor"),
    AcaoCtrl("motor-", "Som de motor anterior"), AcaoCtrl("farol", "Farol: liga → desliga → auto"),
    AcaoCtrl("luz_base", "Lanternas: próximo modo"), AcaoCtrl("fitas", "Fitas liga/desliga"),
    AcaoCtrl("fitas_modo", "Fitas: próximo efeito"), AcaoCtrl("roda_vol+", "Volume da roda +"),
    AcaoCtrl("roda_vol-", "Volume da roda −"), AcaoCtrl("roda_leds", "LEDs da roda liga/desliga"),
)
private val RE_TABELA = Regex("""^\s+([0-9A-F]{8}) -> (\S+)""")
private val RE_CONTROLE = Regex("""^\s+([* ]) ([0-9a-fA-F:]{17}) "(.*)"""")

@Composable
private fun JanelaControle(link: C3Link, fechar: () -> Unit) {
    val linhas by link.terminal.collectAsState()
    val ctl by link.controle.collectAsState()
    var confirmar by remember { mutableStateOf<String?>(null) }
    DisposableEffect(Unit) {
        link.terminalAbrir()
        link.terminalEnviar("ctrl")
        onDispose { link.terminalFechar() }
    }
    // le a ultima resposta do "ctrl": controles guardados e a tabela evento -> acao
    var controles = listOf<Triple<Boolean, String, String>>()
    var tabela = listOf<Pair<String, String>>()
    run {
        val iCtrl = linhas.indexOfLast { it.startsWith("[ctrl] CONECTADO") || it.startsWith("[ctrl] nenhum conectado") }
        if (iCtrl >= 0) {
            val c = mutableListOf<Triple<Boolean, String, String>>()
            var i = iCtrl + 1
            while (i < linhas.size) { val m = RE_CONTROLE.find(linhas[i]) ?: break; c += Triple(m.groupValues[1] == "*", m.groupValues[2], m.groupValues[3]); i++ }
            controles = c
        }
        val iTab = linhas.indexOfLast { it.startsWith("[ctrl] tabela (") }
        if (iTab >= 0) {
            val t = mutableListOf<Pair<String, String>>()
            var i = iTab + 1
            while (i < linhas.size) { val m = RE_TABELA.find(linhas[i]) ?: break; t += m.groupValues[1] to m.groupValues[2]; i++ }
            tabela = t
        }
    }
    val aviso = linhas.lastOrNull { it.startsWith("[ctrl]") && !it.startsWith("[ctrl] tabela") &&
        !it.startsWith("[ctrl] acoes") && !it.startsWith("[ctrl] use:") && !it.startsWith("[ctrl] evento") }
    // gravou um botao novo: pede a tabela de novo
    LaunchedEffect(linhas.lastOrNull()) {
        val u = linhas.lastOrNull() ?: return@LaunchedEffect
        if (u.startsWith("[ctrl] GRAVADO") || u.startsWith("[ctrl] pronto:")) link.terminalEnviar("ctrl")
    }

    Dialog(onDismissRequest = fechar, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(Modifier.fillMaxSize(), color = Fundo) {
            Column(Modifier.fillMaxSize().safeDrawingPadding().padding(16.dp), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Controle BLE", fontSize = 22.sp, fontWeight = FontWeight.Bold, color = Texto, modifier = Modifier.weight(1f))
                    OutlinedButton(onClick = fechar) { Text("Fechar") }
                }
                Column(Modifier.fillMaxWidth().weight(1f).verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(12.dp)) {
                    Secao("Situação") {
                        val txt = when (ctl.estado) {
                            2 -> "Conectado" + if (ctl.bateria >= 0) " · bateria ${ctl.bateria}%" else ""
                            1 -> "Desligado ou longe (o C3 reconecta sozinho)"
                            3 -> "Pareando: ligue o controle novo (tirado do celular)"
                            else -> "Nenhum controle configurado"
                        }
                        Text(txt, color = if (ctl.estado == 2) Texto else Apagado)
                        controles.forEach { (agora, mac, nome) ->
                            Text((if (agora) "● " else "○ ") + (nome.ifEmpty { "sem nome" }) + "  ·  " + mac,
                                color = if (agora) Texto else Apagado, fontSize = 13.sp)
                        }
                        aviso?.let { Text(it.removePrefix("[ctrl] "), color = Laranja, fontSize = 13.sp) }
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            Botao("Parear novo", Modifier.weight(1f)) { link.terminalEnviar("ctrl parear") }
                            Botao("Atualizar", Modifier.weight(1f)) { link.terminalEnviar("ctrl") }
                        }
                    }
                    Secao("Botões") {
                        Text("Toque em \"Aprender\" e aperte o botão no controle (até 20 s). Uma ação pode ter vários botões.",
                            color = Apagado, fontSize = 13.sp)
                        ACOES_CTRL.forEach { a ->
                            val n = tabela.count { it.second == a.nome }
                            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                                Column(Modifier.weight(1f)) {
                                    Text(a.desc, color = Texto, fontSize = 14.sp)
                                    Text(if (n == 0) "sem botão" else if (n == 1) "1 botão" else "$n botões",
                                        color = if (n == 0) Apagado else Laranja, fontSize = 12.sp)
                                }
                                TextButton(onClick = { link.terminalEnviar("ctrl aprende ${a.nome}") }) { Text("Aprender") }
                                if (n > 0) TextButton(onClick = { link.terminalEnviar("ctrl apaga ${a.nome}"); link.terminalEnviar("ctrl") }) { Text("Apagar", color = Vermelho) }
                            }
                        }
                    }
                    Secao("Recomeçar") {
                        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                            Botao("Apagar tabela", Modifier.weight(1f)) { confirmar = "limpa" }
                            Botao("Esquecer controles", Modifier.weight(1f)) { confirmar = "esquecer" }
                        }
                    }
                }
            }
        }
    }
    confirmar?.let { qual ->
        AlertDialog(
            onDismissRequest = { confirmar = null },
            title = { Text(if (qual == "limpa") "Apagar todos os botões?" else "Esquecer os controles?") },
            text = { Text(if (qual == "limpa") "A tabela de botões fica vazia; os controles continuam pareados."
                          else "O C3 esquece os controles pareados (a tabela de botões continua). Depois é preciso parear de novo.") },
            confirmButton = { TextButton(onClick = { link.terminalEnviar("ctrl $qual"); link.terminalEnviar("ctrl"); confirmar = null }) { Text("Sim", color = Vermelho) } },
            dismissButton = { TextButton(onClick = { confirmar = null }) { Text("Cancelar") } },
        )
    }
}

// ---------------- terminal do C3 (janela aberta pelo menu) ----------------
@Composable
private fun JanelaTerminal(link: C3Link, fechar: () -> Unit) {
    val linhas by link.terminal.collectAsState()
    val con by link.conexao.collectAsState()
    var texto by remember { mutableStateOf("") }
    val lista = rememberLazyListState()
    val ctx = LocalContext.current
    DisposableEffect(Unit) {
        link.terminalAbrir()
        onDispose { link.terminalFechar() }
    }
    LaunchedEffect(linhas.size) { if (linhas.isNotEmpty()) lista.scrollToItem(linhas.size - 1) }
    val manda = { if (texto.isNotBlank()) { link.terminalEnviar(texto.trim()); texto = "" } }
    Dialog(onDismissRequest = fechar, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(Modifier.fillMaxSize(), color = Fundo) {
            Column(Modifier.fillMaxSize().safeDrawingPadding().padding(12.dp), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Terminal do C3", fontSize = 20.sp, fontWeight = FontWeight.Bold, color = Texto, modifier = Modifier.weight(1f))
                    OutlinedButton(onClick = fechar) { Text("Fechar") }
                }
                if (con != Conexao.CONECTADO && con != Conexao.DEMO)
                    Text("Desconectado: mostrando o que já tinha chegado (os passeios gravados têm o terminal completo).",
                        fontSize = 13.sp, color = Laranja)
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    Botao("Salvar", Modifier.weight(1f)) { salvarLog(ctx, linhas) }
                    Botao("Compartilhar", Modifier.weight(1f)) { compartilharLog(ctx, linhas) }
                    Botao("Limpar", Modifier.weight(1f)) { link.terminalLimpar() }
                }
                LazyColumn(
                    Modifier.fillMaxWidth().weight(1f).clip(RoundedCornerShape(8.dp)).background(Color.Black).padding(8.dp),
                    state = lista,
                ) {
                    items(linhas) { l ->
                        Text(l, fontFamily = FontFamily.Monospace, fontSize = 11.sp,
                            color = if (l.startsWith("> ")) Laranja else Texto)
                    }
                }
                Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    listOf("comandos", "ctrl", "radar", "led", "som").forEach { c ->
                        Botao(c, Modifier.weight(1f)) { link.terminalEnviar(c) }
                    }
                }
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    OutlinedTextField(
                        value = texto, onValueChange = { texto = it }, modifier = Modifier.weight(1f),
                        singleLine = true, placeholder = { Text("comando") },
                        keyboardOptions = KeyboardOptions(imeAction = ImeAction.Send),
                        keyboardActions = KeyboardActions(onSend = { manda() }),
                    )
                    Button(onClick = manda) { Text("Enviar") }
                }
            }
        }
    }
}

// ---------------- log do terminal: salvar em Downloads / compartilhar ----------------
private fun nomeLog(): String = "c3_log_" + SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(Date()) + ".txt"

private fun salvarLog(ctx: Context, linhas: List<String>) {
    if (linhas.isEmpty()) { Toast.makeText(ctx, "Nada para salvar", Toast.LENGTH_SHORT).show(); return }
    val nome = nomeLog()
    val txt = linhas.joinToString("\n") + "\n"
    try {
        if (Build.VERSION.SDK_INT >= 29) {
            val cv = ContentValues().apply {
                put(MediaStore.MediaColumns.DISPLAY_NAME, nome)
                put(MediaStore.MediaColumns.MIME_TYPE, "text/plain")
                put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/S16")
            }
            val uri = ctx.contentResolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, cv) ?: error("sem acesso")
            ctx.contentResolver.openOutputStream(uri)?.use { it.write(txt.toByteArray()) }
            Toast.makeText(ctx, "Salvo em Downloads/S16/$nome", Toast.LENGTH_LONG).show()
        } else {
            val dir = ctx.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS) ?: ctx.filesDir
            java.io.File(dir, nome).writeText(txt)
            Toast.makeText(ctx, "Salvo em ${dir.absolutePath}/$nome", Toast.LENGTH_LONG).show()
        }
    } catch (e: Exception) {
        Toast.makeText(ctx, "Não consegui salvar: ${e.message}", Toast.LENGTH_LONG).show()
    }
}

private fun compartilharLog(ctx: Context, linhas: List<String>) {
    if (linhas.isEmpty()) { Toast.makeText(ctx, "Nada para compartilhar", Toast.LENGTH_SHORT).show(); return }
    val i = Intent(Intent.ACTION_SEND).apply {
        type = "text/plain"
        putExtra(Intent.EXTRA_SUBJECT, nomeLog())
        putExtra(Intent.EXTRA_TEXT, linhas.takeLast(3000).joinToString("\n"))
    }
    ctx.startActivity(Intent.createChooser(i, "Compartilhar log do C3"))
}

// ---------------- passeios gravados (Passeio.kt) ----------------
private data class ArquivoPasseio(val nome: String, val uri: Uri, val bytes: Long)

/** Arquivos em Downloads/S16/Passeios (os que este app gravou), mais novos primeiro. */
private fun listarPasseios(ctx: Context): List<ArquivoPasseio> {
    if (Build.VERSION.SDK_INT < 29) {
        val dir = java.io.File(ctx.getExternalFilesDir(Environment.DIRECTORY_DOWNLOADS), "Passeios")
        return (dir.listFiles() ?: emptyArray()).sortedByDescending { it.name }
            .map { ArquivoPasseio(it.name, Uri.fromFile(it), it.length()) }
    }
    val lista = mutableListOf<ArquivoPasseio>()
    val col = MediaStore.Downloads.EXTERNAL_CONTENT_URI
    val proj = arrayOf(MediaStore.MediaColumns._ID, MediaStore.MediaColumns.DISPLAY_NAME, MediaStore.MediaColumns.SIZE)
    try {
        ctx.contentResolver.query(
            col, proj, "${MediaStore.MediaColumns.RELATIVE_PATH} LIKE ?",
            arrayOf("%" + Passeio.PASTA + "%"), "${MediaStore.MediaColumns.DISPLAY_NAME} DESC",
        )?.use { c ->
            while (c.moveToNext()) {
                lista += ArquivoPasseio(c.getString(1), ContentUris.withAppendedId(col, c.getLong(0)), c.getLong(2))
            }
        }
    } catch (e: Exception) { android.util.Log.w("Telas", "listar passeios: $e") }
    return lista
}

private fun compartilharArquivo(ctx: Context, a: ArquivoPasseio) {
    val i = Intent(Intent.ACTION_SEND).apply {
        type = if (a.nome.endsWith(".csv")) "text/csv" else "text/plain"
        putExtra(Intent.EXTRA_STREAM, a.uri)
        putExtra(Intent.EXTRA_SUBJECT, a.nome)
        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
    }
    try { ctx.startActivity(Intent.createChooser(i, "Compartilhar ${a.nome}")) }
    catch (e: Exception) { Toast.makeText(ctx, "Não consegui: ${e.message}", Toast.LENGTH_LONG).show() }
}

private fun abrirArquivo(ctx: Context, a: ArquivoPasseio) {
    val i = Intent(Intent.ACTION_VIEW).apply {
        setDataAndType(a.uri, if (a.nome.endsWith(".csv")) "text/csv" else "text/plain")
        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
    }
    try { ctx.startActivity(i) }
    catch (e: Exception) { Toast.makeText(ctx, "Nenhum app para abrir este arquivo", Toast.LENGTH_LONG).show() }
}

@Composable
private fun JanelaPasseios(fechar: () -> Unit) {
    val ctx = LocalContext.current
    val prefs = ctx.getSharedPreferences("s16", Context.MODE_PRIVATE)
    val p by Passeio.estado.collectAsState()
    val pedido by Passeio.pedido.collectAsState()
    var gravar by remember { mutableStateOf(prefs.getBoolean(Passeio.PREF_GRAVAR, true)) }
    var terminal by remember { mutableStateOf(prefs.getBoolean(Passeio.PREF_TERMINAL, true)) }
    var arquivos by remember { mutableStateOf(listarPasseios(ctx)) }
    var agora by remember { mutableStateOf(System.currentTimeMillis()) }
    LaunchedEffect(p.gravando) {                                 // um passeio fechou: aparece na lista
        kotlinx.coroutines.delay(800); arquivos = listarPasseios(ctx)
    }
    LaunchedEffect(Unit) { while (true) { agora = System.currentTimeMillis(); kotlinx.coroutines.delay(1_000) } }
    Dialog(onDismissRequest = fechar, properties = DialogProperties(usePlatformDefaultWidth = false)) {
        Surface(Modifier.fillMaxSize(), color = Fundo) {
            Column(Modifier.fillMaxSize().safeDrawingPadding().padding(12.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Passeios", fontSize = 20.sp, fontWeight = FontWeight.Bold, color = Texto, modifier = Modifier.weight(1f))
                    OutlinedButton(onClick = fechar) { Text("Fechar") }
                }
                Secao(if (p.gravando) "Gravando agora" else "Gravador") {
                    if (p.gravando) {
                        val s = ((agora - p.inicio) / 1000).coerceAtLeast(0)
                        Text(p.nome, color = Texto, fontFamily = FontFamily.Monospace, fontSize = 12.sp)
                        Text("%d:%02d:%02d · %.2f km · %d linhas · %s".format(
                            s / 3600, s / 60 % 60, s % 60, p.km, p.linhas, if (p.gps) "GPS ok" else "sem GPS"), color = Texto)
                        if (p.economia) Text("Economia de energia ligada: o GPS pode falhar com a tela apagada.",
                            color = Laranja, fontSize = 13.sp)
                        if (p.semDadosDesde > 0) {
                            val m = (agora - p.semDadosDesde) / 60_000
                            Text("Pausado: sem dados da roda há $m min. Continua neste arquivo quando ela voltar.",
                                color = Laranja, fontSize = 13.sp)
                        }
                        Botao("Parar a gravação") { Passeio.fecharAgora() }
                    } else if (pedido) {
                        Text("Começa assim que a roda mandar dados.", color = Laranja, fontSize = 13.sp)
                        Botao("Cancelar") { Passeio.pedido.value = false }
                    } else {
                        Text(if (gravar) "Começa sozinho quando a roda manda dados."
                             else "Gravação automática desligada.", color = Apagado, fontSize = 13.sp)
                        Text("Depois de começar, segue no mesmo arquivo até você parar, mesmo que a roda desligue no meio " +
                            "(fecha sozinho só depois de 6 h sem dados).", color = Apagado, fontSize = 12.sp)
                        Botao("Gravar agora") { Passeio.gravarAgora() }
                    }
                    LinhaSwitch("Gravar passeios sozinho", gravar) { gravar = it; prefs.edit().putBoolean(Passeio.PREF_GRAVAR, it).apply() }
                    LinhaSwitch("Guardar o terminal do C3 junto", terminal) { terminal = it; prefs.edit().putBoolean(Passeio.PREF_TERMINAL, it).apply() }
                    Text("Ficam em Downloads/S16/Passeios. O .csv tem as colunas do EUC World (abre no eucviewer.ried.no) " +
                        "mais PWM, piscas, freio e os carros do radar; o _c3.txt é o terminal do C3.", color = Apagado, fontSize = 12.sp)
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Gravados (${arquivos.size})", color = Apagado, fontSize = 13.sp, modifier = Modifier.weight(1f))
                    TextButton(onClick = { arquivos = listarPasseios(ctx) }) { Text("Atualizar") }
                }
                LazyColumn(Modifier.fillMaxWidth().weight(1f), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                    items(arquivos) { a ->
                        Card(colors = CardDefaults.cardColors(containerColor = Painel), modifier = Modifier.fillMaxWidth()) {
                            Column(Modifier.padding(10.dp)) {
                                Text(a.nome, color = Texto, fontSize = 13.sp, fontFamily = FontFamily.Monospace)
                                Row(verticalAlignment = Alignment.CenterVertically) {
                                    Text("%.0f KB".format(a.bytes / 1024.0), color = Apagado, fontSize = 12.sp, modifier = Modifier.weight(1f))
                                    TextButton(onClick = { abrirArquivo(ctx, a) }) { Text("Abrir") }
                                    TextButton(onClick = { compartilharArquivo(ctx, a) }) { Text("Compartilhar") }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

// ---------------- radar Varia (pelo C3): situacao + bipe no celular ----------------
@Composable
private fun SecaoRadar(link: C3Link) {
    val ctl by link.controle.collectAsState()
    val carros by link.radar.collectAsState()
    val total by link.radarTotal.collectAsState()
    val prefs = LocalContext.current.getSharedPreferences("s16", android.content.Context.MODE_PRIVATE)
    var bipe by remember { mutableStateOf(prefs.getBoolean(C3Link.RadarPrefs.PREF_BIPE, true)) }
    var seg by remember { mutableStateOf(prefs.getInt(C3Link.RadarPrefs.PREF_BIPE_S, 5).toFloat()) }
    var vol by remember { mutableStateOf(prefs.getInt(C3Link.RadarPrefs.PREF_BIPE_VOL, 60).toFloat()) }
    Secao("Radar") {
        val txt = when (ctl.radar) {
            2 -> "Conectado" + if (ctl.radarBat >= 0) " · bateria ${ctl.radarBat}%" else ""
            1 -> "Desligado ou longe"
            3 -> "Pareando..."
            else -> "Nenhum radar (no Terminal: radar parear)"
        }
        Text(txt, color = if (ctl.radar == 2) Texto else Apagado)
        if (ctl.radar == 2) {
            if (total == 0) Text("Pista livre", color = Apagado, fontSize = 13.sp)
            carros.forEach { c ->
                val s = c.segundos
                Text("${c.dist} m · chegando a ${c.vel} km/h" + (if (s != null) " · %.0f s".format(s) else ""),
                    color = if (s != null && s <= seg) Laranja else Texto, fontSize = 14.sp)
            }
            if (total > carros.size) Text("+${total - carros.size}", color = Apagado, fontSize = 13.sp)
        }
        LinhaSwitch("Bipe no celular (comunicador) quando um veículo estiver chegando", bipe) {
            bipe = it; prefs.edit().putBoolean(C3Link.RadarPrefs.PREF_BIPE, it).apply()
        }
        Text("Avisar quando faltar ${seg.roundToInt()} s para ele chegar em você (1 bipe; 2 se vier a 40 km/h ou mais)",
            color = Apagado, fontSize = 13.sp)
        Slider(value = seg, onValueChange = { seg = it }, valueRange = 2f..10f, steps = 7,
            onValueChangeFinished = { prefs.edit().putInt(C3Link.RadarPrefs.PREF_BIPE_S, seg.roundToInt()).apply() })
        Text("Volume do bipe: ${vol.roundToInt()}%", color = Apagado, fontSize = 13.sp)
        Slider(value = vol, onValueChange = { vol = it }, valueRange = 10f..100f, steps = 8,
            onValueChangeFinished = { prefs.edit().putInt(C3Link.RadarPrefs.PREF_BIPE_VOL, vol.roundToInt()).apply() })
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Botao("Testar 1 bipe", Modifier.weight(1f)) { link.bipe(1) }
            Botao("Testar 2 bipes", Modifier.weight(1f)) { link.bipe(2) }
        }
    }
}
