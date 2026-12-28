#!/usr/bin/env python3
"""Hace los shaders rápidos de Ocarina of Time desde TU copia del juego. Solo pide Python 3.10 o más nuevo.

    python hacer_shaders.py                 busca la tarjeta de la Switch y hace todo
    python hacer_shaders.py CARPETA         la carpeta oot-test (la que tiene game.ini y updates)

Windows o Linux de 64 bits, unos 4 GB de disco y 8 GB de RAM. La primera vez baja las herramientas (unos 40 MB).
Tarda de 10 a 15 minutos en un PC de 12 hilos; en uno más lento, bastante más.
No trae nada del juego, y no cambia nada de la tarjeta sin preguntar.
"""
import argparse, hashlib, os, platform, shutil, struct, subprocess, sys, urllib.request, zipfile

VERSION = "prueba130"
URL = "https://github.com/sthifen/Oot-GonDog/releases/download/" + VERSION + "/"
ZIPS = {
    "Windows": ("herramientas-shaders-windows.zip", "5dd7e509a520a9e5b4f1d2fa6966c2d607cff8c426314412ffa50c6277b81a83"),
    "Linux": ("herramientas-shaders-linux.zip", "c17860568066772772d6dc4bc5c1da3c6b510c90c804aa80753c18d793609f4b"),
}
JUEGO = os.path.join("switch", "ounce2nx", "games", "oot-test")
VACIO = 0xFFFFFFFF


def fin(texto):
    print("\n" + texto)
    try:
        if os.name == "nt" and sys.stdin.isatty(): input("\nPulsa Enter para cerrar.")
    except EOFError: pass
    sys.exit(1)


def suma(ruta):
    h = hashlib.sha256()
    with open(ruta, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""): h.update(b)
    return h.hexdigest()


# --- las herramientas ---------------------------------------------------------

def herramientas(casa, zip_local):
    nombre, sha = ZIPS[platform.system()]
    d = os.path.join(casa, "herramientas-" + VERSION); marca = os.path.join(d, "listo.txt")
    if os.path.exists(marca) and not zip_local: return d
    z = zip_local or os.path.join(casa, nombre)
    if not zip_local and not (os.path.exists(z) and suma(z) == sha):
        print("Bajando las herramientas...", flush=True)
        try:
            with urllib.request.urlopen(URL + nombre, timeout=60) as r, open(z + ".parte", "wb") as o:
                total = int(r.headers.get("Content-Length") or 0); van = 0
                for b in iter(lambda: r.read(1 << 18), b""):
                    o.write(b); van += len(b)
                    if total: print("\r  %d de %d MB" % (van >> 20, total >> 20), end="", flush=True)
            print()
        except OSError as e:
            fin("No se pudieron bajar las herramientas: %s\nRevisa internet, o baja a mano %s y pon --herramientas ARCHIVO." % (e, URL + nombre))
        if suma(z + ".parte") != sha:
            os.unlink(z + ".parte"); fin("La descarga llegó dañada. Vuelve a intentarlo.")
        os.replace(z + ".parte", z)
    shutil.rmtree(d, ignore_errors=True)
    with zipfile.ZipFile(z) as f: f.extractall(d)
    if os.name != "nt":
        for x in ("bin/uam-n", "bin/uam-b", "bin/nada", "xlate/o2n_xlate"): os.chmod(os.path.join(d, x), 0o755)
    open(marca, "w").close()
    if not zip_local: os.unlink(z)
    return d


# --- tu copia del juego -------------------------------------------------------

def tarjetas():
    if os.name == "nt": raices = [c + ":\\" for c in "DEFGHIJKLMNOPQRSTUVWXYZC"]
    else:
        raices = []
        for b in ("/run/media", "/media", "/mnt"):
            for _ in range(2):
                hijos = [os.path.join(b, x) for x in (os.listdir(b) if os.path.isdir(b) and os.access(b, os.R_OK) else [])]
                raices += hijos
                if len(hijos) != 1: break
                b = hijos[0]
        for x in list(raices):
            if os.path.isdir(x) and os.access(x, os.R_OK): raices += [os.path.join(x, y) for y in os.listdir(x)][:50]
    return [d for d in dict.fromkeys(os.path.join(r, JUEGO) for r in raices) if os.path.isdir(d)]


def carpeta(dada):
    if dada:
        for d in (dada, os.path.join(dada, JUEGO), os.path.join(dada, "oot-test")):
            if os.path.isdir(os.path.join(d, "updates")): return os.path.abspath(d)
        fin("En %s no está la carpeta updates del juego.\nHace falta la carpeta oot-test entera (switch/ounce2nx/games/oot-test)." % dada)
    c = [d for d in tarjetas() if os.path.isdir(os.path.join(d, "updates"))]
    if len(c) == 1: return c[0]
    if c: fin("Hay más de una copia del juego. Escribe cuál:\n" + "\n".join('  python hacer_shaders.py "%s"' % d for d in c))
    fin("No encuentro el juego. Apaga la Switch, mete su tarjeta en esta PC y prueba otra vez,\n"
        'o escribe dónde está:  python hacer_shaders.py "CARPETA/oot-test"')


def juego(d):
    """(exefs, romfs): la imagen partida (.o2n-image), una carpeta romfs, o None."""
    mejor = None
    for v in sorted(os.listdir(os.path.join(d, "updates")), key=lambda x: int(x) if x.isdigit() else -1):
        u = os.path.join(d, "updates", v); e = os.path.join(u, "exefs")
        if not os.path.isfile(os.path.join(e, "main")): continue
        for r in (os.path.join(u, "romfs.o2n-image"), os.path.join(u, "romfs"), os.path.join(d, "romfs.o2n-image"), os.path.join(d, "romfs")):
            if os.path.isdir(r) and os.listdir(r): mejor = (e, r); break
    return mejor or fin("La carpeta updates no tiene el juego completo (exefs y romfs).")


class Imagen:
    """El RomFS del juego partido en 0, 1, 2..."""
    def __init__(s, d):
        n = sorted((x for x in os.listdir(d) if x.isdigit()), key=int); s.f = []; a = 0
        for x in n:
            p = os.path.join(d, x); z = os.path.getsize(p); s.f.append((a, z, open(p, "rb"))); a += z
        s.size = a; h = struct.unpack("<10Q", s.lee(0, 0x50))
        if h[0] != 0x50: fin("La imagen del juego (romfs.o2n-image) no se entiende.")
        s.dt, s.ft, s.data = s.lee(h[3], h[4]), s.lee(h[7], h[8]), h[9]

    def lee(s, off, n):
        r = b""
        for a, z, f in s.f:
            if n and a <= off < a + z:
                m = min(n, a + z - off); f.seek(off - a); d = f.read(m)
                if len(d) != m: break
                r += d; off += m; n -= m
        if n: fin("La copia del juego está incompleta.")
        return r

    def archivos(s):
        ruta = {0: ""}; o = 0; padre = {}
        while o + 0x18 <= len(s.dt):
            p, = struct.unpack_from("<I", s.dt, o); n, = struct.unpack_from("<I", s.dt, o + 0x14)
            padre[o] = (p, s.dt[o + 0x18:o + 0x18 + n].decode()); o += 0x18 + (n + 3 & ~3)
        def de(e):
            if e not in ruta: ruta[e] = de(padre[e][0]) + padre[e][1] + "/"
            return ruta[e]
        o = 0
        while o + 0x20 <= len(s.ft):
            p, _, at, z, _, n = struct.unpack_from("<IIQQII", s.ft, o)
            yield de(p) + s.ft[o + 0x20:o + 0x20 + n].decode(), s.data + at, z; o += 0x20 + (n + 3 & ~3)


def sirve(nombre):
    return "NVN2" in nombre or nombre == "Pack/ZsDic.pack.zs" or nombre.startswith("Shader/") or "nvn2" in nombre


def prepara(romfs, dest):
    """Copia solo los archivos del juego que llevan shaders."""
    n = b = 0
    if romfs.endswith(".o2n-image"):
        im = Imagen(romfs); lista = [(a, None, at, z) for a, at, z in im.archivos() if sirve(a)]
    else:
        lista = []
        for c, _, fs in os.walk(romfs):
            for x in fs:
                p = os.path.join(c, x); a = os.path.relpath(p, romfs).replace(os.sep, "/")
                if sirve(a): lista.append((a, p, 0, 0))
    for a, p, at, z in lista:
        q = os.path.join(dest, *a.split("/")); os.makedirs(os.path.dirname(q), exist_ok=True)
        if p: shutil.copyfile(p, q)
        else:
            with open(q, "wb") as o:
                while z: m = min(z, 1 << 24); o.write(im.lee(at, m)); at += m; z -= m
        n += 1; b += os.path.getsize(q)
    print("  %d archivos con shaders, %d MB" % (n, b >> 20), flush=True)
    if not n: fin("En esa copia del juego no hay shaders.")


# --- todo junto ---------------------------------------------------------------

def corre(orden, amb, que):
    r = subprocess.call(orden, env=amb)
    if r: fin("Falló al %s (código %d). Copia lo que salió arriba y repórtalo en\nhttps://github.com/sthifen/Oot-GonDog/issues" % (que, r))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("carpeta", nargs="?", help="la carpeta oot-test, o la tarjeta de la Switch")
    ap.add_argument("--salida", default="shaders-listos", help="dónde dejar el resultado (shaders-listos)")
    ap.add_argument("-j", type=int, default=0, help="cuántos hilos usar")
    ap.add_argument("--herramientas", help="el .zip de herramientas ya bajado")
    ap.add_argument("--no-instalar", action="store_true", help="no preguntar si se copia a la tarjeta")
    op = ap.parse_args()
    if sys.version_info < (3, 10): fin("Hace falta Python 3.10 o más nuevo; este es el %s.\nhttps://www.python.org/downloads/" % platform.python_version())
    if platform.system() not in ZIPS or platform.machine().lower() not in ("amd64", "x86_64") or sys.maxsize < 1 << 32:
        fin("Solo hay herramientas para Windows y Linux de 64 bits (x86_64).")
    d = carpeta(op.carpeta); exefs, romfs = juego(d); print("Juego: " + d)
    sal = os.path.abspath(op.salida); os.makedirs(sal, exist_ok=True)
    if shutil.disk_usage(sal).free < 4 << 30: fin("Hacen falta unos 4 GB libres en %s." % sal)
    h = herramientas(sal, op.herramientas); T = os.path.join(sal, "trabajo"); shutil.rmtree(T, ignore_errors=True)
    ext = ".exe" if os.name == "nt" else ""; B = os.path.join(h, "bin"); R = os.path.join(h, "repo")
    amb = dict(os.environ, PYTHONUTF8="1", O2N_ZSTD=os.path.join(B, "zstd.dll" if os.name == "nt" else "libzstd.so"), DOTNET_EnableDiagnostics="0")
    j = op.j or max(1, min((os.cpu_count() or 3) - 2, 16))
    print("1 de 3: sacando los shaders de tu copia...", flush=True); prepara(romfs, os.path.join(T, "romfs"))
    corre([sys.executable, os.path.join(R, "tools", "shaders", "o2n_shextract.py"), "-j", str(j), exefs, os.path.join(T, "romfs"), os.path.join(T, "extraccion")], amb, "sacar los shaders")
    shutil.rmtree(os.path.join(T, "romfs"), ignore_errors=True)
    print("2 de 3: haciendo los rápidos (la parte larga)...", flush=True)
    corre([sys.executable, os.path.join(R, "gondog", "sthifen", "shaders-rapidos", "rapidos.py"), "--extraccion", os.path.join(T, "extraccion"), "--salida", os.path.join(T, "nuevo"), "--trabajo", os.path.join(T, "t"),
           "--nuestro", os.path.join(B, "uam-n" + ext), "--boost", os.path.join(B, "uam-b" + ext), "--nada", os.path.join(B, "nada" + ext), "--xlate", os.path.join(h, "xlate", "o2n_xlate.dll"), "-j", str(j)], amb, "hacer los shaders")
    pack = os.path.join(sal, "shaders.fix.pack"); os.replace(os.path.join(T, "nuevo", "shaders.fix.pack"), pack); shutil.rmtree(T, ignore_errors=True)
    print("3 de 3: listo.\n\nTus shaders: " + pack)
    print("Son contenido de tu juego: no los compartas.")
    viejo = os.path.join(d, "shaders.fix.pack")
    if op.no_instalar or not sys.stdin.isatty() or input("\n¿Copiarlos a %s? El que haya se guarda como shaders.fix.pack.antes (s/n): " % d).strip().lower()[:1] != "s":
        print("\nCópialo a switch/ounce2nx/games/oot-test/ de la tarjeta, y guarda antes el que tenías."); return
    try:
        shutil.copyfile(pack, viejo + ".nuevo")
        if suma(viejo + ".nuevo") != suma(pack): raise OSError("la copia no quedó igual")
        if os.path.exists(viejo): os.replace(viejo, viejo + ".antes")
        os.replace(viejo + ".nuevo", viejo)
    except OSError as e: fin("No se pudo copiar a la tarjeta (%s). El archivo sigue en %s." % (e, pack))
    print("Copiado. Expulsa la tarjeta con seguridad antes de sacarla.")


if __name__ == "__main__":
    try: main()
    except KeyboardInterrupt: sys.exit("\nCancelado.")
