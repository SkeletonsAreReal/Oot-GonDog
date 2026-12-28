#!/usr/bin/env python3
"""Uso interno: arma herramientas-shaders-{linux,windows}.zip de los programas ya compilados. empaquetar.py COMPILADOS DOTNET SALIDA"""
import glob, os, sys, zipfile
A = os.path.dirname(os.path.abspath(__file__)); R = os.path.abspath(os.path.join(A, *[".."] * 4)); H, DN, SAL = sys.argv[1:4]
REPO = glob.glob(R + "/tools/shaders/*.py") + glob.glob(R + "/tools/host/*.py") + glob.glob(R + "/gondog/sthifen/shaders-rapidos/*.*") + [R + "/gondog/sthifen/prueba80/one-probe-80.txt", R + "/LICENSE"]
REPO = [p for p in REPO if not p.endswith("hacer_shaders.py")]  # lleva la huella de estos zips
REPO += [R + "/scripts/o2n_profile.py"] + glob.glob(R + "/tools/shaders/uam/*.*")
REPO += [os.path.join(d, f) for d, _, fs in os.walk(R + "/games/oot-test") for f in fs if f != "local.ini"]
LIC = {"uam.txt": H + "/n/src/LICENSE", "Ounce2NX-Boost.txt": H + "/b/LICENSE", "zstd.txt": H + "/zstd-1.5.7/LICENSE", "dotnet.txt": DN + "/LICENSE.txt", "dotnet-terceros.txt": DN + "/ThirdPartyNotices.txt"}
for p in glob.glob(R + "/third_party/ryujinx-shader/*"):
    if os.path.isfile(p) and any(x in os.path.basename(p).upper() for x in ("LICENSE", "THIRD", "NOTICE")): LIC["ryujinx-" + os.path.basename(p)] = p
for so, x, lib, ex in (("linux", "xlate-linux-x64", ("libzstd-lin.so", "libzstd.so"), ("", "nada-lin")), ("windows", "xlate-win-x64", ("libzstd-win.dll", "zstd.dll"), (".exe", "nada-win.exe"))):
    with zipfile.ZipFile("%s/herramientas-shaders-%s.zip" % (SAL, so), "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        def pon(p, n):
            i = zipfile.ZipInfo(n, (2026, 12, 27, 0, 0, 0)); i.compress_type = zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16
            with open(p, "rb") as f: z.writestr(i, f.read())
        for v in "nb": pon("%s/sal/uam-%s%s" % (H, v, ex[0]), "bin/uam-%s%s" % (v, ex[0]))
        pon(H + "/sal/" + ex[1], "bin/nada" + ex[0]); pon(H + "/sal/" + lib[0], "bin/" + lib[1]); pon(A + "/zstd.py", "repo/tools/shaders/backports/zstd.py"); z.writestr(zipfile.ZipInfo("repo/tools/shaders/backports/__init__.py", (2026, 12, 27, 0, 0, 0)), "")
        for p in sorted(os.listdir(H + "/" + x)):
            if os.path.isfile(H + "/" + x + "/" + p) and p != "libcoreclrtraceptprovider.so": pon(H + "/" + x + "/" + p, "xlate/" + p)
        for p in sorted(REPO): pon(p, "repo/" + os.path.relpath(p, R))
        for n, p in sorted(LIC.items()): pon(p, "licencias/" + n)
    print(so, os.path.getsize(z.filename) >> 20, "MB")
