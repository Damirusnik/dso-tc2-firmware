package io.github.damirusnik.tc2

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.Path
import android.graphics.RectF
import android.view.MotionEvent
import android.view.View
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.cos
import kotlin.math.exp
import kotlin.math.ln
import kotlin.math.log10
import kotlin.math.max
import kotlin.math.min
import kotlin.math.sin
import kotlin.math.sqrt

class Line(val hz: Double, val volts: Double)
class Spectrum(val step: Double, val rms: DoubleArray, val lines: List<Line>)

/** Hann window, levels in volts rms. The newest power of two of samples. */
fun spectrum(v: DoubleArray, rate: Double): Spectrum? {
    var n = 64; if (v.size < n) return null
    while (n * 2 <= v.size) n *= 2
    val re = DoubleArray(n); val im = DoubleArray(n); val from = (v.size - n) / 2; var mean = 0.0; for (i in 0 until n) mean += v[from + i]; mean /= n
    for (i in 0 until n) re[i] = (v[from + i] - mean) * (.5 - .5 * cos(2 * PI * i / n))
    var j = 0; for (i in 1 until n) { var bit = n shr 1; while (j and bit != 0) { j = j xor bit; bit = bit shr 1 }; j = j xor bit; if (i < j) { val t = re[i]; re[i] = re[j]; re[j] = t } }
    var len = 2
    while (len <= n) {
        for (k in 0 until len / 2) { val wr = cos(-2 * PI * k / len); val wi = sin(-2 * PI * k / len); var i = k
            while (i < n) { val b = i + len / 2; val xr = re[b] * wr - im[b] * wi; val xi = re[b] * wi + im[b] * wr; re[b] = re[i] - xr; im[b] = im[i] - xi; re[i] += xr; im[i] += xi; i += len } }
        len *= 2
    }
    val a = DoubleArray(n / 2) { sqrt(re[it] * re[it] + im[it] * im[it]) / (n / 2.0) * sqrt(2.0) }; val step = rate / n
    val sorted = a.copyOf().also { it.sort() }; val floor = sorted[sorted.size / 2] * 8; val top = (2 until a.size - 1).filter { a[it] > a[it - 1] && a[it] >= a[it + 1] }.sortedByDescending { a[it] }.take(60); val big = ArrayList<Int>(); val lines = ArrayList<Line>()
    for (k in top) {
        if (lines.size == 5 || a[k] <= floor || a[k] < a[top[0]] * 1e-3) break
        if (big.any { val d = abs(it - k).toDouble(); d < 3 || a[k] < 3 * a[it] / (PI * d * (d * d - 1)) }) continue       // the skirt of a larger line
        val l = ln(a[k - 1] + 1e-15); val m = ln(a[k] + 1e-15); val r = ln(a[k + 1] + 1e-15); val q = l - 2 * m + r; val s = if (q == 0.0) 0.0 else (.5 * (l - r) / q).coerceIn(-.5, .5)
        big.add(k); lines.add(Line((k + s) * step, exp(m - .25 * (l - r) * s)))
    }
    return Spectrum(step, a, lines.sortedBy { it.hz })
}

/** The large picture: signal, spectrum or the page of the tester. A finger shows time and volts. */
class PlotView(c: Context) : View(c) {
    enum class Kind { SIGNAL, SPECTRUM, TESTER }
    var kind = Kind.SIGNAL; set(v) { field = v; invalidate() }
    var capture: Capture? = null; set(v) { field = v; invalidate() }
    var hint = tr("Connect the device with a USB cable", "Gerät mit USB-Kabel anschließen", "Подключите прибор кабелем USB"); set(v) { field = v; invalidate() }
    val page = Page(); var pageSeen = false
    private val dp = resources.displayMetrics.density; private val p = Paint(Paint.ANTI_ALIAS_FLAG); private val path = Path(); private val bmp = Bitmap.createBitmap(Page.W, Page.H, Bitmap.Config.ARGB_8888)
    private var fx = -1f; private var fy = -1f
    private var l = 0f; private var t = 0f; private var w = 0f; private var h = 0f

    override fun onTouchEvent(e: MotionEvent): Boolean { if (e.actionMasked == MotionEvent.ACTION_UP) performClick(); val on = e.actionMasked != MotionEvent.ACTION_UP && e.actionMasked != MotionEvent.ACTION_CANCEL; fx = if (on) e.x else -1f; fy = if (on) e.y - 40 * dp else -1f; invalidate(); return true }
    override fun performClick(): Boolean { super.performClick(); return true }

    private fun text(c: Canvas, s: String, x: Float, y: Float, color: Int, size: Float = 11f, align: Paint.Align = Paint.Align.LEFT, bold: Boolean = false): Float { p.style = Paint.Style.FILL; p.color = color; p.textSize = size * dp; p.textAlign = align; p.isFakeBoldText = bold; c.drawText(s, x, y, p); return p.measureText(s) }
    private fun line(c: Canvas, x1: Float, y1: Float, x2: Float, y2: Float, color: Int, wide: Float = 1f) { p.style = Paint.Style.STROKE; p.color = color; p.strokeWidth = wide; c.drawLine(x1, y1, x2, y2, p) }

    override fun onDraw(c: Canvas) {
        c.drawColor(BG); val cap = capture
        if (kind == Kind.TESTER) {
            if (!pageSeen) { text(c, if (cap == null) hint else tr("Waiting for a page of the tester", "Warte auf eine Seite des Testers", "Жду страницу тестера"), width / 2f, height / 2f, DIM, 15f, Paint.Align.CENTER); return }
            bmp.setPixels(page.px, 0, Page.W, 0, 0, Page.W, Page.H); val k = min(width / 320f, height / 240f); val x = (width - 320 * k) / 2; val y = (height - 240 * k) / 2; p.isFilterBitmap = false; c.drawBitmap(bmp, null, RectF(x, y, x + 320 * k, y + 240 * k), p); return
        }
        if (cap == null) { text(c, hint, width / 2f, height / 2f, DIM, 15f, Paint.Align.CENTER); return }
        l = 50 * dp; t = (38 * rows() + 2) * dp; w = width - l - 14 * dp; h = height - t - 20 * dp
        if (kind == Kind.SIGNAL) signal(c, cap) else lines(c, cap)
    }
    /** every number has a place of its own, as wide as the longest one: nothing moves when a value changes. Two rows if eight do not fit side by side */
    private fun columns(): Int { p.textSize = 15 * dp; p.isFakeBoldText = true; return (width / (p.measureText(tr("-88.8 mV", "-88,8 mV", "-88,8 мкВ")) + 8 * dp)).toInt().coerceIn(1, 8).let { if (it in 4..7) 4 else it } }
    private fun rows() = if (columns() < 8) 2 else 1
    private fun numbers(c: Canvas, items: List<Pair<String, String>>) {
        val n = columns(); val r = rows()
        for ((k, q) in items.take(n * r).withIndex()) { val x = 8 * dp + k % n * (width - 8 * dp) / n; val y = k / n * 38 * dp; text(c, q.first, x, y + 14 * dp, DIM, 10f); text(c, q.second, x, y + 32 * dp, INK, 15f, bold = true) }
    }
    private fun finger(c: Canvas, s: (Float, Float) -> String) {
        if (fx < l || fx > l + w || fy < t || fy > t + h) return
        line(c, fx, t, fx, t + h, AXIS, dp); line(c, l, fy, l + w, fy, AXIS, dp); val m = s(fx, fy); p.textSize = 14 * dp; val wide = p.measureText(m) + 12 * dp; val x = (fx + 10 * dp).coerceAtMost(l + w - wide)
        p.style = Paint.Style.FILL; p.color = 0xFF22303A.toInt(); c.drawRect(x, fy - 30 * dp, x + wide, fy - 6 * dp, p); text(c, m, x + 6 * dp, fy - 13 * dp, INK, 14f)
    }

    private fun signal(c: Canvas, cap: Capture) {
        val i = cap.info; val a0 = cap.at; val v = cap.volts; val sx = w / 10; val sy = h / 8; val mid = i.pos * a0.scale; val cy = t + h / 2; val tdiv = i.tbUs * 1e-6
        fun y(u: Double) = (cy - (u - mid) / i.voltDiv * sy).toFloat().coerceIn(t, t + h)
        for (k in 0..10) line(c, l + k * sx, t, l + k * sx, t + h, if (k == 5) AXIS else GRID)
        for (k in 0..8) { val q = t + k * sy; line(c, l, q, l + w, q, if (k == 4) AXIS else GRID); val u = mid + (4 - k) * i.voltDiv; if (k % 2 == 0) text(c, if (abs(u) < i.voltDiv / 99) "0" else unit(u, "V"), l - 4 * dp, q + 4 * dp, DIM, 10f, Paint.Align.RIGHT) }
        fun volt(x: Double, on: Boolean) = if (on) unit(x, "V") else "---"
        val any = v.isNotEmpty() || a0.roll
        val num = listOf(tr("Frequency", "Frequenz", "Частота") to if (a0.freq > 0) unit(a0.freq.toDouble(), "Hz") else "---", tr("Period", "Periode", "Период") to if (a0.freq > 0) unit(1.0 / a0.freq, "s") else "---", tr("Vpp", "Uss", "Размах") to volt((a0.hi - a0.lo) * a0.scale, any), tr("Mean", "Mittel", "Среднее") to volt(a0.mean / 16.0 * a0.scale, any),
            tr("RMS", "Ueff", "Действ.") to volt(a0.rms / 16.0 * a0.scale, v.isNotEmpty()), tr("Min", "Min", "Мин") to volt(v.minOrNull() ?: 0.0, v.isNotEmpty()), tr("Max", "Max", "Макс") to volt(v.maxOrNull() ?: 0.0, v.isNotEmpty()), tr("Duty", "Tastgrad", "Заполн.") to if (a0.freq > 0) "${a0.duty} %" else "---")
        p.style = Paint.Style.STROKE; p.strokeJoin = Paint.Join.ROUND
        if (i.roll) {
            for (k in 0 until i.n) { val s = (k + i.head) % i.n; val a = cap.raw[s].toInt() and 255; val b = cap.raw[i.n + s].toInt() and 255; if (a <= b) { val x = l + w - (i.n - k) * sx / 32; line(c, x, (cy + (a - i.mid) / 32f * sy).coerceIn(t, t + h), x, (cy + (b + 1 - i.mid) / 32f * sy).coerceIn(t, t + h), TRACE, sx / 32 + 1) } }
        } else if (v.size > 1 && a0.rate > 0) {
            val from = (if (a0.trig >= 0) a0.trig else v.size / 2).toDouble(); val s = a0.rate * tdiv / sx          // samples per dot
            path.rewind()
            if (s > 2) {
                var open = false
                for (x in 0..w.toInt()) {
                    val a = (from + (x - w / 2) * s).toInt(); val b = (from + (x + 1 - w / 2) * s).toInt(); if (a < 0 || b + 1 >= v.size) continue
                    var lo = v[a]; var hi = lo; for (k in a..b) { lo = min(lo, v[k]); hi = max(hi, v[k]) }
                    if (open) path.lineTo(l + x, y(hi)) else path.moveTo(l + x, y(hi)); path.lineTo(l + x, y(lo)); open = true
                }
            } else {
                val a = max(0, (from - s * w / 2).toInt()); val b = min(v.size - 1, (from + s * w / 2).toInt() + 1)
                for (k in a..b) { val x = (l + w / 2 + (k - from) / s).toFloat().coerceIn(l, l + w); if (k == a) path.moveTo(x, y(v[k])) else path.lineTo(x, y(v[k])) }
            }
            p.color = TRACE; p.strokeWidth = 1.6f * dp; c.drawPath(path, p)
            val q = y(i.level * a0.scale); p.style = Paint.Style.FILL; p.color = TRIG; path.rewind(); path.moveTo(l + w, q); path.lineTo(l + w + 9 * dp, q - 6 * dp); path.lineTo(l + w + 9 * dp, q + 6 * dp); path.close()
            if (a0.trig >= 0) { val x = l + w / 2; path.moveTo(x - 6 * dp, t); path.lineTo(x + 6 * dp, t); path.lineTo(x, t + 8 * dp); path.close() }
            c.drawPath(path, p)
        }
        if (!i.roll) for (k in 0..10 step 2) text(c, if (k == 5) "0" else unit((k - 5) * tdiv, "s"), (l + k * sx).coerceAtMost(width - 26 * dp), t + h + 14 * dp, DIM, 10f, Paint.Align.CENTER)
        numbers(c, num); if (i.waiting || i.fast) text(c, if (i.waiting) tr("waiting for the trigger", "wartet auf Trigger", "ждёт запуска") else tr("few points: take a faster time/div", "zu wenig Punkte: Zeit/div kleiner stellen", "мало точек: нужна развёртка быстрее"), l + w - 6 * dp, t + 16 * dp, TRIG, 12f, Paint.Align.RIGHT)
        finger(c) { x, q -> unit((x - l - w / 2) / sx * tdiv, "s") + "  " + unit(mid + (cy - q) / sy * i.voltDiv, "V") }
    }
    private fun lines(c: Canvas, cap: Capture) {
        val i = cap.at; val s = if (i.roll) null else spectrum(cap.volts, i.rate.toDouble())
        if (s == null) { text(c, tr("The spectrum needs", "Das Spektrum braucht", "Для спектра нужна развёртка"), width / 2f, height / 2f - 10 * dp, DIM, 15f, Paint.Align.CENTER); text(c, tr("20 ms/div or faster", "20 ms/div oder schneller", "20 мс/дел или быстрее"), width / 2f, height / 2f + 12 * dp, DIM, 15f, Paint.Align.CENTER); return }
        val far = if (i.freq > 0) min(s.step * (s.rms.size - 1), max(20.0 * i.freq, 60 * s.step)) else s.step * (s.rms.size - 1)
        fun db(a: Double) = 20 * log10(a + 1e-9)
        val top = Math.ceil((max(s.rms.maxOf(::db), db(i.scale * 3)) + 3) / 10) * 10
        fun x(q: Double) = (l + q / far * w).toFloat()
        fun y(d: Double) = (t + ((top - d) / 80).coerceIn(0.0, 1.0) * h).toFloat()
        val step = listOf(1.0, 2.0, 5.0, 10.0, 20.0, 50.0, 1e2, 2e2, 5e2, 1e3, 2e3, 5e3, 1e4, 2e4, 5e4, 1e5, 2e5, 5e5).first { far / it <= 6 }; var k = 0
        while (k * step <= far) { line(c, x(k * step), t, x(k * step), t + h, GRID); text(c, if (k == 0) "0" else unit(k * step, "Hz"), x(k * step).coerceAtMost(width - 26 * dp), t + h + 14 * dp, DIM, 10f, Paint.Align.CENTER); k++ }
        for (d in 0..80 step 10) { val q = y(top - d); line(c, l, q, l + w, q, GRID); text(c, "${(top - d).toInt()}" + if (d == 0) tr(" dBV", " dBV", " дБВ") else "", l - 4 * dp, q + 4 * dp, DIM, 10f, Paint.Align.RIGHT) }
        path.rewind(); var m = 0
        while (m < s.rms.size && m * s.step <= far) { var e = s.rms[m]; val col = x(m * s.step).toInt(); var n = m + 1; while (n < s.rms.size && x(n * s.step).toInt() == col) e = max(e, s.rms[n++]); if (m == 0) path.moveTo(x(0.0), y(db(e))) else path.lineTo(x(m * s.step), y(db(e))); m = n }
        p.style = Paint.Style.STROKE; p.color = TRACE; p.strokeWidth = 1.3f * dp; c.drawPath(path, p); p.style = Paint.Style.FILL; p.color = INFO
        for (q in s.lines) if (q.hz <= far) { val u = y(db(q.volts)); path.rewind(); path.moveTo(x(q.hz) - 5 * dp, u - 10 * dp); path.lineTo(x(q.hz) + 5 * dp, u - 10 * dp); path.lineTo(x(q.hz), u - 2 * dp); path.close(); p.color = INFO; p.style = Paint.Style.FILL; c.drawPath(path, p) }
        numbers(c, if (s.lines.isEmpty()) listOf(tr("Spectrum", "Spektrum", "Спектр") to tr("no lines above the noise", "keine Linien über dem Rauschen", "линий над шумом нет")) else s.lines.map { unit(it.hz, "Hz") to unit(it.volts, "V") })
        finger(c) { q, _ -> val n = ((q - l) / w * far / s.step).toInt().coerceIn(0, s.rms.size - 1); unit(n * s.step, "Hz") + "  ${db(s.rms[n]).toInt()}" + tr(" dBV", " dBV", " дБВ") }
    }
    companion object { const val BG = 0xFF0B1015.toInt(); const val GRID = 0xFF1D2830.toInt(); const val AXIS = 0xFF3A4B57.toInt(); const val INK = 0xFFE8EEF2.toInt(); const val DIM = 0xFF8A9AA6.toInt(); const val TRACE = 0xFFFFDC00.toInt(); const val TRIG = 0xFFFF8C00.toInt(); const val INFO = 0xFF5AC8FF.toInt() }
}
