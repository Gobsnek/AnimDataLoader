"""Pack the downloads into dist/ from out/ (run tools/build.py first)."""
import re, zipfile
from pathlib import Path
R = Path(__file__).resolve().parent.parent; h = (R / "src/release.h").read_text()
N, V = (re.search(fr'{k} "(.+?)"', h)[1] for k in ("ADL_NAME", "ADL_VERSION"))
BLOCKED = {"animationdatasinglefile.txt", "animationsetdatasinglefile.txt"}
def pack(name, items):
    (R / "dist").mkdir(exist_ok=True)
    with zipfile.ZipFile(R / "dist" / name, "w", zipfile.ZIP_DEFLATED) as o:
        for src, dst in items:
            s = R / src
            for p in [s] if s.is_file() else sorted(x for x in s.rglob("*") if x.is_file() and "__pycache__" not in x.parts):
                assert p.name.lower() not in BLOCKED, p
                i = zipfile.ZipInfo(dst if s.is_file() else f"{dst}/{p.relative_to(s).as_posix()}", (2026, 12, 31, 12, 0, 0))
                i.compress_type = zipfile.ZIP_DEFLATED; i.external_attr = 0o644 << 16; o.writestr(i, p.read_bytes())
    print(name)
pack(f"{N}-{V}.zip", [(f"out/{N}.dll", f"SKSE/Plugins/{N}.dll"), ("docs/licenses.txt", f"SKSE/Plugins/{N}-licenses.txt"),
                      ("LICENSE", f"SKSE/Plugins/{N}-LICENSE.txt"), ("EXCEPTIONS.md", f"SKSE/Plugins/{N}-EXCEPTIONS.md")])
pack(f"{N}-AuthorsKit-{V}.zip", [("authors", f"{N} authors kit"), ("LICENSE", f"{N} authors kit/LICENSE"), ("EXCEPTIONS.md", f"{N} authors kit/EXCEPTIONS.md")])
top = [p.name for p in R.iterdir() if p.name not in (".git", "out", "dist")]
pack(f"{N}-Source-{V}.zip", [(t, f"{N}-{V}/{t}") for t in sorted(top)])
