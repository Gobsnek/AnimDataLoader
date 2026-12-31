"""Prints the animation file lines for FullCharacter.txt: the count, then three lines per HKX file.

  python hashes.py "C:\\MyMod\\meshes\\actors\\MyCreature\\Animations"

The folder must lie under a "meshes" folder. Only HKX files directly in it are listed. Needs Python 3."""
import os, sys

def crc(text):
    c = 0
    for b in text.lower().encode("cp1252"):
        c ^= b
        for _ in range(8): c = c >> 1 ^ (0xEDB88320 if c & 1 else 0)
    return c

def lines(folder):
    full = os.path.abspath(folder).replace("/", "\\").rstrip("\\"); low = full.lower()
    i = low.rfind("\\meshes\\")
    if i < 0: sys.exit('the folder must lie under a "meshes" folder, as in the mod')
    names = sorted((f[:-4] for f in os.listdir(folder) if f.lower().endswith(".hkx")), key=str.lower)
    if not names: sys.exit("no HKX files in this folder")
    out = [str(len(names))]
    for n in names: out += [str(crc(low[i + 1:])), str(crc(n)), "7891816"]
    return out

if __name__ == "__main__":
    if len(sys.argv) != 2 or not os.path.isdir(sys.argv[1]): sys.exit(__doc__)
    print("\n".join(lines(sys.argv[1])))
