"""Vytvori assemble_list.json pro Bambu Studio CLI: 4 podlozky s pevnymi pozicemi dilu."""
import json, os, sys

D = sys.argv[1]  # slozka plates (natocene STL vycentrovane na 128,128, z=0)
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from podlozky import PLATES  # noqa: E402

plates = []
for pname, items in PLATES.items():
    # kazdy kus samostatne (u kopii count>1 se pozice pocita od prvni kopie)
    # pos = posun od puvodni polohy STL (vycentrovane na 128,128)
    objs = []
    for idx, (name, cx, cy) in enumerate(items):
        objs.append({
            "path": name + ".stl",  # CLI spoustet ve slozce D (jinak by se do 3mf ulozila cela cesta)
            "count": 1,
            "filaments": [1],
            "assemble_index": [idx],
            "pos_x": [cx - 128],
            "pos_y": [cy - 128],
            "pos_z": [0.0],
        })
    plates.append({"plate_name": pname, "need_arrange": False, "objects": objs})

with open(os.path.join(D, "assemble_list.json"), "w") as f:
    json.dump({"plates": plates}, f, indent=1)
print("ok", len(plates), "podlozek")
