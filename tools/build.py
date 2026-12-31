"""Build the plugin and the tests, run the tests. Works from any folder.
  python tools/build.py --base DIR [--gxx PATH]
--base  folder with animationdatasinglefile.txt and animationsetdatasinglefile.txt from the game's own archives. They belong to
        Bethesda and are not included: extract them yourself. Without --base only the plugin is built.
--gxx   MinGW-w64 g++ (C++20, posix threads). Default: x86_64-w64-mingw32-g++-posix or, on Windows, g++ on the PATH.
On Linux the DLL is cross-compiled and the tests run natively, with tests/linux standing in for windows.h."""
import argparse, concurrent.futures as cf, os, re, shutil, subprocess, sys
from pathlib import Path
R = Path(__file__).resolve().parent.parent; OUT = R / "out"; WIN = os.name == "nt"
A = argparse.ArgumentParser(); A.add_argument("--gxx"); A.add_argument("--base", type=Path); A = A.parse_args()
gxx = A.gxx or shutil.which("x86_64-w64-mingw32-g++-posix") or (shutil.which("g++") if WIN else None)
if not gxx: sys.exit("no MinGW-w64 g++ found: give one with --gxx")
if A.base and not (A.base / "animationdatasinglefile.txt").exists(): sys.exit(f"no animationdatasinglefile.txt in {A.base}")
NAME = re.search(r'ADL_NAME "(.+?)"', (R / "src/release.h").read_text())[1]
OUT.mkdir(exist_ok=True)
ENV = dict(os.environ, TMP=str(OUT), TEMP=str(OUT), PATH=str(Path(gxx).parent) + os.pathsep + os.environ["PATH"])
F = ["-std=c++20", "-O2", "-Wall", "-Wextra"]; STATIC = ["-static", "-s"]
def cc(tool, name, src, extra): return subprocess.run([tool, *F, *extra[0], *[str(R / s) for s in src], "-o", str(OUT / name), *extra[1]], env=ENV).returncode
test, full = (OUT / (n + (".exe" if WIN else "")) for n in ("test", "full"))
with cf.ThreadPoolExecutor(3) as p:
    jobs = [p.submit(cc, gxx, NAME + ".dll", ["src/plugin.cpp", "src/merge.cpp", "src/sources.cpp"], (STATIC + ["-Wl,--no-insert-timestamp"], ["-shared", "-lole32", "-luuid", "-lshell32", "-ladvapi32"]))]
    if A.base: jobs.append(p.submit(cc, gxx if WIN else "g++", test.name, ["tests/test.cpp", "src/merge.cpp", "src/sources.cpp"], (STATIC if WIN else ["-I" + str(R / "tests/linux")], [])))
    if A.base: jobs.append(p.submit(cc, gxx if WIN else "g++", full.name, ["tests/full.cpp", "src/merge.cpp", "src/sources.cpp"], (STATIC if WIN else ["-I" + str(R / "tests/linux")], [])))
    if any([j.result() for j in jobs]): sys.exit("build failed")
if not A.base: print("plugin built, tests skipped (no --base)"); sys.exit()
d = R / "tests/data"
rc = subprocess.run([str(full), str(A.base), str(OUT)]).returncode
sys.exit(rc or subprocess.run([str(test), str(A.base), str(OUT), str(d / "example/meshes"), str(d / "other/meshes")]).returncode)
