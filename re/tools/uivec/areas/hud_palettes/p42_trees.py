"""P42B item 3 (G35-3a; round 2, Mariano: "Yes, build it"): the terrain palette's tree buttons, a drawn pedestal and the tree from the
world art.

The strip (loadWorldAssets' tool-strip cut of <theme>TerrainButtons.pcx, port gfx_hud.cpp b_world_images: x 0x208 + 0x50 k, rows
y 0 / 0x96 / 0x12c with the type's sizes kStrip) holds drawTerrainToolbar's icons of tools 13 / 14 / 15 (icon g_sprites570cb8 + 0x2c
(k + 4 i): k = 0 idle, 1 hover, 2 selected), the tile types 13 tree, 14 pine, 15 palm. Each icon is a plinth (the terrain swatches'
box: top, ring, two faces) with the tile's world tree standing on it and the tree's shadow beside it.

The tree: the world's own grown frame of that tree (log/roadmap/P42/P42B_work/tree_fit.py: the icons ARE those frames at scale 1.00,
rmse 8-16 on park / desert / links; above rmse 50, the desert and tropical palms and links' scots pine, no world frame is the
icon's tree (tree_refit*.py, every bank, facing, growth frame and palette tried): those three icons stay art whole, as item 8's
driving range), drawn by the port's gfx_tthumb.cpp from the backend's cells (crisp texels, area coverage at the
window's scale) at the placement the fit measured; gfx_tthumb_table.inc is written here from tree_fit.tsv.
The pedestal (this file, the scenes): the top is the terrain swatch cell (0, 0)'s top of the same sheet (nothing stands on it; its
four edges measured, measure_top3), moved so its bottom vertex lies on the icon's (the ring's two lower edges, measured per look);
a 1.9 px navy ring (gold for the selected look, with the 0.8 px outer gold band of the amenities buttons), the two faces with their
measured gradients down to the plinth's bottom outline (the icon's lowest opaque pixel per column, two lines). Kept as art: the top's
dirt and grass inside the ring. The tree's soft shadow beside the plinth is a drawn soft ellipse (the moments of the icon's shadow
pixels). The looks share every shape, so states.py reads them as paint and whole-pixel moves.

    py -3.12 p42_trees.py [--write] [--table] [--judge]
      --write  re/tools/uivec/scenes/hud_palettes/terrain-tree-<theme>-<row>.json (+ manifest rows)
      --table  port/src/sim/gfx_tthumb_table.inc (from log/roadmap/P42/P42B_work/tree_fit.tsv)
      --judge  log/roadmap/P42/P42B_judge/trees_<theme>_{1x,4x}.png (art as now LEFT, drawing RIGHT, three trees x three looks)
"""
import json
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import hp  # noqa: E402
import bubble as B  # noqa: E402
import geom as G  # noqa: E402
from hp import sdf  # noqa: E402
import p42_corner as C  # noqa: E402

SC = os.path.join(hp.UIVEC, "scenes", "hud_palettes")
MANIFEST = os.path.join(hp.UIVEC, "scenes", "manifest.tsv")
JUDGE = os.path.join(hp.ROOT, "log", "roadmap", "P42", "P42B_judge")
FIT = os.path.join(hp.ROOT, "log", "roadmap", "P42", "P42B_work", "tree_fit.tsv")
TABLE = os.path.join(hp.ROOT, "port", "src", "sim", "gfx_tthumb_table.inc")
SHEETS = ["Interface/ParkLandTerrainButtons.pcx", "Interface/DesertTerrainButtons.pcx", "Interface/TropicalTerrainButtons.pcx",
          "Interface/LinksTerrainButtons.pcx"]
THEMES = ["park", "desert", "tropical", "links"]
KSTRIP = [(0x41, 0x54, 0x3E, 0x46, 0x3E, 0x58), (0x4B, 0x4A, 0x3E, 0x43, 0x41, 0x68), (0x48, 0x4F, 0x3E, 0x51, 0x41, 0x68),
          (0x43, 0x54, 0x3E, 0x58, 0x43, 0x4C)]
LOOKS = ["idle", "hover", "selected"]
TREES = ["tree", "pine", "palm"]
GOLD_BAND = 0.8


def sheet(t):
    rgb, mask = hp.BR.sheet(SHEETS[t])
    return rgb.astype(float), mask


def cell(t, r, k):
    """(x0, y0, w, h) of the trimmed icon in sheet pixels (the cut 0x208 + 0x50 k, 0x96 r, kStrip, trimmed as loadWorldAssets' kind 1)"""
    rgb, mask = sheet(t)
    w, h = KSTRIP[t][2 * r], KSTRIP[t][2 * r + 1]
    x, y = 0x208 + 0x50 * k, 0x96 * r
    m = mask[y:y + h, x:x + w]
    ys, xs = np.nonzero(m)
    return x + int(xs.min()), y + int(ys.min()), int(xs.max() - xs.min() + 1), int(ys.max() - ys.min() + 1)


def window(t, x0, y0, w, h):
    rgb, mask = sheet(t)
    return rgb[y0:y0 + h, x0:x0 + w], mask[y0:y0 + h, x0:x0 + w]


def swatch_top(t):
    c, m = window(t, 0, 0, 0x3e, 0x36)
    q, _ = C.measure_top3(c, m, 0, 0)
    return q


def lower_vertex(c, m, x0, y0):
    dark, gold, lilac = C.classes(c)
    ring = dark & m
    H, W = m.shape
    xs, ys = [], []
    for i in range(W):
        js = np.nonzero(ring[:, i])[0]
        if len(js) and js.max() + 1 < H and (lilac[js.max() + 1, i] or not m[js.max() + 1, i]):
            xs.append(i + 0.5)
            ys.append(js.max() + 1.0)
    ll, lr, _ = C.two_lines(np.array(xs), np.array(ys))
    Bv = C.inter(ll, lr)
    return float(Bv[0] + x0), float(Bv[1] + y0)


def bottom_lines(c, m, x0, y0):
    """the plinth's bottom outline: the lowest opaque pixel per column, two lines (sheet coordinates)"""
    H, W = m.shape
    xs, ys = [], []
    for i in range(W):
        js = np.nonzero(m[:, i])[0]
        if len(js):
            xs.append(x0 + i + 0.5)
            ys.append(y0 + js.max() + 1.0)
    bl, br, _ = C.two_lines(np.array(xs), np.array(ys))
    return bl, br


_GEOM = {}


def geom(t, r):
    """per look k: (the cut, the top's quad, the bottom outline) in that cut's sheet coordinates. The idle look's measurements, moved
    into every look's cell by its own bottom vertex (the hover look stands 1-2 px higher; the selected look's navy ring is gold, so
    its bottom vertex is the idle look's moved by the strip's 0x50 per column)"""
    if (t, r) in _GEOM:
        return _GEOM[(t, r)]
    sw = swatch_top(t)
    cut0 = cell(t, r, 0)
    c0, m0 = window(t, *cut0)
    B0 = lower_vertex(c0, m0, cut0[0], cut0[1])
    bl, br = bottom_lines(c0, m0, cut0[0], cut0[1])
    out = {}
    for k in range(3):
        cut = cell(t, r, k)
        if k == 1:
            c1, m1 = window(t, *cut)
            Bk = lower_vertex(c1, m1, cut[0], cut[1])
            Bk = (B0[0] + 0x50, B0[1] + round(Bk[1] - B0[1]))     # whole-pixel lift: one figure across the looks
        else:
            Bk = (B0[0] + 0x50 * k, B0[1])
        d = (Bk[0] - sw[2][0], Bk[1] - sw[2][1])
        Q = [(p[0] + d[0], p[1] + d[1]) for p in sw]
        mv = (Bk[0] - B0[0], Bk[1] - B0[1])
        out[k] = (cut, Q, ((bl[0] + np.array(mv), bl[1]), (br[0] + np.array(mv), br[1])), mv)
    _GEOM[(t, r)] = out
    return out


def low_cut(Q, bl, br, y_far):
    """the region below the plinth's bottom outline (the faces end there)"""
    def at(L, x):
        p, dd = L
        return p[1] + (x - p[0]) / dd[0] * dd[1]
    Bb = C.inter(bl, br)
    return G.poly((Q[3][0] - 3, at(bl, Q[3][0] - 3)), (float(Bb[0]), float(Bb[1])), (Q[1][0] + 3, at(br, Q[1][0] + 3)),
                  (Q[1][0] + 3, y_far), (Q[3][0] - 3, y_far))


def shadow_blob(t, r):
    """the tree's soft shadow beside the plinth, drawn: the idle icon's lilac pixels outside the pedestal (its largest 4-connected
    group: the shadow the canopy casts), as an ellipse with the group's centroid, area and second moments, its colour the group's
    median and an edge as soft as the art's (1.5 px); idle look coordinates"""
    cut, Q, (bl, br), mv = geom(t, r)[0]
    c, m = window(t, *cut)
    H, W = m.shape
    X, Y = B.grid(cut[0], cut[1], W, H)
    tile = C.tile_of(Q)
    left, right = C.faces(Q, cut[1] + H + 2)
    ped = G.U(G.grow(tile, 1.0), G.grow(G.sub(G.U(left, right), low_cut(Q, bl, br, cut[1] + H + 40)), 1.0))
    dark, gold, lilac = C.classes(c)
    sh = m & lilac & (sdf.sd(ped, X, Y) > 0)
    # the largest 4-connected group
    lab = np.zeros(sh.shape, int)
    best, n = None, 0
    for j0 in range(H):
        for i0 in range(W):
            if sh[j0, i0] and not lab[j0, i0]:
                n += 1
                stack, pts = [(j0, i0)], []
                lab[j0, i0] = n
                while stack:
                    j, i = stack.pop()
                    pts.append((j, i))
                    for jj, ii in ((j + 1, i), (j - 1, i), (j, i + 1), (j, i - 1)):
                        if 0 <= jj < H and 0 <= ii < W and sh[jj, ii] and not lab[jj, ii]:
                            lab[jj, ii] = n
                            stack.append((jj, ii))
                if best is None or len(pts) > len(best):
                    best = pts
    if not best or len(best) < 12:
        return None
    P = np.array([(cut[0] + i + 0.5, cut[1] + j + 0.5) for j, i in best])
    mu = P.mean(0)
    cov = np.cov((P - mu).T) + np.eye(2) / 12.0          # + the pixel's own spread
    ev, evec = np.linalg.eigh(cov)
    rx, ry = 2.0 * math.sqrt(ev[1]), 2.0 * math.sqrt(ev[0])   # a uniform ellipse: variance = r^2 / 4
    rot = math.degrees(math.atan2(evec[1, 1], evec[0, 1]))
    col = np.median(np.array([c[j, i] for j, i in best]), 0)
    return {"shape": G.oval(round(float(mu[0]), 2), round(float(mu[1]), 2), round(rx, 2), round(ry, 2), round(rot, 1)),
            "fill": [round(float(v), 1) for v in col], "soft": 1.5,
            "name": f"the tree's soft shadow beside the plinth: an ellipse with the shadow pixels' centroid and moments ({len(best)} "
                    "pixels), their median colour"}


def look_scene(t, r, k):
    g = geom(t, r)
    cut, Q, (bl, br), mv = g[k]
    c, m = window(t, *cut)
    H, W = m.shape
    tile = C.tile_of(Q)
    ring = C.ring_colour(c, m, cut[0], cut[1], tile, k == 2)
    # faces: measured on the idle look (one paint for the three looks), moved into this one
    cut0, Q0, (bl0, br0), _ = g[0]
    c0, m0 = window(t, *cut0)
    layers0, _ = C.pillar_layers(Q0, c0, m0, cut0[0], cut0[1], cut0[1] + cut0[3] + 2, ring, "x")
    layers, tile = C.pillar_layers(Q, c, m, cut[0], cut[1], cut0[1] + cut0[3] + 2 + mv[1], ring, f"{THEMES[t]} {TREES[r]} {LOOKS[k]}")
    low = low_cut(Q, bl, br, cut0[1] + cut0[3] + 40 + mv[1])
    for j in (0, 1):
        layers[j]["fill"] = G.moved(json.loads(json.dumps(layers0[j]["fill"])), mv[0], mv[1])
        layers[j]["shape"] = G.sub(layers[j]["shape"], low)
        layers[j]["name"] = layers[j]["name"].replace("(measured gradient)", "(the idle look's measured gradient), down to the "
                                                      "plinth's bottom outline")
    if k == 2:
        layers.append({"shape": {"t": "outline", "of": G.grow(tile, 0.4), "w": GOLD_BAND}, "fill": ring,
                       "name": f"{THEMES[t]} {TREES[r]} selected: the gold band's outer part, outside the ring"})
    blob = shadow_blob(t, r)
    if blob is not None:   # under the pedestal (drawn first)
        layers.insert(0, G.moved(json.loads(json.dumps(blob)), mv[0], mv[1]))
    keep = {"t": "union", "of": [G.grow(tile, -C.RING_W - C.KEEP_IN)]}
    return [{"box": [cut[0] - 2, cut[1] - 2, cut[0] + W + 2, cut[1] + H + 2], "layers": layers},
            {"keep_art": keep, "name": f"{THEMES[t]} {TREES[r]} {LOOKS[k]}: the top's dirt and grass inside the ring, kept as art (the "
                                       f"tree itself: gfx_tthumb.cpp, from the world art)"}]


def write_scenes():
    rows = []
    for t in range(4):
        for r in range(3):
            if not world_tree(t, r):
                continue   # no world frame is this icon's tree: the whole icon stays art (as item 8's driving range)
            eid = f"terrain-tree-{THEMES[t]}-{r}"
            doc = {"id": eid, "coords": "source sheet pixels",
                   "note": (f"P42B item 3: the terrain palette's {TREES[r]} button ({THEMES[t]}), its plinth drawn (p42_trees.py); the tree "
                            "itself is drawn over it from the world art by gfx_tthumb.cpp"),
                   "states": {LOOKS[k]: {"sheet": SHEETS[t], "cut": list(geom(t, r)[k][0]), "scene": look_scene(t, r, k)}
                              for k in range(3)}}
            with open(os.path.join(SC, eid + ".json"), "w", encoding="utf-8", newline="\n") as f:
                json.dump(doc, f)
            rows.append(eid)
    with open(MANIFEST, encoding="utf-8", newline="") as f:
        lines = [ln for ln in f.read().splitlines() if not ln.startswith("hud_palettes\tterrain-tree-")]
    lines += [f"hud_palettes\t{eid}\tP42\tre/tools/uivec/areas/hud_palettes/p42_trees.py" for eid in rows]
    with open(MANIFEST, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote", len(rows), "elements")


# ------------------------------------------------------------------------------------------------ the port's table
WORLD_RMSE = 50.0   # a fit above this is not the icon's tree (desert / tropical palm 89.8 / 87.8, links scots pine 67.6)


def world_tree(t, r):
    return fits()[(t, r)]["rmse"] <= WORLD_RMSE


def fits():
    out = {}
    with open(FIT, encoding="utf-8") as f:
        for ln in f.read().splitlines()[1:]:
            p = ln.split("\t")
            out[(int(p[0]), int(p[1]) - 13)] = dict(bank=int(p[2], 16), facing=int(p[3]), tag=int(p[4], 16), scale=float(p[5]),
                                                     dy=int(p[6]), dx=int(p[7]), rmse=float(p[8]), file=p[9])
    return out


def write_table():
    F = fits()
    lines = ["// GENERATED by re/tools/uivec/areas/hud_palettes/p42_trees.py --table from log/roadmap/P42/P42B_work/tree_fit.tsv (P42B",
             "// item 3): per course type t and strip row r (tile type 13 + r) the world tree the icon shows (bank, facing, palette tag)",
             "// and, per look k (idle, hover, selected), where the top left of the grown frame's bounding box (its body and shadow-plane",
             "// pixels) sits from that look's kept pixel (0, 0): the fit's place in the idle icon, the look's plinth lift and its own",
             "// trim. Rows a fit does not match (rmse above 50) are absent: those icons stay art. Numbers only.",
             "const TtEntry kTt[] = {"]
    for t in range(4):
        for r in range(3):
            e = F[(t, r)]
            if not world_tree(t, r):
                lines.append(f"    // t {t} row {r}: kept as art ({e['file']} fits at rmse {e['rmse']:.1f} only)")
                continue
            g = geom(t, r)
            cut0 = g[0][0]
            offs = []
            for k in range(3):
                cut, _, _, mv = g[k]
                offs += [int(round(e["dx"] + cut0[0] + mv[0] - cut[0])), int(round(e["dy"] + cut0[1] + mv[1] - cut[1]))]
            lines.append(f"    {{{t}, {r}, 0x{e['bank']:x}, {e['facing']}, 0x{e['tag']:x}, {{{', '.join(str(v) for v in offs)}}}}},"
                         f"   // {e['file']}, scale {e['scale']:.2f}, rmse {e['rmse']:.1f}")
    lines.append("};")
    with open(TABLE, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("wrote", TABLE)


# ------------------------------------------------------------------------------------------------ judge sheets
_FLC = None


def tree_rgba(t, r):
    global _FLC
    if _FLC is None:
        sys.path.insert(0, os.path.join(hp.ROOT, "log", "roadmap", "P42", "P42B_work"))
        import tree_fit as TF  # noqa: E402
        _FLC = TF
    e = fits()[(t, r)]
    w, _ = _FLC.world_rgba(t, e["bank"], e["facing"], e["tag"])
    return w, e["dx"], e["dy"]


def render_look(t, r, k, z, bg):
    cut, Q, _, mv = geom(t, r)[k]
    x0, y0, W, H = cut
    c, m = window(t, *cut)
    sc = look_scene(t, r, k)
    img = np.zeros((H * z, W * z, 3)) + bg
    img = hp.render_state(sc, x0, y0, W, H, z, bg=np.zeros((H, W, 3)) + bg, art=np.where(m[..., None], c, bg))
    if not world_tree(t, r):
        return img
    w, dx, dy = tree_rgba(t, r)
    cut0 = geom(t, r)[0][0]
    # the idle icon's kept pixel (0, 0) is (cut0 x, cut0 y); this look's tree moves with its plinth
    ox, oy = int(round(cut0[0] + dx + mv[0] - x0)), int(round(cut0[1] + dy + mv[1] - y0))
    hw, ww = w.shape[:2]
    for j in range(hw):
        for i in range(ww):
            if w[j, i, 3] >= 200:
                yy, xx = j + oy, i + ox
                if 0 <= yy < H and 0 <= xx < W:
                    img[yy * z:(yy + 1) * z, xx * z:(xx + 1) * z] = w[j, i, :3]
    return img


def judge():
    os.makedirs(JUDGE, exist_ok=True)
    bg = np.array((150.0, 150.0, 196.0))   # a lilac like the terrain tray's (judge pictures only)
    for t in range(4):
        for z, tag in ((2, "1x"), (4, "4x")):
            rows = []
            for r in range(3):
                row = []
                for k in range(3):
                    cut = geom(t, r)[k][0]
                    c, m = window(t, *cut)
                    art = np.where(m[..., None], c, bg)
                    H, W = m.shape
                    a = np.asarray(Image.fromarray(art.astype(np.uint8)).resize((W * z, H * z), Image.BILINEAR if z == 4 else Image.NEAREST), float)
                    if world_tree(t, r):
                        mine = render_look(t, r, k, 4 if z == 4 else 1, bg)
                    else:   # kept as art: what the port shows is the art, upscaled as now
                        mine = np.asarray(Image.fromarray(art.astype(np.uint8)).resize((W * (4 if z == 4 else 1), H * (4 if z == 4 else 1)),
                                                                                        Image.BILINEAR), float)
                    if z == 2:
                        mine = np.asarray(Image.fromarray(np.clip(mine, 0, 255).astype(np.uint8)).resize((W * 2, H * 2), Image.NEAREST), float)
                    row += [C.label(a, f"art {TREES[r]} {LOOKS[k]}" + (" (4x, as now)" if z == 4 else " (1x, x2)")),
                            C.label(mine, f"P42B {LOOKS[k]}" + (" (4x)" if z == 4 else " (1x, x2)"))]
                rows.append(row)
            C.grid(rows, os.path.join(JUDGE, f"trees_{THEMES[t]}_{tag}.png"))


if __name__ == "__main__":
    if "--write" in sys.argv:
        write_scenes()
    if "--table" in sys.argv:
        write_table()
    if "--judge" in sys.argv:
        judge()
