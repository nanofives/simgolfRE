"""P43B item 3 (2026-12-09): the tray's light rail stopped at the upper tab's socket on the building, elevation and amenities palettes,
as p43_crown.py did on the terrain palette (item 1).

The four palette trays share one silhouette and one chrome (els_trays.py): the light rail is the rect x 254..797, y 494..497.5, drawn
after the upper tab's socket, so it runs across the socket (a pale band over x 254..257 and over the socket's right ring x 286..290).
On every tray's art the socket's own ring pixels are there and the rail's light pixels start at x 290 (BuildingPanel.pcx,
ElevationPanel.pcx, AmenitiesPanel.pcx rows 494..497, read by `--art`). The rail becomes the rect minus the socket circle
(271.5, 500.7) r 19.2 (els_trays.R1). Nothing else of the scenes changes; no icon is touched.

    py -3.12 p43_rails.py --art      # print the art's pixels left and right of the socket on rows 494..497 of each tray
    py -3.12 p43_rails.py --write    # clip the rail in building-palette, elevation-palette and amenities-palette .json

Run it from inside a worker tree (it writes the scenes next to it).
"""
import json
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", "..", ".."))
SCENES = os.path.join(ROOT, "re", "tools", "uivec", "scenes", "hud_palettes")
IDS = ("building-palette", "elevation-palette", "amenities-palette")
RAIL = "tray: light rail along the top"
SOCKET = {"t": "circle", "c": [271.5, 500.7], "r": 19.2}


def art():
    from PIL import Image
    for el in IDS:
        st = json.load(open(os.path.join(SCENES, el + ".json"), encoding="utf-8"))["states"]["idle"]
        im = Image.open(os.path.join(ROOT, "original", st["sheet"])).convert("RGB")
        print(el, st["sheet"])
        for y in range(494, 498):
            left = " ".join("%02x%02x%02x" % im.getpixel((x, y)) for x in range(252, 259))
            right = " ".join("%02x%02x%02x" % im.getpixel((x, y)) for x in range(284, 294))
            print("  %d  x 252..258: %s  |  x 284..293: %s" % (y, left, right))


def write():
    for el in IDS:
        p = os.path.join(SCENES, el + ".json")
        d = json.load(open(p, encoding="utf-8"))
        rails = [L for it in d["states"]["idle"]["scene"] for L in it.get("layers", []) if L.get("name") == RAIL]
        assert len(rails) == 1, (el, len(rails))
        if rails[0]["shape"].get("t") == "sub":
            print(el, "already clipped")
            continue
        rails[0]["shape"] = {"t": "sub", "a": rails[0]["shape"], "b": dict(SOCKET)}
        with open(p, "w", encoding="utf-8", newline="\n") as f:   # the scene files' own form (hp.save_scene: one line)
            f.write(json.dumps(d))
        print("wrote", p)


if __name__ == "__main__":
    if "--art" in sys.argv:
        art()
    if "--write" in sys.argv:
        write()
