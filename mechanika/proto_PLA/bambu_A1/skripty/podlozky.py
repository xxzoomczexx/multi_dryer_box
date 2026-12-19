"""Posune natocene STL (vycentrovane na 128,128) na pozice na podlozce A1 256x256."""
import os, struct, sys

D = sys.argv[1]  # slozka plates (vystup priprava.py)

PLATES = {
    "1_komora_L_a_kryty": [
        ("01_komora_L", 128, 72), ("05_kryt_L", 128, 160), ("06_kryt_P", 128, 190)],
    "2_komora_P_rukav": [
        ("02_komora_P", 128, 72), ("08_rukav_a_kanal", 70, 182), ("09_kryt_5015_rukav", 170, 182)],
    "3_vanicky": [
        ("03_vanicka_L", 128, 74), ("04_vanicka_P", 128, 184)],
    "4_viko_kolebka_drobnosti": [
        ("07_viko_s_tryskou", 128, 64), ("10_kolebka", 92, 172), ("11_sloupek_se_sedlem", 190, 136),
        ("12_kolik_rukavu_tisk_4x", 215, 133), ("12_kolik_rukavu_tisk_4x", 230, 133),
        ("12_kolik_rukavu_tisk_4x", 215, 148), ("12_kolik_rukavu_tisk_4x", 230, 148),
        ("13_sedlo_ventilu", 222, 182), ("14_kotoucek_ventilu", 222, 224),
        ("17_hridelka_8mm_tisk_2x_jen_kdyz_nemas_ocel", 182, 200),
        ("17_hridelka_8mm_tisk_2x_jen_kdyz_nemas_ocel", 196, 200)],
}


def load(p):
    with open(p, "rb") as f:
        data = f.read()
    n = struct.unpack("<I", data[80:84])[0]
    return data[:80], [struct.unpack("<12fH", data[84 + i * 50: 134 + i * 50]) for i in range(n)]


for plate, items in PLATES.items():
    pd = os.path.join(D, plate)
    os.makedirs(pd, exist_ok=True)
    files = []
    for i, (name, cx, cy) in enumerate(items):
        hdr, tris = load(os.path.join(D, name + ".stl"))
        dx, dy = cx - 128, cy - 128
        out = bytearray(hdr) + struct.pack("<I", len(tris))
        xs, ys = [], []
        for t in tris:
            v = list(t)
            for k in (3, 6, 9):
                v[k] += dx; v[k + 1] += dy
                xs.append(v[k]); ys.append(v[k + 1])
            out += struct.pack("<12fH", *v)
        fn = "%02d_%s.stl" % (i + 1, name)
        with open(os.path.join(pd, fn), "wb") as f:
            f.write(out)
        files.append(fn)
        ok = min(xs) >= 2 and min(ys) >= 2 and max(xs) <= 254 and max(ys) <= 254
        print("%-28s %-45s x %6.1f..%6.1f  y %6.1f..%6.1f %s" % (plate, name, min(xs), max(xs), min(ys), max(ys), "" if ok else "  !!! MIMO PODLOZKU"))
    with open(os.path.join(pd, "soubory.txt"), "w") as f:
        f.write("\n".join(files))
