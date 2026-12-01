"""P42B (log/roadmap/P42/BRIEF.md, Mariano's G35 answers 1 and 2): the speed button at place B and its states.

G35-1: the speed button moves to place B of the P33A question (log/roadmap/P33/P33A_q1_placement.png): FULL size, in the line of the
i / pause / wrench buttons. Round 1 used the P33A mockup's centre (151, 585), over the wrench's right side (now place "b0").
Round 2 (Mariano: "it's a little bit to the left of where it is right now, right over the divider line in the UI"; not over the
wrench): the dividers near the button in the tray scene are the GROOVE (navy band, radial profile centred (19.97, 720.08), centre
line r 198.3) and the CABLES (light lines from each button down to the frame; the pause's runs (101.8, 576.6) .. (90.4, 600.6)).
A little left of the old small place A (105, 590), on the pause's cable, clear of the pause and the wrench: (94.10, 591.84), the
rim's last 5 rows below the frame (log/roadmap/P42/P42B_work/speed_candidates.py, P42B_judge/speed_place_candidates_*.png; the
other spots are app option values: b1 (95, 589) on the same cable touching the pause, b2 (166, 586) on the groove past the wrench).

The drawing at B is the tray's own pause button (hud-mode-base item 9, approved: cast shadow, navy rim r 13.14, glass body r 12.14
lit by the measured tan bevel) MOVED by the whole-pixel vector (-13, 24): pause centre (107.10, 567.84) -> (94.10, 591.84), so at
1x its rim, body and shadow are the pause's own pixels (no resampling, no new radius). The pause's
bars become 1 / 2 / 3 right-pointing triangles (speed 1 / 2 / 4) in the bars' navy: the P33A pixel-grid numbers (height 9, widths
7 / 5.5 / 4.3, optical shift right 0.7 / 0.3 / 0.3, corners 0.6) scaled from the 0.76 button to full size (x 1 / 0.76) about the body
centre, corners rounded 0.6 / 0.76 = 0.79 px. The cast shadow keeps the
pause's measured offset, radius, softness and alpha, without the tray socket clip (the button sits on the plate, not in a socket).

States (one base, paint-only alterations: states.py derives them as exact patches):
  item 1 (ships alone): idle = the tray's tan; hover = the pause's yellow light (round 7's hover, unchanged behaviour, full size).
  item 2 (Mariano judges): idle = the tray's tan; hover = the light measured on the pause's own hover cell (3mainLowerLeft.pcx
          600,300: showMainRadialMenu.draw stretchBlits the column-600 cells over the hovered spot: hud_palettes_map.tsv shows
          hud-info 600,250 and hud-tools 600,350 drawn there, the 650 column never); lit = the pause's lit face (the paused blink's
          yellow, cell 650,300, hud-pause's approved yellow body) at 2x / 4x; lit-hover = lit + (hover - idle), the hover's lightening
          applied to the lit paint (no art exists for it: the original draws the blink after the hover, so the yellow hides it).
          The port lights 2x / 4x only; 1x carries the lit states too because --speed-lit off draws round 7's look (the hover
          in the yellow lit paint) from them.

    py -3.12 p42_speed.py item1|item2 [--judge]
writes re/tools/uivec/scenes/hud_palettes/hud-speed-b-<1x|2x|4x>.json (+ the manifest rows); --judge: the comparison sheets in
log/roadmap/P42/P42B_judge/ (art LEFT, drawing RIGHT, every state, 1x and 4x).
"""
import copy
import csv
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hp  # noqa: E402
import geom as G  # noqa: E402
from hp import sdf  # noqa: E402
import bubble as BU  # noqa: E402

SC = os.path.join(hp.UIVEC, "scenes", "hud_palettes")
MANIFEST = os.path.join(hp.UIVEC, "scenes", "manifest.tsv")
JUDGE = os.path.join(hp.ROOT, "log", "roadmap", "P42", "P42B_judge")
SHEET = "Interface/3mainLowerLeft.pcx"
MOVE = (-13, 24)                   # tray pause -> place B (whole pixels; round 1: (44, 18), now place b0)
SA = 1.0 / 0.76                    # the A button's glyph numbers -> full size
TH = 9.0 * SA
TW = {1: 7.0 * SA, 2: 5.5 * SA, 3: 4.3 * SA}
SHIFT = {1: 0.7 * SA, 2: 0.3 * SA, 3: 0.3 * SA}
ROUND = 0.6 * SA
LEVELS = (("1x", 1), ("2x", 2), ("4x", 3))
WIN = (84, 540, 88, 60)            # comparison window on the root (x, y, w, h): pause, wrench and B


def load(eid):
    with open(os.path.join(SC, eid + ".json"), encoding="utf-8") as f:
        return json.load(f)


def tray_pause():
    it = load("hud-mode-base")["states"]["idle"]["scene"][9]
    assert it["layers"][3]["name"].startswith("left bar")
    return it


def yellow_fill():
    """the pause's lit face (paused blink): the approved hud-pause 'hover' body bevel (round 9)"""
    for it in load("hud-pause")["states"]["hover"]["scene"]:
        for L in it.get("layers", []):
            if L.get("name", "").startswith("button: body"):
                return copy.deepcopy(L["fill"])
    raise SystemExit("hud-pause hover body not found")


def tri_shape(x0, w, cy, h, r):
    """a right-pointing triangle (back edge x0, tip x0 + w, height h, centred on cy), corners rounded by r (inset about the incentre,
    grown back)"""
    A, B, C = np.array([x0, cy - h / 2]), np.array([x0 + w, cy]), np.array([x0, cy + h / 2])
    a, b, c = np.linalg.norm(B - C), np.linalg.norm(A - C), np.linalg.norm(A - B)
    inc = (a * A + b * B + c * C) / (a + b + c)
    s = (a + b + c) / 2
    rin = math.sqrt(s * (s - a) * (s - b) * (s - c)) / s
    k = (rin - r) / rin
    P = [inc + (p - inc) * k for p in (A, B, C)]
    return G.grow(G.poly(*[(round(float(p[0]), 4), round(float(p[1]), 4)) for p in P]), r)


def centre():
    c = tray_pause()["layers"][2]["shape"]["c"]
    return c[0] + MOVE[0], c[1] + MOVE[1]


def glyph(n):
    cx, cy = centre()
    tw = TW[n]
    x0 = cx - tw * n / 2 + SHIFT[n]
    return [tri_shape(x0 + i * tw, tw, cy, TH, ROUND) for i in range(n)]


# ------------------------------------------------------------------------------------------------ the hover light (item 2)
def hover_fill():
    """the bevel of the pause's own hover cell (600,300): least squares over its body pixels (bars and their 1 px edge left out),
    the same stops as the tray's tan, anchored on the body circle of that cell (hud-pause idle body, round 9)"""
    rgb, mask = hp.BR.sheet(SHEET)
    idle = load("hud-pause")["states"]["idle"]["scene"]
    body = bars = None
    for it in idle:
        for L in it.get("layers", []):
            n = L.get("name", "")
            if n == "button: body":
                body = L
            if n.startswith("button: left bar") or n.startswith("button: right bar"):
                bars = (bars or []) + [L["shape"]]
    cx, cy = body["shape"]["c"]
    r = body["shape"]["r"]
    x0, y0, w, h = 596, 296, 40, 40
    jj, ii = np.mgrid[0:h, 0:w]
    X, Y = x0 + ii + 0.5, y0 + jj + 0.5
    inside = sdf.sd(body["shape"], X, Y) < -0.75
    for b in bars:
        inside &= sdf.sd(b, X, Y) > 1.0
    inside &= mask[y0:y0 + h, x0:x0 + w]
    stops = tray_pause()["layers"][2]["fill"]["bevel"]["stops"]
    f = BU.measure_bevel(rgb[y0:y0 + h, x0:x0 + w].astype(float), inside, x0, y0, (cx, cy, r), stops=list(stops))
    # residual of the fit (what the measured paint leaves on the art)
    pred = sdf.paint(dict(f, bevel=dict(f["bevel"], of=body["shape"])), X, Y)
    res = np.abs(pred - rgb[y0:y0 + h, x0:x0 + w])[inside]
    return f, {"pixels": int(inside.sum()), "rmse": [round(float(v), 2) for v in np.sqrt((res ** 2).mean(0))],
               "body": [round(cx, 3), round(cy, 3), round(r, 3)]}


def tan_fill():
    return copy.deepcopy(tray_pause()["layers"][2]["fill"])


def lit_hover(lit, idle, hov):
    """lit + (hover - idle), per stop and term"""
    out = copy.deepcopy(lit)
    for k in range(len(out["bevel"]["coef"])):
        for t in range(5):
            out["bevel"]["coef"][k][t] = [round(lit["bevel"]["coef"][k][t][c] + hov["bevel"]["coef"][k][t][c]
                                                - idle["bevel"]["coef"][k][t][c], 2) for c in range(3)]
    return out


# ------------------------------------------------------------------------------------------------ the scene
def scene(n, fill, state_word):
    tray = tray_pause()
    shadow_t, rim_t, body_t, lb_t = (copy.deepcopy(L) for L in tray["layers"][:4])
    dx, dy = MOVE
    shadow = {"shape": G.moved(shadow_t["shape"], dx, dy), "fill": shadow_t["fill"], "alpha": shadow_t["alpha"],
              "soft": shadow_t["soft"], "name": "the cast shadow: the pause button's measured shadow, moved with it (no socket clip)"}
    rim = {"shape": G.moved(rim_t["shape"], dx, dy), "fill": rim_t["fill"], "name": "rim: the pause's navy rim (r 13.14), moved"}
    body_s = G.moved(body_t["shape"], dx, dy)
    f = copy.deepcopy(fill)
    f["bevel"]["of"] = body_s
    body = {"shape": body_s, "fill": f, "name": f"body: the pause's glass body (r 12.14), {state_word}"}
    layers = [shadow, rim, body]
    for i, t in enumerate(glyph(n)):
        layers.append({"shape": t, "fill": lb_t["fill"], "clip": body_s,
                       "name": f"triangle {i + 1} of {n}: pointing right, {TH:.2f} tall, {TW[n]:.2f} wide, corners rounded "
                               f"{ROUND:.2f} px (the pause bars' navy)"})
    cx, cy = centre()
    R = rim["shape"]["r"]
    box = [int(math.floor(cx - R - 3)), int(math.floor(cy - R - 3)), int(math.ceil(cx + R + 3)), int(math.ceil(cy + R + 3))]
    return [{"box": box, "layers": layers}]


def states_for(item, n):
    tan, yel = tan_fill(), yellow_fill()
    if item == "item1":
        return {"idle": (tan, "the tray's tan light"), "hover": (yel, "the pause's yellow light (round 7's hover)")}
    hov, _ = hover_fill()
    out = {"idle": (tan, "the tray's tan light"), "hover": (hov, "the light measured on the pause's hover cell (600,300)")}
    out["lit"] = (yel, "the pause's lit face (the paused blink's yellow)")
    out["lit-hover"] = (lit_hover(yel, tan, hov), "lit + the hover's lightening")
    return out


def bbox(items):
    x0 = min(it["box"][0] for it in items)
    y0 = min(it["box"][1] for it in items)
    x1 = max(it["box"][2] for it in items)
    y1 = max(it["box"][3] for it in items)
    return [x0, y0, x1 - x0, y1 - y0]


def write_scenes(item):
    rows = []
    for nm, n in LEVELS:
        eid = f"hud-speed-b-{nm}"
        st = {s: scene(n, f, w) for s, (f, w) in states_for(item, n).items()}
        cut = bbox([it for sc in st.values() for it in sc])
        doc = {"id": eid, "coords": "source sheet pixels",
               "note": ("P42B: the port's own speed button at place B (G35-1 round 2: full size on the pause's cable, centre (94.10, 591.84)): "
                        "the tray's pause moved by (-13, 24) with 1 / 2 / 3 triangles; screen pixels of the 800 x 600 root on the "
                        "pseudo sheet @root, drawn by id (uvg_find) at no offset (gfx_hud.cpp)"),
               "states": {s: {"sheet": "@root", "cut": cut, "scene": sc} for s, sc in st.items()}}
        with open(os.path.join(SC, eid + ".json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(doc, f)
        rows.append(eid)
    with open(MANIFEST, encoding="utf-8", newline="") as f:
        lines = f.read().splitlines()
    keep = [ln for ln in lines if not ln.startswith("hud_palettes\thud-speed-b-")]
    src = "re/tools/uivec/areas/hud_palettes/p42_speed.py " + item
    keep += [f"hud_palettes\t{eid}\tP42\t{src}" for eid in rows]
    with open(MANIFEST, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(keep) + "\n")
    print("wrote", rows)


# ------------------------------------------------------------------------------------------------ judge sheets
def tray_items():
    return [it for it in load("hud-mode-base")["states"]["idle"]["scene"] if "layers" in it]


def art_window(cell=None):
    """the art tray at WIN (1x, float RGB); cell = (sheet x, y, w, h, at x, at y) pasted over it (the original's hover / blink)"""
    rgb, mask = hp.BR.sheet(SHEET)
    x, y, w, h = WIN
    a = rgb[y:y + h, x:x + w].astype(float).copy()
    a[~mask[y:y + h, x:x + w]] = hp.FLAT
    if cell:
        cx, cy, cw, ch, ax, ay = cell
        s = rgb[cy:cy + ch, cx:cx + cw].astype(float)
        sm = mask[cy:cy + ch, cx:cx + cw]
        sub = a[ay - y:ay - y + ch, ax - x:ax - x + cw]
        sub[sm] = s[sm]
    return a


def render(items, z):
    x, y, w, h = WIN
    img = np.empty((h * z, w * z, 3))
    img[:] = hp.FLAT
    sdf.render(items, img, z, origin=(x, y))
    return img


def up(a, z):
    return np.asarray(Image.fromarray(np.clip(a + 0.5, 0, 255).astype(np.uint8)).resize((a.shape[1] * z, a.shape[0] * z),
                                                                                      Image.NEAREST), float)


def label(img, t):
    im = Image.fromarray(np.clip(img + 0.5, 0, 255).astype(np.uint8))
    d = ImageDraw.Draw(im)
    d.rectangle([0, 0, 6 * len(t) + 6, 12], fill=(30, 30, 30))
    d.text((3, 0), t, fill=(255, 255, 0))
    return np.asarray(im, float)


def grid(rows, out):
    gap = 6
    W = max(sum(c.shape[1] for c in r) + gap * (len(r) - 1) for r in rows)
    H = sum(max(c.shape[0] for c in r) for r in rows) + gap * (len(rows) - 1)
    big = np.zeros((H, W, 3)) + 30
    y = 0
    for r in rows:
        x = 0
        for c in r:
            big[y:y + c.shape[0], x:x + c.shape[1]] = c
            x += c.shape[1] + gap
        y += max(c.shape[0] for c in r) + gap
    Image.fromarray(np.clip(big + 0.5, 0, 255).astype(np.uint8)).save(out)
    print("wrote", out)


def judge(item):
    os.makedirs(JUDGE, exist_ok=True)
    tray = tray_items()
    # the art: the tray's pause (idle), its hover cell (600,300) and its lit cell (650,300) where the original draws them
    # (the 650 cell at (94, 553); the 600 cell one row lower: its body circle sits 1 px higher in its cell, hud-pause idle / hover)
    arts = [("art: pause idle (tray)", None), ("art: pause hover (cell 600,300)", (600, 300, 36, 38, 94, 554)),
            ("art: pause lit (cell 650,300)", (650, 300, 36, 38, 94, 553))]
    for z, tag in ((1, "1x"), (4, "4x")):
        rows = [[label(up(art_window(c), max(z, 2) if z == 1 else z), t) for t, c in arts]]
        for nm, n in LEVELS:
            row = []
            for s, (f, w) in states_for(item, n).items():
                img = render(tray + scene(n, f, w), z)
                if z == 1:
                    img = up(img, 2)
                row.append(label(img, f"P42B {nm} {s}" + (" (1x, shown x2)" if z == 1 else " (4x)")))
            rows.append(row)
        grid(rows, os.path.join(JUDGE, f"speed_{item}_{tag}.png"))


def main(argv):
    item = argv[0] if argv else "item1"
    if item not in ("item1", "item2"):
        raise SystemExit(__doc__)
    if "--measure" in argv:
        print(json.dumps(hover_fill()[1]))
        return 0
    write_scenes(item)
    if "--judge" in argv:
        judge(item)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
