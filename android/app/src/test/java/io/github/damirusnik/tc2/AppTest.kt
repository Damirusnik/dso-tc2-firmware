package io.github.damirusnik.tc2

import android.content.res.Configuration
import android.graphics.Bitmap
import android.graphics.Canvas
import android.view.View
import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder
import kotlin.math.PI
import kotlin.math.abs
import kotlin.math.sin
import org.junit.Assert.*
import org.junit.Assume.assumeTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Robolectric
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

/** The simulator of the device (ch32/build/sim --pty) on a pseudo terminal */
class SimPipe : Pipe() {
    private val sim = ProcessBuilder(SIM.path, "--pty").redirectErrorStream(true).start(); private val port = sim.inputStream.bufferedReader().readLine(); private val out = FileOutputStream(port)
    init { val i = FileInputStream(port); Thread { val b = ByteArray(65536); try { while (true) { val n = i.read(b); if (n <= 0) break; feed(b.copyOf(n)) } } catch (e: IOException) { }; fail("gone") }.apply { isDaemon = true }.start() }
    override fun write(b: ByteArray) { out.write(b) }
    override fun close() { sim.destroy() }
    companion object { val SIM = File("../../ch32/build/sim") }
}
/** answers from a list, one per command */
class Script(vararg val answers: ByteArray) : Pipe() { val sent = ArrayList<String>(); override fun write(b: ByteArray) { sent.add(String(b)); if (sent.size <= answers.size) feed(answers[sent.size - 1]) } }

@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [34])
class AppTest {
    private val pages = File(System.getProperty("user.home"), "projects/fnirsi-tc2-la-2026-12-29")
    private val out = File("build/shots").apply { mkdirs() }
    private fun head(kind: Char, d: ByteArray, a: Int = 0, err: Int = 0, ch: Int = 0, extra: Int = 0) = ByteBuffer.allocate(32 + d.size).order(ByteOrder.LITTLE_ENDIAN).put("N32$kind".toByteArray()).putInt(d.size / 2).putInt(a).putInt(err).putInt(0).putInt(ch).putInt(72000).putInt(extra).put(d).array()

    @Test fun numbersAreWrittenWithThreeDigits() {
        val v = listOf(1234.5, .0123, 0.0, -3.3, 999.7, 50000.0, 5e-6); setLang("ru"); assertEquals(listOf("1,23 кВ", "12,3 мВ", "0 В", "-3,30 В", "1,00 кВ", "50,0 кВ", "5,00 мкВ"), v.map { unit(it, "V") }); assertEquals("5,00 мкс 1,00 кГц", unit(5e-6, "s") + " " + unit(1e3, "Hz"))
        setLang("de"); assertEquals(listOf("1,23 kV", "12,3 mV", "0 V", "-3,30 V", "1,00 kV", "50,0 kV", "5,00 µV"), v.map { unit(it, "V") }); setLang("fr"); assertEquals(0, lang); assertEquals(listOf("1.23 kV", "12.3 mV", "0 V", "-3.30 V", "1.00 kV", "50.0 kV", "5.00 µV"), v.map { unit(it, "V") })
    }
    @Test fun theAppKnowsWhatATrialCannotDo() {
        assertEquals(emptySet<String>() to "", missing("DSO-TC2 0.2 ch32 flash mhz=72")); val (off, t) = missing("DSO-TC2 0.2 ch32 ram8 nmax=1000"); assertEquals(setOf("tester", "auto", "mode", "zero"), off); assertTrue(t.contains(tr("tester", "Bauteiltester", "тестера")))
        assertTrue("signal" in missing("x ram2 y").first && "tester" !in missing("x ram2 y").first); assertTrue("mode" !in missing("x ram4 y").first && "rec" in missing("x ram4 y").first)
    }
    @Test fun spectrumFindsBothLines() {
        val r = 1e5; val s = spectrum(DoubleArray(8192) { 1.5 + 2 * sin(2 * PI * 7013 * it / r) + .1 * sin(2 * PI * 21039 * it / r) }, r)!!
        assertEquals(2, s.lines.size); assertEquals(7013.0, s.lines[0].hz, 3.0); assertEquals(21039.0, s.lines[1].hz, 3.0); assertEquals(1.414, s.lines[0].volts, .06); assertEquals(.0707, s.lines[1].volts, .004)
    }
    @Test fun brokenAnswersAreRefused() {
        val p = Script("garbage".toByteArray() + head('t', ByteArray(10), 5, ch = 9).copyOf(20), head('t', byteArrayOf(4, 0, 6, 1, 2, 3, 4, 5, 6, 0), 5, ch = 9)); val (n, b) = Tc2(p).page(0); assertEquals(5, n); assertEquals(9, b!!.size)
        try { Tc2(Script()).page(0); fail() } catch (e: IOException) { }
        try { Tc2(Script(head('d', ByteArray(94)))).data(""); fail() } catch (e: IOException) { println(e.message) }
        val q = Page(); assertFalse(q.draw(ByteArray(0))); assertFalse(q.draw(byteArrayOf(4, 0, 5) + "abc".toByteArray() + ByteArray(30)))
        val rnd = java.util.Random(1); for (f in pages.listFiles()?.flatMap { it.listFiles()?.toList() ?: listOf() }?.filter { it.extension == "bin" && it.length() in 100..5000 } ?: listOf()) repeat(30) { val d = f.readBytes(); repeat(5) { d[3 + rnd.nextInt(d.size - 3)] = rnd.nextInt().toByte() }; q.draw(d.copyOf(1 + rnd.nextInt(d.size))) }      // must not crash
    }
    private fun info(n: Int, held: Int, waiting: Int, roll: Int = 0): Info { val b = ByteBuffer.allocate(Info.SIZE).order(ByteOrder.LITTLE_ENDIAN); for (v in listOf(1, 200, 500, 500000, 1000, 50, n, 1795, 100, 0, 0, -50, 50, 0, 800, n / 2)) b.putInt(v); for (k in 0..11) b.put((if (k == 8) waiting else if (k == 10) roll else if (k == 0) 1 else 0).toByte()); b.putShort(3900).putShort(0).put(1).put(50).put(held.toByte()).put(0).putInt(7).putInt(0); b.flip(); val i = Info(b); assertEquals(0, b.remaining()); return i }
    @Test fun aHeldEventStaysOnTheScreen() {
        val a = Capture(info(4, 0, 0), ByteArray(8) { 7 }); val none = Capture(info(0, 1, 1), ByteArray(0)); val c = none.after(a)
        assertTrue(none.info.held); assertSame(a.raw, c.raw); assertEquals(4, c.at.n); assertTrue(c.info.waiting); assertEquals(4, c.volts.size); assertSame(a.raw, none.after(c).raw)
        assertEquals(0, Capture(info(0, 0, 0), ByteArray(0)).after(a).volts.size); assertSame(none, none.after(null)); assertEquals(0, none.after(Capture(info(4, 0, 0, 1), ByteArray(8))).raw.size)
    }
    /** dot by dot the same picture as tester.c makes */
    @Test fun testerPagesAreTheSameAsOnTheDevice() {
        val tool = File("../../ch32/build/page"); assumeTrue(tool.exists() && pages.exists()); var n = 0
        for (set in listOf(listOf("parts/001"), listOf("parts/002"), listOf("parts/004"), listOf("parts/006"), listOf("parts/008"), listOf("parts/010"), listOf("parts/014"), listOf("parts/018"), listOf("buttons/001", "buttons/003"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/111127-004-04"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/111507-006-04"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/111602-008-04"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/113607-022-07"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/113700-024-0B"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/114546-030-03"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/124706-058-08"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/125106-060-0C"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/125143-064-0C"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/125208-068-0C"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/125915-084-0C"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/132231-017-0D"), listOf("../fnirsi-tc2-pages-2027-01-02/day2/125319-076-0C"), listOf("../fnirsi-tc2-pages-2027-01-02/002913-014-0C"), listOf("parts/001", "parts/002"))) {
            val f = set.map { File(pages, "$it.bin") }; val o = File(out, "c.565"); assertEquals(0, ProcessBuilder(listOf(tool.path, o.path) + f.map { it.path }).start().waitFor())
            val k = Page(); f.forEach { assertTrue(k.draw(it.readBytes())) }; val c = o.readBytes(); var bad = 0
            for (i in k.px.indices) { val v = (c[2 * i].toInt() and 255) or (c[2 * i + 1].toInt() and 255 shl 8); val e = (0xFF shl 24) or ((v shr 11) * 255 / 31 shl 16) or ((v shr 5 and 63) * 255 / 63 shl 8) or ((v and 31) * 255 / 31); if (k.px[i] != e) bad++ }
            assertEquals("$set", 0, bad); n++
        }
        println("$n pages equal"); val p = Page(); assertEquals(listOf("Resistor", "506.5Ω"), p.texts(File(pages, "parts/002.bin").readBytes()))
    }
}

/** the same device model for the whole app; a class of its own, so that Gradle runs it beside the other tests */
@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [34])
class SimulatorTest {
    private val out = File("build/shots").apply { mkdirs() }
    private fun shot(v: View, w: Int, h: Int, name: String) { v.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY)); v.layout(0, 0, w, h); val b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888); v.draw(Canvas(b)); File(out, "$name.png").outputStream().use { b.compress(Bitmap.CompressFormat.PNG, 100, it) } }

    @Test fun everythingWorksWithTheSimulator() {
        assumeTrue(SimPipe.SIM.exists()); val p = SimPipe(); val d = Tc2(p)
        try {
            println(d.name()); d.mode(1); Thread.sleep(600); var c = d.data("")
            assertEquals(1, c.info.mode); assertEquals(1000.0, c.info.freq.toDouble(), 10.0); assertEquals(1.65, c.volts.max(), .05); assertEquals(-1.65, c.volts.min(), .05);
assertTrue(c.info.trig > 0)
            d.data(">"); Thread.sleep(400); c = d.data(""); assertEquals(500, c.info.tbUs); d.generator(7, 30); d.data("a"); Thread.sleep(4000); c = d.data(""); assertEquals(7, c.info.khz); assertEquals(1000.0, c.info.freq.toDouble(), 10.0)
            var last = 0.0; val r = d.record(1.0, 100) { last = it; true }; assertEquals(0, r.error); assertEquals(1.0, r.volts.size / r.rate, .01); assertTrue(last > .9); assertEquals(1.65, r.volts.max(), .05); var up = 0; for (k in 1 until r.volts.size) if (r.volts[k - 1] < 0 && r.volts[k] >= 0) up++; assertEquals(1000, up, 3)
            val w = Tc2.wav(r); assertEquals(44 + 2 * r.volts.size, w.size); val cut = d.record(20.0, 300) { it < .02 }; assertEquals(2, cut.error); assertFalse(d.zero())                   // the signal is on
            c = d.data(""); assertEquals(1, c.info.mode); d.mode(2); Thread.sleep(2300); val (n, raw) = d.page(0); assertTrue(n >= 2); assertEquals("506.5Ω", Page().texts(raw!!)[1]); assertNull(d.page(n).second); d.mode(1); Thread.sleep(500); assertEquals(2, d.data("").info.mode)      // left only with POWER on the device
        } finally { p.close() }
    }
    private fun assertEquals(a: Int, b: Int, d: Int) = assertTrue("$a, not $b", abs(a - b) <= d)

}

/** the whole app against the simulator, once in every language; classes of their own, so that Gradle runs them beside each other */
@Config(sdk = [34], qualifiers = "en-rUS-w411dp-h891dp-420dpi") class EnglishTest : Screens("en")
@Config(sdk = [34], qualifiers = "de-rDE-w411dp-h891dp-420dpi") class GermanTest : Screens("de")
@Config(sdk = [34], qualifiers = "ru-rRU-w411dp-h891dp-420dpi") class RussianTest : Screens("ru")

@RunWith(RobolectricTestRunner::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
abstract class Screens(private val code: String) {
    private val out = File("build/shots").apply { mkdirs() }
    private fun cut(v: View): List<String> = if (v is android.view.ViewGroup) (0 until v.childCount).flatMap { cut(v.getChildAt(it)) } else if (v is android.widget.TextView && v.hasOnClickListeners() && v.layout != null && (v.layout.lineCount > 1 || v.layout.getLineWidth(0) > v.width)) listOf("${v.text}") else listOf()
    private fun shot(v: View, w: Int, h: Int, name: String) { v.measure(View.MeasureSpec.makeMeasureSpec(w, View.MeasureSpec.EXACTLY), View.MeasureSpec.makeMeasureSpec(h, View.MeasureSpec.EXACTLY)); v.layout(0, 0, w, h); val b = Bitmap.createBitmap(w, h, Bitmap.Config.ARGB_8888); v.draw(Canvas(b)); File(out, "$code-$name.png").outputStream().use { b.compress(Bitmap.CompressFormat.PNG, 100, it) }; assertEquals("no room on a button", listOf<String>(), cut(v)) }

    @Test fun screens() {
        assumeTrue(SimPipe.SIM.exists()); val life = Robolectric.buildActivity(MainActivity::class.java).setup(); val a = life.get(); assertEquals(listOf("en", "de", "ru").indexOf(code), lang); val ui = Shadows.shadowOf(android.os.Looper.getMainLooper()); val root = { (a.findViewById<android.view.ViewGroup>(android.R.id.content)).getChildAt(0) }
        fun wait(ms: Int) { val e = System.nanoTime() + ms * 1_000_000L; while (System.nanoTime() < e) { ui.idle(); Thread.sleep(5) } }
        fun press(t: String) {
            fun find(v: View): View? = if (v is android.widget.TextView && v.text == t && v.hasOnClickListeners()) v else if (v is android.view.ViewGroup) (0 until v.childCount).firstNotNullOfOrNull { find(v.getChildAt(it)) } else null
            find(root())!!.performClick()
        }
        fun hasText(t: String, v: View = root()): Boolean = v is android.widget.TextView && v.text.contains(t) || v is android.view.ViewGroup && (0 until v.childCount).any { hasText(t, v.getChildAt(it)) }
        shot(root(), 1080, 2200, "0-no-cable"); a.work { SimPipe() }; wait(3500); shot(root(), 1080, 2200, "1-signal"); press(tr("Spectrum", "Spektrum", "Спектр")); wait(300); shot(root(), 1080, 2200, "2-spectrum")
        press(tr("Signal", "Signal", "Сигнал")); wait(300); a.resources.configuration.orientation = Configuration.ORIENTATION_LANDSCAPE; a.build(); wait(500); shot(root(), 2200, 1000, "4-wide"); press(tr("Stop", "Stopp", "Стоп")); wait(500); press(tr("Run", "Start", "Пуск")); wait(500)
        fun dialog() = org.robolectric.shadows.ShadowAlertDialog.getLatestAlertDialog()
        fun all(v: View): List<View> = listOf(v) + if (v is android.view.ViewGroup) (0 until v.childCount).flatMap { all(v.getChildAt(it)) } else listOf()
        fun choose(k: Int): List<View> { press(tr("More", "Mehr", "Ещё")); ui.idle(); val l = dialog().listView; l.performItemClick(l, k, k.toLong()); ui.idle(); return all(dialog().window!!.decorView) }
        fun fields(v: List<View>) = v.filterIsInstance<android.widget.EditText>().map { it.text.toString() }
        fun tap(v: List<View>, t: String, k: Int) = v.filterIsInstance<android.widget.TextView>().filter { it.text == t && it.hasOnClickListeners() }[k].performClick()
        var v = choose(0); assertEquals(listOf("1", "50"), fields(v)); repeat(3) { tap(v, "+", 0) }; tap(v, "−", 0); tap(v, "−", 1); assertEquals(listOf("3", "45"), fields(v)); dialog().getButton(-1).performClick(); wait(700); v = choose(0); assertEquals(listOf("3", "45"), fields(v)); dialog().dismiss()
        v = choose(1); repeat(9) { tap(v, "+", 0) }; assertEquals("120", fields(v)[0]); dialog().getButton(-1).performClick(); wait(900); assertTrue(hasText(tr("Recording:", "Aufzeichnung:", "Запись:"))); shot(root(), 2200, 1000, "6-recording"); press(tr("Stop rec.", "Rec-Stopp", "Стоп записи")); wait(1500); assertTrue(hasText(tr("More", "Mehr", "Ещё")) && !hasText(tr("Recording:", "Aufzeichnung:", "Запись:")))
        a.resources.configuration.orientation = Configuration.ORIENTATION_PORTRAIT; a.build(); press(tr("Tester", "Tester", "Тестер")); wait(3500); shot(root(), 1080, 2200, "3-tester"); press(tr("Signal", "Signal", "Сигнал")); wait(700); shot(root(), 1080, 2200, "5-stays"); assertTrue(hasText("POWER")); life.pause().stop().destroy()      // closes the cable, and the simulator with it
    }
}
