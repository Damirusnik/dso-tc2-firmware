package io.github.damirusnik.tc2

/** 0 English, 1 German, 2 Russian: the language of the phone or, from Android 13 on, the one chosen for this app in its settings */
@Volatile var lang = 0
fun setLang(code: String) { lang = maxOf(0, listOf("en", "de", "ru").indexOf(code)) }
/** all texts stand side by side in the code, as in ch32/ui.c and ch32/app.py */
fun tr(en: String, de: String, ru: String) = when (lang) { 1 -> de; 2 -> ru; else -> en }
/** a number with the decimal sign of the language */
fun num(x: Double, digits: Int): String = String.format(java.util.Locale.US, "%.${digits}f", x).let { if (lang == 0) it else it.replace('.', ',') }

/** 1234.5, "V" -> "1.23 kV", in German "1,23 kV", in Russian "1,23 кВ" */
fun unit(v: Double, u: String): String {
    val ru = lang == 2; val name = if (ru) mapOf("V" to "В", "Hz" to "Гц", "s" to "с")[u]!! else u
    val a = kotlin.math.abs(v); if (a < 1e-9) return "0 $name"
    val steps = listOf(1e6 to (if (ru) "М" else "M"), 1e3 to (if (ru) "к" else "k"), 1.0 to "", 1e-3 to (if (ru) "м" else "m"), 1e-6 to (if (ru) "мк" else "µ"), 1e-9 to (if (ru) "н" else "n")); val (k, p) = steps.first { a >= it.first * .9995 || it.first == 1e-9 }
    val x = v / k; return num(x, if (kotlin.math.abs(x) >= 99.95) 0 else if (kotlin.math.abs(x) >= 9.995) 1 else 2) + " $p$name"
}
