package io.github.damirusnik.tc2

import android.app.Activity
import android.app.AlertDialog
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.ContentValues
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.res.Configuration
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbManager
import android.os.Build
import android.os.Bundle
import android.os.Environment
import android.provider.MediaStore
import android.view.Gravity
import android.view.View
import android.view.WindowInsets
import android.view.WindowManager
import android.view.inputmethod.EditorInfo
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import java.io.IOException
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.concurrent.ConcurrentLinkedQueue
import kotlin.math.ceil

/** Parts of the app that the program in the device has no code for, and a line about it. `name` is its answer to i; the trials in RAM are called ram1, ram2, ram4, ram8 */
fun missing(name: String): Pair<Set<String>, String> {
    val p = Regex(" ram(\\d+)").find(name)?.groupValues?.get(1)?.toInt() ?: return emptySet<String>() to ""
    val off = listOf(Triple(tr("scope", "Oszilloskop", "осциллографа"), "signal spectrum run t- time t+ v- volt v+ ac x10 edge l+ l- p+ p- home", 13), Triple(tr("tester", "Bauteiltester", "тестера"), "tester", 2), Triple(tr("autoset", "Autoset", "автонастройки"), "auto", 1),
        Triple(tr("trigger modes", "Triggerarten", "режимов запуска"), "mode", 4), Triple(tr("calibration", "Abgleich", "калибровки"), "zero", 1), Triple(tr("recording", "Aufzeichnung", "записи"), "rec", 8)).filter { p and it.third == 0 }
    return off.flatMap { it.second.split(" ") }.toSet() to if (off.isEmpty()) "" else tr("Trial program $p has no ", "Testprogramm $p hat nicht: ", "Пробная программа $p: в ней нет ") + off.joinToString { it.first }
}

class MainActivity : Activity() {
    private lateinit var plot: PlotView
    private lateinit var status: TextView
    private val b = HashMap<String, TextView>()
    private val jobs = ConcurrentLinkedQueue<(Tc2) -> Unit>()
    private val keys = StringBuffer()
    @Volatile private var worker: Thread? = null
    @Volatile private var pipe: Pipe? = null
    @Volatile private var recording = false
    private var batMv = 0
    @Volatile private var program = ""                                       // what the device calls itself; the trials in RAM are called ram1, ram2, ram4, ram8
    private var want = -1                                                    // the mode asked for, until the device is there
    private val dp get() = resources.displayMetrics.density
    private val usb get() = getSystemService(Context.USB_SERVICE) as UsbManager

    private val receiver = object : BroadcastReceiver() {
        override fun onReceive(c: Context, i: Intent) {
            if (i.action == UsbManager.ACTION_USB_DEVICE_DETACHED) { if (find() == null) lost(tr("The cable is unplugged", "Kabel abgezogen", "Кабель отключён")) } else look()
        }
    }

    override fun onCreate(s: Bundle?) {
        super.onCreate(s); setLang(resources.configuration.locales[0].language); window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        plot = PlotView(this); status = TextView(this).apply { setTextColor(PlotView.DIM); textSize = 12f; setPadding((8 * dp).toInt(), (4 * dp).toInt(), (8 * dp).toInt(), (4 * dp).toInt()); maxLines = 2 }
        build()
        val f = IntentFilter(PERMISSION).apply { addAction(UsbManager.ACTION_USB_DEVICE_DETACHED) }
        if (Build.VERSION.SDK_INT >= 33) registerReceiver(receiver, f, RECEIVER_NOT_EXPORTED) else @Suppress("UnspecifiedRegisterReceiverFlag") registerReceiver(receiver, f)
    }
    override fun onStart() { super.onStart(); look() }
    override fun onNewIntent(i: Intent) { super.onNewIntent(i); look() }
    override fun onStop() { super.onStop(); if (!recording) stop() }
    override fun onDestroy() { stop(); unregisterReceiver(receiver); super.onDestroy() }
    override fun onConfigurationChanged(c: Configuration) { super.onConfigurationChanged(c); build() }

    /* ---------- screen ---------- */
    private fun button(name: String, text: String, wide: Float = 1f, tap: (() -> Unit)?) = key(text, wide, tap).also { b[name] = it }
    private fun key(text: String, wide: Float = 1f, tap: (() -> Unit)?): TextView = TextView(this).apply {
        this.text = text; textSize = 15f; gravity = Gravity.CENTER; setTextColor(PlotView.INK); minHeight = (44 * dp).toInt(); maxLines = 1; layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, wide).apply { val m = (2 * dp).toInt(); setMargins(m, m, m, m) }
        if (tap == null) textSize = 13f else { look(this, false); setOnClickListener { tap() } }
    }
    private fun look(v: TextView, on: Boolean) { v.background = GradientDrawable().apply { cornerRadius = 6 * dp; setColor(if (on) 0xFF185AC8.toInt() else 0xFF16202A.toInt()) } }
    private fun row(vararg v: View) = LinearLayout(this).apply { v.forEach { addView(it) } }
    fun build() {
        (plot.parent as? LinearLayout)?.removeView(plot); (status.parent as? LinearLayout)?.removeView(status); b.clear()
        val side = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; setPadding((4 * dp).toInt(), (2 * dp).toInt(), (4 * dp).toInt(), (4 * dp).toInt())
            addView(row(button("signal", tr("Signal", "Signal", "Сигнал")) { view(PlotView.Kind.SIGNAL) }, button("spectrum", tr("Spectrum", "Spektrum", "Спектр")) { view(PlotView.Kind.SPECTRUM) }, button("tester", tr("Tester", "Tester", "Тестер")) { view(PlotView.Kind.TESTER) }))
            addView(row(button("run", tr("Stop", "Stopp", "Стоп")) { keys.append('_') }, button("auto", tr("Autoset", "Autoset", "Авто")) { keys.append('a') }, button("more", tr("More", "Mehr", "Ещё")) { if (recording) recording = false else more() }))
            addView(row(button("t-", "−") { keys.append('<') }, button("time", "", 1.7f, null), button("t+", "+") { keys.append('>') }, button("v-", "−") { keys.append('+') }, button("volt", "", 1.5f, null), button("v+", "+") { keys.append('-') }))
            addView(row(button("ac", "AC") { keys.append('c') }, button("x10", "X1") { keys.append('x') }, button("mode", tr("AUTO", "AUTO", "АВТО")) { keys.append('r') }, button("edge", tr("Rising", "Steigend", "Фронт")) { keys.append('e') }))
            addView(row(button("l+", tr("Trig ▲", "Trig ▲", "Ур ▲")) { keys.append('H') }, button("l-", tr("Trig ▼", "Trig ▼", "Ур ▼")) { keys.append('J') }, button("p+", tr("Pos ▲", "Pos ▲", "Луч ▲")) { keys.append('P') }, button("p-", tr("Pos ▼", "Pos ▼", "Луч ▼")) { keys.append('O') }, button("home", "0") { keys.append('h') }))
        }
        val wide = resources.configuration.orientation == Configuration.ORIENTATION_LANDSCAPE
        val root = LinearLayout(this).apply {
            orientation = if (wide) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL; setBackgroundColor(PlotView.BG)
            val left = LinearLayout(context).apply { orientation = LinearLayout.VERTICAL; addView(plot, LinearLayout.LayoutParams(-1, 0, 1f)); addView(status, LinearLayout.LayoutParams(-1, -2)) }
            addView(left, if (wide) LinearLayout.LayoutParams(0, -1, 1f) else LinearLayout.LayoutParams(-1, 0, 1f)); addView(side, if (wide) LinearLayout.LayoutParams((320 * dp).toInt(), -2) else LinearLayout.LayoutParams(-1, -2))
            setOnApplyWindowInsetsListener { v, i -> if (Build.VERSION.SDK_INT >= 30) { val s = i.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout()); v.setPadding(s.left, s.top, s.right, s.bottom) } else @Suppress("DEPRECATION") v.setPadding(i.systemWindowInsetLeft, i.systemWindowInsetTop, i.systemWindowInsetRight, i.systemWindowInsetBottom); i }
        }
        setContentView(root); tabs(); enable(); plot.capture?.let { labels(it.info) }
    }
    private fun tabs() { look(b["signal"]!!, plot.kind == PlotView.Kind.SIGNAL); look(b["spectrum"]!!, plot.kind == PlotView.Kind.SPECTRUM); look(b["tester"]!!, plot.kind == PlotView.Kind.TESTER) }
    /** in the tester the keys of the device itself count */
    private fun enable() {
        val off = missing(program).first; val keys = plot.kind != PlotView.Kind.TESTER
        for ((n, v) in b) { val on = n == "more" || !recording && n !in off && (keys || n in setOf("signal", "spectrum", "tester")); v.isEnabled = on; v.alpha = if (on) 1f else .3f }
        b["more"]?.let { it.text = if (recording) tr("Stop rec.", "Rec-Stopp", "Стоп записи") else tr("More", "Mehr", "Ещё"); look(it, recording) }
    }
    private fun view(k: PlotView.Kind) {
        if (k != PlotView.Kind.TESTER && plot.capture?.info?.mode == 2) return say(tr("To leave the tester switch the device off and on with its POWER key", "Den Bauteiltester verlässt man am Gerät: mit POWER aus- und einschalten", "Из тестера выходят на приборе: выключите и включите его кнопкой POWER"))
        val change = (k == PlotView.Kind.TESTER) != (plot.kind == PlotView.Kind.TESTER); plot.kind = k; tabs()
        if (change) { want = if (k == PlotView.Kind.TESTER) 2 else 1; val m = want; jobs.add { it.mode(m) } }
        enable()
    }
    private fun labels(i: Info) {
        b["run"]?.let { it.text = if (i.run) tr("Stop", "Stopp", "Стоп") else tr("Run", "Start", "Пуск"); look(it, !i.run) }; b["time"]?.text = unit(i.tbUs * 1e-6, "s"); b["volt"]?.text = unit(i.voltDiv, "V"); b["ac"]?.text = if (i.ac) "AC" else "DC"; b["x10"]?.let { it.text = if (i.x10) "X10" else "X1"; look(it, i.x10) }
        b["mode"]?.text = arrayOf(tr("AUTO", "AUTO", "АВТО"), tr("NORM", "NORM", "НОРМ"), tr("SINGLE", "EINZEL", "ОДИН"))[i.trigMode.coerceIn(0, 2)]; b["edge"]?.text = if (i.fall) tr("Falling", "Fallend", "Спад") else tr("Rising", "Steigend", "Фронт")
    }
    fun show(c: Capture) {
        plot.capture = c.after(plot.capture); labels(c.info); batMv = c.info.batMv
        if (c.info.mode == want) want = -1
        if (want < 0 && c.info.mode != 0 && (c.info.mode == 2) != (plot.kind == PlotView.Kind.TESTER)) { plot.kind = if (c.info.mode == 2) PlotView.Kind.TESTER else PlotView.Kind.SIGNAL; tabs(); enable() }      // changed on the device
    }
    fun show(raw: ByteArray) { if (plot.page.draw(raw)) { plot.pageSeen = true; plot.invalidate(); say(plot.page.texts(raw).joinToString("  ")) } }
    private fun say(t: String) { status.text = t }
    private fun more() {
        val off = missing(program).first
        val items = listOf<Triple<String, String, () -> Unit>>(Triple("", tr("Generator…", "Generator…", "Генератор…"), ::generator), Triple("rec", tr("Recording without gaps…", "Aufzeichnung ohne Lücken…", "Запись без пропусков…"), ::record), Triple("", tr("Save the capture (CSV)", "Messwerte speichern (CSV)", "Сохранить снимок (CSV)"), ::table), Triple("", tr("Save the picture", "Bild speichern", "Сохранить картинку"), ::picture), Triple("zero", tr("Zero calibration…", "Nullabgleich…", "Калибровка нуля…"), ::zero)).filter { it.first !in off }
        AlertDialog.Builder(this).setItems(items.map { it.second }.toTypedArray()) { _, k -> items[k].third() }.show()
    }
    /** two numbers side by side, with − and + (hold to go on); the keyboard must not cover the rest of the dialog when the phone lies on its side */
    private fun ask(title: String, a: String, av: Int, steps: Iterable<Int>, c: String, cv: Int, steps2: Iterable<Int>, ok: (Int, Int) -> Unit) {
        if (worker == null) return say(tr("The device is not connected", "Kein Gerät angeschlossen", "Прибор не подключён"))
        fun field(v: Int) = EditText(this).apply { inputType = android.text.InputType.TYPE_CLASS_NUMBER; imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI or EditorInfo.IME_FLAG_NO_FULLSCREEN; gravity = Gravity.CENTER; setSelectAllOnFocus(true); setText("$v"); layoutParams = LinearLayout.LayoutParams(0, -2, 1.2f) }
        fun step(t: String, e: EditText, l: Iterable<Int>, up: Boolean): View {
            fun go() { val n = e.text.toString().toIntOrNull() ?: l.first(); e.setText("${if (up) l.firstOrNull { it > n } ?: l.last() else l.lastOrNull { it < n } ?: l.first()}") }
            return key(t) { go() }.apply { setOnLongClickListener { object : Runnable { override fun run() { if (isPressed) { go(); postDelayed(this, 70) } } }.run(); true } }
        }
        fun column(t: String, e: EditText, l: Iterable<Int>) = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; gravity = Gravity.BOTTOM; layoutParams = LinearLayout.LayoutParams(0, -1, 1f); val m = (6 * dp).toInt(); setPadding(m, 0, m, 0)
            addView(TextView(context).apply { text = t; setTextColor(PlotView.DIM); gravity = Gravity.CENTER }); addView(row(step("−", e, l, false), e, step("+", e, l, true)))
        }
        val x = field(av); val y = field(cv); val pad = (10 * dp).toInt(); val v = row(column(a, x, steps), column(c, y, steps2)).apply { setPadding(pad, pad, pad, 0) }
        AlertDialog.Builder(this).setTitle(title).setView(ScrollView(this).apply { addView(v) }).setNegativeButton(tr("Cancel", "Abbrechen", "Отмена"), null).setPositiveButton("OK") { _, _ -> val p = x.text.toString().toIntOrNull(); val q = y.text.toString().toIntOrNull(); if (p != null && q != null) ok(p, q) else say(tr("Numbers only", "Nur Zahlen", "Нужны числа")) }.show()
    }
    private fun generator() = ask(tr("Generator, 5 V", "Generator, 5 V", "Генератор, 5 В"), tr("Frequency, kHz (1–80)", "Frequenz, kHz (1–80)", "Частота, кГц (1–80)"), plot.capture?.info?.khz ?: 1, 1..80, tr("Duty, % (0–100)", "Tastgrad, % (0–100)", "Заполнение, % (0–100)"), plot.capture?.info?.dutyOut ?: 50, 0..100 step 5) { f, d ->
        if (f in 1..80 && d in 0..100) { jobs.add { it.generator(f, d) }; say(tr("Generator: $f kHz, $d %", "Generator: $f kHz, $d %", "Генератор: $f кГц, $d %")) } else say(tr("Generator: 1 to 80 kHz, 0 to 100 %", "Generator: 1 bis 80 kHz, 0 bis 100 %", "Генератор: от 1 до 80 кГц, от 0 до 100 %"))
    }
    private fun record() {
        ask(tr("Recording without gaps", "Aufzeichnung ohne Lücken", "Запись без пропусков"), tr("Length, s (1–120)", "Dauer, s (1–120)", "Длительность, с (1–120)"), 10, listOf(1, 2, 5, 10, 20, 30, 60, 120), tr("Rate, kS/s (36–530)", "Rate, kS/s (36–530)", "Отсчётов, тыс./с (36–530)"), 143, Tc2.RATES.map { ceil(it.first / 1000).toInt() }.filter { it in 36..530 }.distinct().sorted()) { s, f ->
            if (s !in 1..120 || f !in 36..530) { say(tr("1 to 120 s, 36 to 530 kS/s", "1 bis 120 s, 36 bis 530 kS/s", "От 1 до 120 с, от 36 до 530 тыс. отсчётов/с")); return@ask }
            recording = true; enable(); say(tr("Recording…", "Aufzeichnung…", "Запись…")); jobs.add { d ->
                try {
                    val r = d.record(s.toDouble(), f) { p -> runOnUiThread { say(tr("Recording", "Aufzeichnung", "Запись") + ": ${(p * 100).toInt()} %") }; recording }
                    val n = save("wav", "audio/x-wav", Tc2.wav(r)); runOnUiThread { say("$n: ${num(r.volts.size / r.rate, 2)} " + tr("s", "s", "с") + ", ${num(r.rate / 1000, 1)} " + tr("kS/s, full scale ", "kS/s, Vollausschlag ", "тыс. отсчётов/с, полная шкала ") + unit(r.fullScale, "V") + if (r.error == 1) tr(". Stopped: too fast for this phone, take a lower rate", ". Abgebrochen: zu schnell für das Telefon, kleinere Rate nehmen", ". Остановлено: телефон не успевает, возьмите частоту ниже") else "") }
                } finally { recording = false; runOnUiThread { enable() } }
            }
        }
    }
    private fun table() { val c = plot.capture; if (c == null || c.volts.isEmpty()) return say(tr("No capture of a signal", "Kein Signal erfasst", "Снимка сигнала нет")); say(save("csv", "text/csv", Tc2.csv(c.info.rate.toDouble(), c.volts).toByteArray())) }
    private fun picture() { val m = Bitmap.createBitmap(plot.width, plot.height, Bitmap.Config.ARGB_8888); plot.draw(Canvas(m)); val o = java.io.ByteArrayOutputStream(); m.compress(Bitmap.CompressFormat.PNG, 100, o); say(save("png", "image/png", o.toByteArray())) }
    private fun zero() { AlertDialog.Builder(this).setMessage(tr("Take the probe off the signal. The calibration takes about 3 seconds.", "Tastkopf vom Signal nehmen. Der Abgleich dauert etwa 3 Sekunden.", "Снимите щуп с сигнала. Калибровка займёт около 3 секунд.")).setNegativeButton(tr("Cancel", "Abbrechen", "Отмена"), null).setPositiveButton(tr("Start", "Start", "Начать")) { _, _ -> say(tr("Zero calibration…", "Nullabgleich…", "Калибровка нуля…")); jobs.add { val ok = it.zero(); runOnUiThread { say(if (ok) tr("Zero calibration: done", "Nullabgleich: fertig", "Калибровка нуля: готово") else tr("Failed: there is a signal at the input", "Fehler: am Eingang liegt ein Signal", "Не вышло: на входе есть сигнал")) } } }.show() }
    /** into Downloads/TC2; the name or what went wrong */
    private fun save(ext: String, type: String, d: ByteArray): String {
        val n = "tc2-" + SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(Date()) + "." + ext
        return try {
            val u = contentResolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, ContentValues().apply { put(MediaStore.MediaColumns.DISPLAY_NAME, n); put(MediaStore.MediaColumns.MIME_TYPE, type); put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/TC2") }) ?: throw IOException(tr("no room for the file", "kein Platz für die Datei", "нет места для файла"))
            (contentResolver.openOutputStream(u) ?: throw IOException(tr("the file did not open", "Datei ließ sich nicht öffnen", "файл не открылся"))).use { it.write(d) }; tr("Downloads", "Downloads", "Загрузки") + "/TC2/$n"
        } catch (e: Exception) { tr("Not saved: ", "Nicht gespeichert: ", "Не сохранилось: ") + e.message }
    }

    /* ---------- cable ---------- */
    private fun find(): UsbDevice? = usb.deviceList.values.firstOrNull { it.vendorId == 0x1209 && it.productId == 1 }
    private fun look() {
        if (worker != null) return
        val d = find() ?: return lost(tr("Connect the device with a USB cable", "Gerät mit USB-Kabel anschließen", "Подключите прибор кабелем USB"))
        if (!usb.hasPermission(d)) { say(tr("Allow the access to the device", "Zugriff auf das Gerät erlauben", "Разрешите доступ к прибору")); usb.requestPermission(d, PendingIntent.getBroadcast(this, 0, Intent(PERMISSION).setPackage(packageName), PendingIntent.FLAG_MUTABLE)); return }
        work { UsbPipe(usb, d) }
    }
    private fun lost(t: String) { stop(); plot.capture = null; plot.hint = t; program = ""; enable(); say("") }
    private fun stop() { worker = null; pipe?.close(); pipe = null }
    /** everything that talks to the device runs here, one thing after the other */
    fun work(open: () -> Pipe) {
        var t: Thread? = null
        t = Thread({
            var fails = 0
            while (worker === t) {
                try {
                    val p = open(); pipe = p; val d = Tc2(p); p.drain(); val name = d.name(); program = name; if (" ram16" in name) throw IOException(tr("trial program 16 is in the device, it is for PulseView", "im Gerät läuft Testprogramm 16, es ist für PulseView", "в приборе пробная программа 16, она для PulseView")); runOnUiThread { enable(); say(missing(name).second.ifEmpty { name.substringBefore(" resets") }) }
                    var seen = 0; var last = -1; var state = -1; var first = true; fails = 0
                    while (worker === t) {
                        val j = jobs.poll(); if (j != null) { j(d); continue }
                        val k = keys.toString().take(16); keys.delete(0, k.length); val c = d.data(k); val m = c.info.mode
                        if (m == 0 && first) { first = false; d.mode(if (plot.kind == PlotView.Kind.TESTER) 2 else 1); continue }     // it starts with its menu; opened later, the menu stays
                        if (m == 2) { val (n, raw) = d.page(seen); if (raw != null) { seen = n; runOnUiThread { show(raw) } }; Thread.sleep(100) } else if (c.info.seq == last && k.isEmpty()) Thread.sleep(20)
                        val now = (if (c.info.run) 1 else 0) + (if (c.info.waiting) 2 else 0) + (if (c.info.held) 4 else 0)
                        if (c.info.seq != last || now != state || k.isNotEmpty() || m == 2) { last = c.info.seq; state = now; val done = java.util.concurrent.CountDownLatch(1); runOnUiThread { show(c); done.countDown() }; done.await(200, java.util.concurrent.TimeUnit.MILLISECONDS) }
                    }
                } catch (e: IOException) {
                    pipe?.close(); pipe = null; if (worker !== t) return@Thread
                    runOnUiThread { say(tr("No link: ", "Keine Verbindung: ", "Нет связи: ") + e.message) }; if (++fails > 5) { worker = null; runOnUiThread { lost(tr("No link to the device. Unplug the cable and plug it in again", "Keine Verbindung. Kabel abziehen und wieder anstecken", "Нет связи с прибором. Отключите и подключите кабель")) } } else Thread.sleep(700)
                } catch (e: InterruptedException) { return@Thread }
            }
        }, "tc2"); worker = t; t.start()
    }
    companion object { const val PERMISSION = "io.github.damirusnik.tc2.USB_PERMISSION" }
}
