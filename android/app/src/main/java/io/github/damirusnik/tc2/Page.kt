package io.github.damirusnik.tc2

/** Picture of the component tester, drawn by the same rules as tester.c. Pages of the Function menu come over the one before: feed every page. */
class Page {
    val px = IntArray(W * H) { BLACK }
    private var shown = 0
    private class Obj(val name: ByteArray, val size: Int, val x: Int, val y: Int, val x2: Int, val y2: Int, val fg: Int, val bg: Int, val dots: Int, val fill: Boolean) { val text get() = String(name, Charsets.ISO_8859_1) }

    private fun objects(b: ByteArray, from: Int): List<Obj> {
        val out = ArrayList<Obj>(); var p = from
        fun be(i: Int) = (b[i].toInt() and 255 shl 8) or (b[i + 1].toInt() and 255)
        while (true) {
            var q = p; while (q < b.size && b[q] != 0.toByte()) q++
            val k = q - p; if (k == 0 || k > 60 || q + 10 > b.size) return out
            val t = b.copyOfRange(p, q)
            if (String(t, Charsets.ISO_8859_1) == "Fill") {
                if (q + 11 > b.size) return out
                val o = Obj(t, 0, be(q + 1), be(q + 3), be(q + 5).let { if (it == W) W - 1 else it }, be(q + 7), be(q + 9), 0, 0, true)
                if (o.x > o.x2 || o.y > o.y2 || o.x2 >= W || o.y2 >= H) return out
                out.add(o); p = q + 11; continue
            }
            val s = b[q + 1].toInt() and 255; val x = be(q + 2); val y = be(q + 4); if (s !in 8..96 || x >= W || y >= H) return out
            var d = 0; var i = 0; while (i < k) { val two = t[i] < 0; d += ((if (two) s else s / 2) + 7) / 8 * s; i += if (two) 2 else 1 }
            if (q + 10 + d > b.size) return out
            out.add(Obj(t, s, x, y, 0, 0, be(q + 6), be(q + 8), q + 10, false)); p = q + 10 + d
        }
    }
    private fun rgb(v: Int) = BLACK or ((v shr 11) * 255 / 31 shl 16) or ((v shr 5 and 63) * 255 / 63 shl 8) or ((v and 31) * 255 / 31)
    private fun box(x1: Int, y1: Int, x2: Int, y2: Int, c: Int) { val v = rgb(c); for (y in y1..y2) px.fill(v, y * W + x1, y * W + x2 + 1) }
    private fun frame(x1: Int, y1: Int, x2: Int, y2: Int, c: Int) { box(x1, y1, x2, y1, c); box(x1, y2, x2, y2, c); box(x1, y1, x1, y2, c); box(x2, y1, x2, y2, c) }
    private fun rounded(x1: Int, y1: Int, x2: Int, y2: Int, c: Int, topOnly: Boolean) {
        for ((i, a) in intArrayOf(6, 4, 3, 2, 1, 1).withIndex()) { box(x1 + a, y1 + i, x2 - a, y1 + i, c); if (!topOnly) box(x1 + a, y2 - i, x2 - a, y2 - i, c) }
        box(x1, y1 + 6, x2, if (topOnly) y2 else y2 - 6, c)
    }
    private fun glyphs(o: Obj, b: ByteArray) {
        var d = o.dots; var x = o.x; val s = o.size; var i = 0; val fg = rgb(o.fg); val bg = rgb(o.bg)
        while (i < o.name.size) {
            val two = o.name[i] < 0; val w = if (two) s else s / 2; val row = (w + 7) / 8
            for (j in 0 until minOf(s, H - o.y)) for (k in 0 until minOf(w, W - x)) px[(o.y + j) * W + x + k] = if (b[d + j * row + k / 8].toInt() and (0x80 shr k % 8) != 0) fg else bg
            d += row * s; x += w; i += if (two) 2 else 1
        }
    }
    private fun tabs(active: Int) {
        box(0, 0, W - 1, H - 1, 0)
        for ((i, r) in arrayOf(4 to 77, 79 to 159, 161 to 236, 238 to 315).withIndex()) if (i != active) rounded(r.first, 14, r.second, 47, TITLE, true)
        box(0, 48, W - 1, 48, TITLE)
    }
    /** which two sockets the part sits in: 0 = 1 and 2, 1 = 1 and 3, 2 = 2 and 3 */
    private var pair = 1
    private fun middle() = if (pair == 0) 88 else if (pair == 2) 232 else 160
    private fun wires(half: Int, y: Int) {
        if (pair > 2) return
        val a = if (pair == 2) 160 else 16; val e = if (pair == 0) 160 else 304; val m = middle()
        box(a - 1, y, m - half, y + 2, GREEN); box(m + half - 1, y, e + 1, y + 2, GREEN); box(a - 1, y, a + 1, 205, GREEN); box(e - 1, y, e + 1, 205, GREEN)
    }
    /** a diode is a letter with short wires of its own, a transistor one of 96 dots: join them to the numbers beside them */
    private fun leads(o: Obj, b: ByteArray) {
        if (o.name.size == 2 && o.size == 32 && o.fg == GREEN && o.name[0] < 0 && o.y < 180) { pair = if (o.x < 108) 0 else if (o.x > 180) 2 else 1; wires(16, o.y + 15) }
        if (o.name.size == 2 && o.size == 32 && o.fg == GREEN && o.name[0] < 0 && o.y in 201..222) { val a = if (o.x < 144) 32 else 176; box(a, o.y + 15, o.x - 1, o.y + 17, GREEN); box(o.x + 32, o.y + 15, a + 111, o.y + 17, GREEN) }      // the lower of two diodes
        if (o.name.size == 1 && o.size == 96 && o.x in 41..95 && o.y in 5..139) {
            fun dot(row: Int, k: Int) = b[o.dots + row * 6 + k / 8].toInt() and (0x80 shr k % 8) != 0
            var k = 0; while (k < 47 && !dot(0, k)) k++
            box(32, o.y + 47, o.x - 1, o.y + 49, GREEN); box(o.x + k, o.y - 3, 143, o.y - 1, GREEN)
            k = 47; while (k > 0 && !dot(95, k)) k--
            box(o.x + k - 1, o.y + 96, 143, o.y + 98, GREEN)
        }
    }
    private fun symbol(code: Int) {
        val m = middle()
        when (code) {
            4 -> if (pair == 5 || pair == 7) {                  // a trimmer with socket 1 or 3 in the middle
                val x = if (pair == 5) 88 else 232; pair = 1; wires(44, 159)
                for (i in 0..2) { frame(116 + i, 145 + i, 203 - i, 175 - i, GREEN); frame(x - 44 + i, 209 + i, x + 43 - i, 238 - i, GREEN) }
                box(x - 55, 222, x - 45, 224, GREEN); box(x + 44, 222, x + 55, 224, GREEN)
            } else for (q in if (pair == 4) listOf(0, 2) else listOf(pair)) { pair = q; val c = middle(); wires(44, 164); for (i in 0..2) frame(c - 44 + i, 150 + i, c + 43 - i, 180 - i, GREEN) }
            12 -> if (pair in 0..2 || pair in 9..11) {          // a battery: plus on the left, from 9 on the right
                val r = pair > 8; pair %= 9; val c = middle(); wires(7, 149)
                fun bar(a: Int, y1: Int, e: Int, y2: Int) = if (r) box(c - e, y1, c - a, y2, GREEN) else box(c + a, y1, c + e, y2, GREEN)
                bar(-7, 135, -1, 165); bar(2, 138, 8, 161); bar(-21, 140, -13, 141); bar(-18, 137, -17, 145)
            }
            5 -> { wires(8, 164); box(m - 10, 144, m - 7, 186, GREEN); box(m + 6, 144, m + 9, 186, GREEN) }
            6 -> {
                val arc = intArrayOf(8, 6, 4, 3, 2, 2, 1, 1, 0, 0, 0, 0); wires(40, 148)
                for (k in 0..3) for (j in 0..11) { val x = m - 40 + 20 * k; val a = arc[j]; val e = (if (j > 0) arc[j - 1] + 1 else 10).coerceIn(a + 3, maxOf(a + 3, 10)).coerceAtMost(10); if (e > a) { box(x + a, 139 + j, x + e - 1, 139 + j, GREEN); box(x + 20 - e, 139 + j, x + 19 - a, 139 + j, GREEN) } }
            }
        }
    }
    /** infrared: a wave above each of the two codes, high bit first; low 5 dots, then high 5 dots for a 0 and 10 for a 1 */
    private fun wave(raw: ByteArray, at: Int) {
        for (r in 0..1) { var x = 58; val y = 65 + 96 * r
            for (i in 0..15) {
                val w = if (raw[at + 2 * r + i / 8].toInt() and (0x80 shr i % 8) != 0) 15 else 10
                box(x, y, x, y + 31, GREEN); box(x, y + 31, x + 5, y + 31, GREEN); box(x + 5, y, x + 5, y + 31, GREEN); box(x + 5, y, x + w, y, GREEN)
                x += w; box(x, y, x, y + 31, GREEN)
            }
        }
    }
    /** what the page leaves out of a transistor: the arrow of the channel (low two bits: 1 N, 2 P) and a diode between the two right leads (0x40 up, 0x80 down) */
    private fun extras(code: Int, t: Int) {
        if (code == 7) for (i in 0..9) { val x = if (t and 3 == 2) 99 - i else 90 + i; box(x, 138 - i / 2, x, 139 + i / 2, GREEN) }
        if (t and 0xC0 == 0) return
        val down = t and 0x80 != 0; box(121, 91, 122, 186, GREEN); box(116, if (down) 143 else 133, 127, if (down) 144 else 134, GREEN)
        for (i in 0..7) { val w = i * 5 / 7; val y = if (down) 142 - i else 135 + i; box(121 - w, y, 122 + w, y, GREEN) }
    }
    private fun voltmeter(y: Int) {
        val half = intArrayOf(10, 10, 10, 9, 9, 9, 8, 7, 6, 4, 2)
        for (j in -10..10) { val a = half[Math.abs(j)]; box(244 - a, y + j, 244 + a, y + j, INK); if (a > 2 && j > -9 && j < 9) box(246 - a, y + j, 242 + a, y + j, PANEL) }
        for (i in 0..8) { box(240 + i / 2, y - 4 + i, 241 + i / 2, y - 4 + i, INK); box(248 - i / 2, y - 4 + i, 249 - i / 2, y - 4 + i, INK) }
        box(200, y, 233, y, INK); box(255, y, 288, y, INK); box(200, y, 200, y + 12, INK); box(288, y, 288, y + 12, INK); frame(197, y + 12, 203, y + 18, INK); frame(285, y + 12, 291, y + 18, INK)
    }

    /** [raw] with the 3-byte header; false if nothing in it could be read */
    fun draw(raw: ByteArray): Boolean {
        if (raw.size < 16) return false
        val code = raw[0].toInt() and 255; val o = objects(raw, 3); if (o.isEmpty()) return false
        var tab = -1; var item = 0
        for (a in o) if (!a.fill && a.size == 16) {
            if (a.y == 24 && a.bg == 0) listOf("Setting", "Function", "Explain", "About").indexOf(a.text).let { if (it >= 0) tab = it }
            if (a.x == 46 && a.y in 64..208 && a.fg == GREEN && (a.y - 64) % 24 == 0) item = (a.y - 64) / 24 + 1
        }
        if (code in 1..13 && tab < 0) {
            box(0, 0, W - 1, 39, TITLE); box(0, 40, W - 1, H - 1, 0)
            if (code <= 2) {
                box(84, 156, 283, 231, SOCKET); for (r in 0..1) for (i in 0..6) { val x = (if (i < 3) 96 else 100) + 24 * i; frame(x, 163 + 31 * r, x + 20, 192 + 31 * r, TITLE) }
                box(44, 225, 83, 229, TITLE); rounded(22, 219, 46, 233, SOCKET, false)
            } else { pair = if (raw.last().toInt() and 255 == o.size) raw[raw.size - 2].toInt() and 255 else 1; symbol(code) }
            shown = code
        } else if (tab >= 0) {
            if (shown != 32 + tab || tab == 1) { tabs(tab); if (tab == 1) rounded(188, 56, 300, 232, PANEL, false) }
            if (tab == 0) { frame(154, 163, 257, 179, OUTLINE); frame(154, 196, 257, 212, OUTLINE) }
            shown = if (tab == 1 && item > 0) 64 + item else 32 + tab
        } else if (item > 0 && shown != 64 + item) {
            if (shown != 33 && shown < 64) tabs(1)
            rounded(188, 56, 300, 232, PANEL, false); shown = 64 + item
            if (item == 2) voltmeter(190)
            if (item == 5 || item == 6) { frame(198, 64, 232, 112, 0xBC40); for (i in 0..2) box(205 + 10 * i, 113, 206 + 10 * i, 190, 0xBC40) }
            if (item == 3) frame(190, 144, 293, 160, OUTLINE)
        }
        for (a in o) if (a.fill) box(a.x, a.y, a.x2, a.y2, a.fg) else { if (shown in 3..13) leads(a, raw); glyphs(a, raw) }
        if ((shown == 7 || shown == 8 || shown == 11) && raw.last().toInt() and 255 == o.size) extras(shown, raw[raw.size - 2].toInt() and 255)
        if (shown == 13 && raw.last().toInt() and 255 == o.size) wave(raw, raw.size - 5)
        return true
    }
    /** the texts in reading order, without the pictures that are letters too */
    fun texts(raw: ByteArray) = objects(raw, 3).filter { !it.fill && it.name[0] >= 0 && it.text !in setOf("!", "$", " ") }.sortedWith(compareBy({ it.y }, { it.x })).map { it.text.replace('{', 'Ω').replace('}', 'µ') }

    companion object { const val W = 320; const val H = 240; const val BLACK = 0xFF shl 24; const val TITLE = 0x2B12; const val SOCKET = 0x7FFF; const val PANEL = 0x2945; const val INK = 0xFFFF; const val GREEN = 0x07E0; const val OUTLINE = 0x5D9F }
}
