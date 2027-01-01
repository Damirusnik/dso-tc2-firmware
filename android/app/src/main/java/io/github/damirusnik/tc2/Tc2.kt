package io.github.damirusnik.tc2

import java.io.IOException
import java.nio.ByteBuffer
import java.nio.ByteOrder
import java.util.ArrayDeque

/** Bytes to and from the device. Whoever reads the cable calls [feed]; [read] waits for them. */
abstract class Pipe {
    private val parts = ArrayDeque<ByteArray>()
    private var at = 0
    private var have = 0
    private var broken: String? = null

    abstract fun write(b: ByteArray)
    open fun close() {}

    fun feed(b: ByteArray) = synchronized(parts) { if (b.isNotEmpty()) { parts.add(b); have += b.size; (parts as Object).notifyAll() } }
    fun fail(why: String) = synchronized(parts) { if (broken == null) broken = why; (parts as Object).notifyAll() }

    /** exactly [n] bytes, or an IOException after [ms] without them */
    fun read(n: Int, ms: Long = 2000): ByteArray = synchronized(parts) {
        val end = System.nanoTime() + ms * 1_000_000
        while (have < n) {
            broken?.let { throw IOException(it) }
            val left = (end - System.nanoTime()) / 1_000_000
            if (left <= 0) throw IOException(tr("the device does not answer: $have bytes of $n", "das Gerät antwortet nicht: $have von $n Bytes", "прибор не отвечает: $have байт из $n"))
            (parts as Object).wait(left)
        }
        take(n)
    }
    /** what has arrived, at most [n]; waits for the first byte */
    fun some(n: Int, ms: Long = 2000): ByteArray { val first = read(1, ms); return synchronized(parts) { first + take(minOf(n - 1, have)) } }
    private fun take(n: Int): ByteArray {
        val out = ByteArray(n); var k = 0
        while (k < n) { val p = parts.peek()!!; val c = minOf(n - k, p.size - at); p.copyInto(out, k, at, at + c); k += c; at += c; if (at == p.size) { parts.remove(); at = 0 } }
        have -= n; return out
    }
    /** leftovers of a broken-off answer: until 0.3 s of silence */
    fun drain() { while (true) { synchronized(parts) { take(have) }; try { some(1, 300) } catch (e: IOException) { broken?.let { throw IOException(it) }; return } } }
}

/** settings and numbers that come with every capture; the same order as struct info in main.c */
class Info(b: ByteBuffer) {
    val mode = b.int; val tbUs = b.int; val mvDiv = b.int; val rate = b.int; val freq = b.int; val duty = b.int; val n = b.int
    val zero = b.int; val gain = b.int; val level = b.int; val pos = b.int; val lo = b.int; val hi = b.int; val mean = b.int; val rms = b.int; val trig = b.int
    private val u8 = ByteArray(12).also { b.get(it) }
    val run = u8[0] != 0.toByte(); val ac = u8[4] != 0.toByte(); val x10 = u8[5] != 0.toByte(); val fall = u8[6] != 0.toByte(); val trigMode = u8[7].toInt(); val waiting = u8[8] != 0.toByte()
    val levelAuto = u8[9] != 0.toByte(); val roll = u8[10] != 0.toByte(); val mid = u8[11].toInt() and 255
    val batMv = b.short.toInt() and 0xFFFF; val head = b.short.toInt() and 0xFFFF; val khz = b.get().toInt(); val dutyOut = b.get().toInt()
    /** NORMAL waits for the next event in the memory of the last one: no samples now, the last picture still counts */
    val held = b.get() != 0.toByte()
    /** fewer than four samples per period: the curve is not the signal, the frequency is right */
    val fast = b.get() != 0.toByte()
    val seq = b.int; val page = b.int
    /** volts per code at the probe tip; volts per division */
    val scale = mvDiv / 1000.0 / gain * (if (x10) 10 else 1)
    val voltDiv = mvDiv / 1000.0 * (if (x10) 10 else 1)
    companion object { const val SIZE = 92 }
}

/** [info] = state of the device now, [at] = what belongs to the samples */
class Capture(val info: Info, val raw: ByteArray, val at: Info = info) {
    val volts: DoubleArray by lazy { if (at.roll) DoubleArray(0) else DoubleArray(raw.size / 2) { ((raw[2 * it].toInt() and 255 or (raw[2 * it + 1].toInt() and 255 shl 8)) - at.zero) * at.scale } }
    /** this one after [old]: while the device holds an event, the samples of the last capture stay */
    fun after(old: Capture?): Capture = if (!info.held || old == null || old.at.roll || old.at.n == 0) this else Capture(info, old.raw, old.at)
}

class Recording(val rate: Double, val volts: DoubleArray, val fullScale: Double, val error: Int)

/** the commands of the firmware, see main.c */
class Tc2(private val pipe: Pipe) {
    private class Head(val n: Int, val a: Int, val err: Int, val b: Int, val ch: Int, val coreKhz: Int, val extra: Int)
    private fun head(kind: Char): Head? {
        val b = ByteBuffer.wrap(pipe.read(32)).order(ByteOrder.LITTLE_ENDIAN); val m = ByteArray(4).also { b.get(it) }
        return if (m[0] == 'N'.code.toByte() && m[1] == '3'.code.toByte() && m[2] == '2'.code.toByte() && m[3] == kind.code.toByte()) Head(b.int, b.int, b.int, b.int, b.int, b.int, b.int) else null
    }
    private fun ask(c: String, kind: Char): Pair<Head, ByteArray> {
        for (i in 0..1) {
            pipe.write((c + "\n").toByteArray())
            val h = try { head(kind) } catch (e: IOException) { null }        // drain() throws if the cable is gone
            if (h != null && h.n in 0..40000) return h to pipe.read(h.n * 2)
            pipe.drain()
        }
        throw IOException(tr("unknown answer to $c", "unbekannte Antwort auf $c", "непонятный ответ на «$c»"))
    }
    fun name(): String { pipe.write("i\n".toByteArray()); val s = StringBuilder(); while (true) { val c = pipe.read(1)[0].toInt().toChar(); if (c == '\n') return s.toString().trim(); s.append(c); if (s.length > 400) throw IOException(tr("this is not our firmware", "das ist nicht unsere Firmware", "это не наша прошивка")) } }
    fun data(keys: String): Capture {
        val (h, d) = ask("d $keys".trim(), 'd'); if (d.size < Info.SIZE) throw IOException(tr("short answer: ", "zu kurze Antwort: ", "короткий ответ: ") + h.n)
        val b = ByteBuffer.wrap(d).order(ByteOrder.LITTLE_ENDIAN); val i = Info(b)
        if (b.position() != Info.SIZE || i.n * 2 != d.size - Info.SIZE) throw IOException(tr("the app and the firmware have different versions", "App und Firmware haben verschiedene Versionen", "приложение и прошивка разных версий"))
        return Capture(i, d.copyOfRange(Info.SIZE, d.size))
    }
    /** number of the last tester page and the page itself, null if [seen] is the last one */
    fun page(seen: Int): Pair<Int, ByteArray?> { val (h, d) = ask("t $seen", 't'); return h.a to if (h.n == 0) null else d.copyOf(h.ch) }
    fun mode(m: Int) { ask("o $m", 'o') }
    fun generator(khz: Int, duty: Int) { ask("g $khz $duty", 'g') }
    /** false: there was a signal on the input */
    fun zero(): Boolean { pipe.write("z\n".toByteArray()); pipe.read(1, 10_000).let { pipe.read(31) }.let { b -> val e = ByteBuffer.wrap(b).order(ByteOrder.LITTLE_ENDIAN).getInt(11); pipe.read(20); return e == 0 } }

    /** samples without a gap; [progress] gets 0..1 and ends the recording with false */
    fun record(seconds: Double, khz: Int, progress: (Double) -> Boolean): Recording {
        val (rate, samp, div) = RATES.last { it.first <= khz * 1000.0 + 1 || it === RATES.first() }; val bits = if (khz <= 220) 16 else 8; val per = if (bits == 8) 64 else 32; val blocks = (seconds * rate / per).toInt() + 1
        pipe.write("w $samp $div $bits $blocks\n".toByteArray()); val h = head('w') ?: throw IOException(tr("unknown answer to the recording", "unbekannte Antwort auf die Aufzeichnung", "непонятный ответ на запись")); if (h.err != 0) throw IOException(tr("the scope is not on", "das Oszilloskop ist nicht an", "осциллограф не включён"))
        var buf = ByteArray(minOf(blocks.toLong() * 64 + 32, 1 shl 20).toInt()); var n = 0; var stop = false; val whole = blocks.toLong() * 64 + 32
        while (n < whole) {
            val d = pipe.some(minOf(65536, whole - n).toInt()); if (n + d.size > buf.size) buf = buf.copyOf(maxOf(buf.size * 2, n + d.size)); d.copyInto(buf, n); n += d.size
            if (n % 64 == 32 && buf[n - 32] == 'N'.code.toByte() && buf[n - 31] == '3'.code.toByte() && buf[n - 30] == '2'.code.toByte() && buf[n - 29] == 'e'.code.toByte()) break
            if (!stop && !progress(n.toDouble() / whole)) { stop = true; pipe.write("\n".toByteArray()) }
        }
        val e = ByteBuffer.wrap(buf, n - 32, 32).order(ByteOrder.LITTLE_ENDIAN); if (e.getInt(n - 32) != 0x6532334E || e.getInt(n - 28) * 64 != n - 32) throw IOException(tr("the recording broke off", "die Aufzeichnung brach ab", "запись оборвалась"))
        val zero = h.extra and 0xFFFF; val scale = MV[minOf(h.extra shr 16 and 15, 9)] / 1e5 * (if (h.extra shr 24 and 1 == 1) 10 else 1)
        val v = if (bits == 16) DoubleArray((n - 32) / 2) { ((buf[2 * it].toInt() and 255 or (buf[2 * it + 1].toInt() and 255 shl 8)) - zero) * scale } else DoubleArray(n - 32) { ((buf[it].toInt() and 255) * 16 + 7.5 - zero) * scale }
        return Recording(h.coreKhz * 1000.0 / h.a, v, 2048 * scale, e.getInt(n - 20))
    }
    companion object {
        val MV = intArrayOf(10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000)
        val RATES = (0..3).flatMap { d -> listOf(14, 20, 26, 41, 54, 68, 84, 252).mapIndexed { s, c -> Triple(72e6 / (2 * (d + 1)) / c, s, d) } }.sortedBy { it.first }
        fun wav(r: Recording): ByteArray {
            val rate = Math.round(r.rate).toInt(); val b = ByteBuffer.allocate(44 + r.volts.size * 2).order(ByteOrder.LITTLE_ENDIAN)
            b.put("RIFF".toByteArray()).putInt(36 + r.volts.size * 2).put("WAVEfmt ".toByteArray()).putInt(16).putShort(1).putShort(1).putInt(rate).putInt(rate * 2).putShort(2).putShort(16).put("data".toByteArray()).putInt(r.volts.size * 2)
            for (v in r.volts) b.putShort((v / r.fullScale * 32768).coerceIn(-32768.0, 32767.0).toInt().toShort()); return b.array()
        }
        fun csv(rate: Double, v: DoubleArray): String { val s = StringBuilder("seconds,volts\n"); for (k in v.indices) s.append(String.format(java.util.Locale.US, "%.9f,%.5g\n", k / rate, v[k])); return s.toString() }
    }
}
