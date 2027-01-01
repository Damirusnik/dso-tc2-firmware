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
import android.widget.EditText
import android.widget.LinearLayout
import android.widget.TextView
import java.io.IOException
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import java.util.concurrent.ConcurrentLinkedQueue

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
            if (i.action == UsbManager.ACTION_USB_DEVICE_DETACHED) { if (find() == null) lost("Кабель отключён") } else look()
        }
    }

    override fun onCreate(s: Bundle?) {
        super.onCreate(s); window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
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
    private fun button(name: String, text: String, wide: Float = 1f, tap: (() -> Unit)?): TextView = TextView(this).apply {
        this.text = text; textSize = 15f; gravity = Gravity.CENTER; setTextColor(PlotView.INK); minHeight = (44 * dp).toInt(); maxLines = 1; layoutParams = LinearLayout.LayoutParams(0, LinearLayout.LayoutParams.WRAP_CONTENT, wide).apply { val m = (2 * dp).toInt(); setMargins(m, m, m, m) }
        if (tap == null) textSize = 13f else { look(this, false); setOnClickListener { tap() } }; b[name] = this
    }
    private fun look(v: TextView, on: Boolean) { v.background = GradientDrawable().apply { cornerRadius = 6 * dp; setColor(if (on) 0xFF185AC8.toInt() else 0xFF16202A.toInt()) } }
    private fun row(vararg v: View) = LinearLayout(this).apply { v.forEach { addView(it) } }
    fun build() {
        (plot.parent as? LinearLayout)?.removeView(plot); (status.parent as? LinearLayout)?.removeView(status); b.clear()
        val side = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; setPadding((4 * dp).toInt(), (2 * dp).toInt(), (4 * dp).toInt(), (4 * dp).toInt())
            addView(row(button("signal", "Сигнал") { view(PlotView.Kind.SIGNAL) }, button("spectrum", "Спектр") { view(PlotView.Kind.SPECTRUM) }, button("tester", "Тестер") { view(PlotView.Kind.TESTER) }))
            addView(row(button("run", "Стоп") { keys.append('_') }, button("auto", "Авто") { keys.append('a') }, button("more", "Ещё") { more() }))
            addView(row(button("t-", "−") { keys.append('<') }, button("time", "", 1.7f, null), button("t+", "+") { keys.append('>') }, button("v-", "−") { keys.append('+') }, button("volt", "", 1.5f, null), button("v+", "+") { keys.append('-') }))
            addView(row(button("ac", "AC") { keys.append('c') }, button("x10", "X1") { keys.append('x') }, button("mode", "АВТО") { keys.append('r') }, button("edge", "Фронт") { keys.append('e') }))
            addView(row(button("l+", "Ур ▲") { keys.append('H') }, button("l-", "Ур ▼") { keys.append('J') }, button("p+", "Луч ▲") { keys.append('P') }, button("p-", "Луч ▼") { keys.append('O') }, button("home", "0") { keys.append('h') }))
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
    private fun enable() { val on = plot.kind != PlotView.Kind.TESTER; for ((n, v) in b) if (n !in setOf("signal", "spectrum", "tester", "more")) { v.isEnabled = on; v.alpha = if (on) 1f else .3f } }
    private fun view(k: PlotView.Kind) {
        if (k != PlotView.Kind.TESTER && plot.capture?.info?.mode == 2) return say("Из тестера выходят на приборе: выключите и включите его кнопкой POWER")
        val change = (k == PlotView.Kind.TESTER) != (plot.kind == PlotView.Kind.TESTER); plot.kind = k; tabs()
        if (change) { want = if (k == PlotView.Kind.TESTER) 2 else 1; val m = want; jobs.add { it.mode(m) } }
        enable()
    }
    private fun labels(i: Info) {
        b["run"]?.let { it.text = if (i.run) "Стоп" else "Пуск"; look(it, !i.run) }; b["time"]?.text = unit(i.tbUs * 1e-6, "с"); b["volt"]?.text = unit(i.voltDiv, "В"); b["ac"]?.text = if (i.ac) "AC" else "DC"; b["x10"]?.let { it.text = if (i.x10) "X10" else "X1"; look(it, i.x10) }
        b["mode"]?.text = arrayOf("АВТО", "НОРМ", "ОДИН")[i.trigMode.coerceIn(0, 2)]; b["edge"]?.text = if (i.fall) "Спад" else "Фронт"
    }
    fun show(c: Capture) {
        plot.capture = c.after(plot.capture); labels(c.info); batMv = c.info.batMv
        if (c.info.mode == want) want = -1
        if (want < 0 && c.info.mode != 0 && (c.info.mode == 2) != (plot.kind == PlotView.Kind.TESTER)) { plot.kind = if (c.info.mode == 2) PlotView.Kind.TESTER else PlotView.Kind.SIGNAL; tabs(); enable() }      // changed on the device
    }
    fun show(raw: ByteArray) { if (plot.page.draw(raw)) { plot.pageSeen = true; plot.invalidate(); say(plot.page.texts(raw).joinToString("  ")) } }
    private fun say(t: String) { status.text = t }
    private fun more() {
        val items = arrayOf("Генератор…", "Запись без пропусков…", "Сохранить снимок (CSV)", "Сохранить картинку", "Калибровка нуля…")
        AlertDialog.Builder(this).setItems(items) { _, k -> when (k) { 0 -> generator(); 1 -> record(); 2 -> table(); 3 -> picture(); 4 -> zero() } }.show()
    }
    private fun ask(title: String, a: String, av: String, c: String, cv: String, ok: (Int, Int) -> Unit) {
        fun field(hint: String, v: String) = EditText(this).apply { inputType = android.text.InputType.TYPE_CLASS_NUMBER; setText(v); this.hint = hint }
        fun label(t: String) = TextView(this).apply { text = t; setTextColor(PlotView.DIM) }
        val x = field(a, av); val y = field(c, cv); val pad = (20 * dp).toInt(); val v = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL; setPadding(pad, pad / 2, pad, 0); addView(label(a)); addView(x); addView(label(c)); addView(y) }
        AlertDialog.Builder(this).setTitle(title).setView(v).setNegativeButton("Отмена", null).setPositiveButton("OK") { _, _ -> val p = x.text.toString().toIntOrNull(); val q = y.text.toString().toIntOrNull(); if (p != null && q != null) ok(p, q) else say("Нужны числа") }.show()
    }
    private fun generator() = ask("Генератор, 5 В", "Частота, кГц (1–80)", "${plot.capture?.info?.khz ?: 1}", "Заполнение, % (0–100)", "${plot.capture?.info?.dutyOut ?: 50}") { f, d ->
        if (f in 1..80 && d in 0..100) { jobs.add { it.generator(f, d) }; say("Генератор: $f кГц, $d %") } else say("Генератор: от 1 до 80 кГц, от 0 до 100 %")
    }
    private fun record() {
        if (recording) { recording = false; return }
        if (" ram" in program && " ram8" !in program) return say("В этой пробной программе записи нет, она в программе 8")
        ask("Запись без пропусков", "Длительность, с (1–120)", "10", "Частота выборки, кГц (36–530)", "140") { s, f ->
            if (s !in 1..120 || f !in 36..530) { say("От 1 до 120 с, от 36 до 530 кГц"); return@ask }
            recording = true; jobs.add { d ->
                try {
                    val r = d.record(s.toDouble(), f) { p -> runOnUiThread { say("Запись: ${(p * 100).toInt()} %, «Ещё» → «Запись» останавливает") }; recording }
                    val n = save("wav", "audio/x-wav", Tc2.wav(r)); runOnUiThread { say("$n: ${String.format(Locale.US, "%.2f", r.volts.size / r.rate)} с, ${String.format(Locale.US, "%.1f", r.rate / 1000)} кГц, полная шкала ${unit(r.fullScale, "В")}" + if (r.error == 1) ". Остановлено: телефон не успевает, возьмите частоту ниже" else "") }
                } finally { recording = false }
            }
        }
    }
    private fun table() { val c = plot.capture; if (c == null || c.volts.isEmpty()) return say("Снимка сигнала нет"); say(save("csv", "text/csv", Tc2.csv(c.info.rate.toDouble(), c.volts).toByteArray())) }
    private fun picture() { val m = Bitmap.createBitmap(plot.width, plot.height, Bitmap.Config.ARGB_8888); plot.draw(Canvas(m)); val o = java.io.ByteArrayOutputStream(); m.compress(Bitmap.CompressFormat.PNG, 100, o); say(save("png", "image/png", o.toByteArray())) }
    private fun zero() { AlertDialog.Builder(this).setMessage("Снимите щуп с сигнала. Калибровка займёт около 3 секунд.").setNegativeButton("Отмена", null).setPositiveButton("Начать") { _, _ -> say("Калибровка нуля…"); jobs.add { val ok = it.zero(); runOnUiThread { say(if (ok) "Калибровка нуля: готово" else "Не вышло: на входе есть сигнал") } } }.show() }
    /** into Downloads/TC2; the name or what went wrong */
    private fun save(ext: String, type: String, d: ByteArray): String {
        val n = "tc2-" + SimpleDateFormat("yyyyMMdd-HHmmss", Locale.US).format(Date()) + "." + ext
        return try {
            val u = contentResolver.insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, ContentValues().apply { put(MediaStore.MediaColumns.DISPLAY_NAME, n); put(MediaStore.MediaColumns.MIME_TYPE, type); put(MediaStore.MediaColumns.RELATIVE_PATH, Environment.DIRECTORY_DOWNLOADS + "/TC2") }) ?: throw IOException("нет места для файла")
            (contentResolver.openOutputStream(u) ?: throw IOException("файл не открылся")).use { it.write(d) }; "Загрузки/TC2/$n"
        } catch (e: Exception) { "Не сохранилось: ${e.message}" }
    }

    /* ---------- cable ---------- */
    private fun find(): UsbDevice? = usb.deviceList.values.firstOrNull { it.vendorId == 0x1209 && it.productId == 1 }
    private fun look() {
        if (worker != null) return
        val d = find() ?: return lost("Подключите прибор кабелем USB")
        if (!usb.hasPermission(d)) { say("Разрешите доступ к прибору"); usb.requestPermission(d, PendingIntent.getBroadcast(this, 0, Intent(PERMISSION).setPackage(packageName), PendingIntent.FLAG_MUTABLE)); return }
        work { UsbPipe(usb, d) }
    }
    private fun lost(t: String) { stop(); plot.capture = null; plot.hint = t; say("") }
    private fun stop() { worker = null; pipe?.close(); pipe = null }
    /** everything that talks to the device runs here, one thing after the other */
    fun work(open: () -> Pipe) {
        var t: Thread? = null
        t = Thread({
            var fails = 0
            while (worker === t) {
                try {
                    val p = open(); pipe = p; val d = Tc2(p); p.drain(); val name = d.name(); program = name; if (" ram16" in name) throw IOException("в приборе пробная программа 16, она для PulseView"); runOnUiThread { say(name.substringBefore(" resets")) }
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
                    runOnUiThread { say("Нет связи: ${e.message}") }; if (++fails > 5) { worker = null; runOnUiThread { lost("Нет связи с прибором. Отключите и подключите кабель") } } else Thread.sleep(700)
                } catch (e: InterruptedException) { return@Thread }
            }
        }, "tc2"); worker = t; t.start()
    }
    companion object { const val PERMISSION = "io.github.damirusnik.tc2.USB_PERMISSION" }
}
