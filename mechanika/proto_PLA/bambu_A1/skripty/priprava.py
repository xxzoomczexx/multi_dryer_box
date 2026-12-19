"""Priprava pro Bambu Studio CLI: zplosti profily (A1 0.4, proces, filament uzivatele) a natoci STL do polohy pro tisk.
Pouziti: python priprava.py <vystupni_slozka>
Potom: python podlozky.py <slozka> (kontrola pozic) a python projekt.py <slozka> (assemble_list.json),
v <slozka>: bambu-studio.exe --load-assemble-list assemble_list.json --load-settings "machine.json;process.json"
            --load-filaments filament.json --export-3mf projekt.3mf
"""
import glob, json, os, struct, math, sys

BBL = r"C:/Program Files/Bambu Studio/resources/profiles/BBL"
# uzivatelske presety Bambu Studia (slozka = ID uctu, najde se sama)
USERS = [d for d in glob.glob(os.path.expandvars(r"%APPDATA%/BambuStudio/user/*")) if os.path.isdir(d)]
SRC = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))  # mechanika/proto_PLA
OUT = sys.argv[1]
os.makedirs(OUT, exist_ok=True)


def find(cat, name):
    bases = [os.path.join(u, cat, s) for u in USERS for s in ("", "base")] + [os.path.join(BBL, cat)]
    for base in bases:
        p = os.path.join(base, name + ".json")
        if os.path.exists(p):
            return p
    raise FileNotFoundError(cat + "/" + name)


def resolve(cat, name):
    with open(find(cat, name), encoding="utf-8") as f:
        d = json.load(f)
    parent = d.get("inherits")
    if parent:
        base = resolve(cat, parent)
        base.update(d)
        d = base
    d.pop("inherits", None)
    return d


def write(cat, name, fname, overrides=None):
    d = resolve(cat, name)
    if overrides:
        d.update(overrides)
    p = os.path.join(OUT, fname)
    with open(p, "w", encoding="utf-8") as f:
        json.dump(d, f, indent=1)
    return p


write("machine", "Bambu Lab A1 0.4 nozzle", "machine.json")
# rychla varianta pro fitment check (0.20 Standard / 3 steny = 33 h, tohle = 26.5 h)
write("process", "0.28mm Extra Draft @BBL A1", "process.json", {
    "enable_support": "1",
    "support_type": "tree(auto)",
    "support_threshold_angle": "35",
    "support_on_build_plate_only": "0",
    "sparse_infill_density": "8%",
    "sparse_infill_pattern": "grid",
    "wall_loops": "2",
    "brim_type": "auto_brim",
})
write("filament", "alzament-basic", "filament.json")


# --- STL orientation -------------------------------------------------------
def read_stl(p):
    with open(p, "rb") as f:
        data = f.read()
    n = struct.unpack("<I", data[80:84])[0]
    tris = []
    for i in range(n):
        v = struct.unpack("<12f", data[84 + i * 50: 84 + i * 50 + 48])
        tris.append([v[3:6], v[6:9], v[9:12]])
    return tris


def rot(v, ax, deg):
    a = math.radians(deg); c = math.cos(a); s = math.sin(a)
    x, y, z = v
    if ax == "x":
        return (x, y * c - z * s, y * s + z * c)
    if ax == "y":
        return (x * c + z * s, y, -x * s + z * c)
    return (x * c - y * s, x * s + y * c, z)


def write_stl(p, tris):
    out = bytearray(b"PLA prototyp susicka".ljust(80, b" "))
    out += struct.pack("<I", len(tris))
    for t in tris:
        a, b, c = t
        u = [b[i] - a[i] for i in range(3)]; w = [c[i] - a[i] for i in range(3)]
        nx = u[1] * w[2] - u[2] * w[1]; ny = u[2] * w[0] - u[0] * w[2]; nz = u[0] * w[1] - u[1] * w[0]
        l = math.sqrt(nx * nx + ny * ny + nz * nz) or 1.0
        out += struct.pack("<12fH", nx / l, ny / l, nz / l, *a, *b, *c, 0)
    with open(p, "wb") as f:
        f.write(out)


# name -> list of rotations (applied in order)
ORIENT = {
    "01_komora_L": [("y", -90)],      # na vnejsi leve stene
    "02_komora_P": [("y", 90)],       # na vnejsi prave stene
    "03_vanicka_L": [],
    "04_vanicka_P": [],
    "05_kryt_L": [],                  # nastojato na spodni hrane
    "06_kryt_P": [],
    "07_viko_s_tryskou": [("x", 180)],  # horni plochou dolu
    "08_rukav_a_kanal": [],
    "09_kryt_5015_rukav": [],
    "10_kolebka": [],
    "11_sloupek_se_sedlem": [],
    "12_kolik_rukavu_tisk_4x": [("y", 90)],  # hlavou dolu
    "13_sedlo_ventilu": [],
    "14_kotoucek_ventilu": [],
    "17_hridelka_8mm_tisk_2x_jen_kdyz_nemas_ocel": [("x", 90)],
}
for name, rots in ORIENT.items():
    tris = read_stl(os.path.join(SRC, name + ".stl"))
    for ax, deg in rots:
        tris = [[rot(v, ax, deg) for v in t] for t in tris]
    xs = [v[0] for t in tris for v in t]; ys = [v[1] for t in tris for v in t]; zs = [v[2] for t in tris for v in t]
    cx = (min(xs) + max(xs)) / 2; cy = (min(ys) + max(ys)) / 2; z0 = min(zs)
    tris = [[(v[0] - cx + 128, v[1] - cy + 128, v[2] - z0) for v in t] for t in tris]
    write_stl(os.path.join(OUT, name + ".stl"), tris)
    print("%-45s %.0f x %.0f x %.0f" % (name, max(xs) - min(xs), max(ys) - min(ys), max(zs) - min(zs)))
