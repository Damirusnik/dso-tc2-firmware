"""Language of the windows: --lang en, de or ru on the command line, else that of the system, else English. Import it before sys.argv is looked at."""
import os, sys
LANGS = ("en", "de", "ru")
def system():
    return next((v[:2] for n in ("LC_ALL", "LC_MESSAGES", "LANG") if (v := os.environ.get(n))), "en")
def start(argv=sys.argv):
    """takes --lang out of the command line"""
    global n
    k = system()
    if "--lang" in argv:
        i = argv.index("--lang"); k = argv[i + 1] if len(argv) > i + 1 else ""; del argv[i:i + 2]
        if k not in LANGS: sys.exit("--lang: en, de or ru")
    n = LANGS.index(k) if k in LANGS else 0
start()

def T(en, de, ru): return (en, de, ru)[n]

def unit(v, u, digits=3):
    """1234.5, 'V' -> '1.23 kV', '1,23 kV' in German, '1,23 кВ' in Russian"""
    a = abs(v); ru = n == 2; u = {"V": "В", "Hz": "Гц", "s": "с"}[u] if ru else u
    for k, p in ((1e6, "MМ"), (1e3, "kк"), (1, ("", "")), (1e-3, "mм"), (1e-6, ("µ", "мк")), (1e-9, "nн")):
        if a >= k * .9995 or k == 1e-9: break
    if a < 1e-9: return f"0 {u}"
    x = v / k; m = max(0, digits - len(str(int(abs(x) + .0005)))) if abs(x) < 999.5 else 0
    return f"{x:.{m}f}".replace(".", "," if n else ".") + f" {p[ru]}{u}"

def num(x, digits):
    """a number with the decimal sign of the language"""
    return f"{x:.{digits}f}".replace(".", "," if n else ".")
