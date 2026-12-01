"""P42B item 4 (log/roadmap/P42/BRIEF.md, G35-3b): the amenities panel's three corner buttons redrawn as authored shapes.

What the buttons are (port gfx_hud.cpp amenities_panel = drawAmenitiesPanel's drawing; the cuts are loadInterfaceArt's, port
gfx_hud.cpp: the g_sprites59ba68 loop, AmenitiesPanel.pcx): entry e = 0 / 1 / 2 (the tee amenities "washer", the "path", the
"sign") in three looks k: x = 100 k, y = 100 e, sizes 0x3C x 0x38 / 0x40 x 0x32 / 0x3E x 0x32, trimmed. drawAmenitiesPanel draws the
hovered entry's look 0 (Image_draw g_sprites59ba68 + 0x84 L), the open category's look 1 (the gold ring, + 0x2c + 0x84 e) and
entry 2's look 2 (grey, + 0x160) when g_ui_56d1a8 + 8 <= 0, each at the words of f_tab_point16_4c7a88 + 0x10 + 4 e: (274, 536),
(302, 504), (334, 538). Under them the panel's own art (amenities-palette, approved) holds the three pillars, kept as art there.

The drawing (the building-slot recipe of slot2.py, approved): each button is an iso box seen from above. Its TOP is a quadrilateral
with rounded corners (r 8 at the top and bottom corners, 2.5 at the left and right ones) inside a 1.4 px ring (navy; gold when selected; the grey look's dark grey), measured edge by edge:
the two lower edges from the ring's lowest pixel per column (two lines, the break at the bottom vertex), the two upper edges from
the ring's outer side per row (leftmost / rightmost navy or green pixel: the object stands inside the top, so it does not move
them); the tiles are not parallelograms (the upper edges are steeper), so each corner is where its two edges meet (measure_top3). Under the lower edges the box's LIT LEFT FACE and SHADED RIGHT FACE (gradients measured on their pixels), down
to the frame's bottom in the panel and to the cut's lower boundary in a look's cell. The top's grass, path and the object on it
are PICTURES (the art's own pixels: textures stay textures): one picture item per drawing, solid over the top, clipped to the top
plus the object's own silhouette above it (the object's pixels: not the panel's lilac).

    py -3.12 p42_corner.py [--judge]   -> re/tools/uivec/scenes/hud_palettes/amenities-corner-<washer|path|sign>.json,
                                          amenities-palette.json (its kept-art pillars replaced), the manifest rows;
                                          --judge: log/roadmap/P42/P42B_judge/corner_*.png (art LEFT, drawing RIGHT, 1x and 4x)
"""
import copy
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
from geom import poly  # noqa: E402
from hp import sdf  # noqa: E402
import slot2  # noqa: E402

SHEET = "Interface/AmenitiesPanel.pcx"
SC = os.path.join(hp.UIVEC, "scenes", "hud_palettes")
MANIFEST = os.path.join(hp.UIVEC, "scenes", "manifest.tsv")
JUDGE = os.path.join(hp.ROOT, "log", "roadmap", "P42", "P42B_judge")
NAMES = ["washer", "path", "sign"]
SIZES = [(0x3C, 0x38), (0x40, 0x32), (0x3E, 0x32)]
AT = [(274, 536), (302, 504), (334, 538)]          # f_tab_point16_4c7a88 + 0x10 + 4 e
LOOKS = ["hover", "selected", "disabled"]          # k = 0, 1, 2
RING_W = 1.9       # round 2: the art's navy band is d -1.8 .. +0.3 against the measured top (hover cells' dark pixels)
CORNER_R = 3.0
KEEP_IN = 0.6      # the kept top starts this far inside the ring (the art's own ring pixels stay out of it)


def sheet():
    rgb, mask = hp.BR.sheet(SHEET)
    return rgb.astype(float), mask


def cell(e, k):
    """(x0, y0, w, h) of the trimmed cut of entry e, look k, in sheet pixels"""
    rgb, mask = sheet()
    w, h = SIZES[e]
    x, y = 100 * k, 100 * e
    m = mask[y:y + h, x:x + w]
    ys, xs = np.nonzero(m)
    return x + int(xs.min()), y + int(ys.min()), int(xs.max() - xs.min() + 1), int(ys.max() - ys.min() + 1)


def offset(e, k):
    """root = sheet + offset for a look's cell (the kept pixel (0, 0) lands on the entry's point)"""
    x0, y0, _, _ = cell(e, k)
    return AT[e][0] - x0, AT[e][1] - y0


def classes(c):
    r, g, b = c[..., 0], c[..., 1], c[..., 2]
    L = 0.3 * r + 0.59 * g + 0.11 * b
    dark = (L < 66) & (b >= r - 4)
    gold = (r > 170) & (g > 120) & (b < 90) & (r - b > 90)
    lilac = (b > r + 12) & (b > g + 4) & ~dark
    return dark, gold, lilac


def cross2(a, b):
    return a[..., 0] * b[..., 1] - a[..., 1] * b[..., 0]


def line_fit(P):
    """total least squares line through points P (n x 2): (point, unit direction)"""
    c = P.mean(0)
    u, s, vt = np.linalg.svd(P - c)
    return c, vt[0]


def inter(a, b):
    (p, d), (q, e) = a, b
    A = np.array([[d[0], -e[0]], [d[1], -e[1]]])
    t = np.linalg.solve(A, q - p)
    return p + t[0] * d


def two_lines(xs, ys):
    """the best breakpoint split of a boundary (y per column x) into two lines: (left line, right line, x of the break)"""
    best = None
    for i in range(4, len(xs) - 4):
        a = np.c_[xs[:i], ys[:i]].astype(float)
        b = np.c_[xs[i:], ys[i:]].astype(float)
        la, lb = line_fit(a), line_fit(b)
        ea = np.abs(cross2(a - la[0], la[1])).sum()
        eb = np.abs(cross2(b - lb[0], lb[1])).sum()
        if best is None or ea + eb < best[0]:
            best = (ea + eb, la, lb, xs[i])
    return best[1], best[2], best[3]


def measure_top(c, m, ox, oy):
    """the top quadrilateral of a pillar in root coordinates from a sheet window c / m whose pixel (i, j) is root (ox + i, oy + j):
    the ring's outer boundary per column (lowest dark pixel: lower edges; highest dark pixel with lilac above: upper edges)"""
    dark, gold, lilac = classes(c)
    ring = (dark | gold) & m
    H, W = m.shape
    lo_x, lo_y, up_x, up_y = [], [], [], []
    for i in range(W):
        js = np.nonzero(ring[:, i])[0]
        if len(js) == 0:
            continue
        j = js.max()
        if j + 1 < H and (lilac[j + 1, i] or not m[j + 1, i]):
            lo_x.append(i + 0.5)
            lo_y.append(j + 1.0)          # the outer edge: the bottom of the lowest ring pixel
        j = js.min()
        if j >= 1 and lilac[j - 1, i]:
            up_x.append(i + 0.5)
            up_y.append(float(j))         # the top of the highest ring pixel
    lo_x, lo_y = np.array(lo_x), np.array(lo_y)
    ll, lr, xb = two_lines(lo_x, lo_y)
    Bv = inter(ll, lr)
    # the extreme vertices: the leftmost / rightmost ring pixels' outer sides on the lower lines' far ends
    xs = np.nonzero(ring.any(0))[0]
    xl, xr = xs.min(), xs.max() + 1.0
    # upper edges: points left / right of the top
    up_x, up_y = np.array(up_x), np.array(up_y)
    mid = (xl + xr) / 2
    ul_pts = np.c_[up_x[up_x < mid], up_y[up_x < mid]]
    ur_pts = np.c_[up_x[up_x >= mid], up_y[up_x >= mid]]

    def edge(pts, parallel):
        # an upper edge measured on its visible ring pixels, when they line up along a direction near the opposite lower edge's
        if len(pts) >= 6:
            L = line_fit(pts)
            ang = abs(float(cross2(L[1], parallel[1])))
            if ang < 0.35:
                return L, len(pts)
        return None, len(pts)
    nul, nur = len(ul_pts), len(ur_pts)
    # the top is a parallelogram (the art's iso tile): the left / right vertices on the lower lines at the ring's extreme columns,
    # the top vertex T = L + R - B (the upper edges' visible ring pixels are too few and mixed with the object's dark pixels)
    def at_x(L, x):
        p, d = L
        return p + (x - p[0]) / d[0] * d
    Lv = at_x(ll, xl)
    Rv = at_x(lr, xr)
    Tv = Lv + Rv - Bv
    q = [tuple(np.round([Tv[0] + ox, Tv[1] + oy], 2)), tuple(np.round([Rv[0] + ox, Rv[1] + oy], 2)),
         tuple(np.round([Bv[0] + ox, Bv[1] + oy], 2)), tuple(np.round([Lv[0] + ox, Lv[1] + oy], 2))]
    return [tuple(float(v) for v in p) for p in q], {"upper_left_px": nul, "upper_right_px": nur, "lower_px": len(lo_x)}


def panel_window(e):
    """the panel's pixels around pillar e (root = sheet for the panel)"""
    rgb, mask = sheet()
    x0, y0 = AT[e][0] - 4, AT[e][1] - 4
    w, h = SIZES[e][0] + 8, SIZES[e][1] + 6
    return rgb[y0:y0 + h, x0:x0 + w], mask[y0:y0 + h, x0:x0 + w], x0, y0


def main_measure():
    out = {}
    rgb, mask = sheet()
    for e in range(3):
        c, m, x0, y0 = panel_window(e)
        q, info = measure_top(c, m, x0, y0)
        out[f"{NAMES[e]} panel"] = (q, info)
        for k in range(3):
            cx, cy, cw, ch = cell(e, k)
            dx, dy = offset(e, k)
            q2, info2 = measure_top(rgb[cy:cy + ch, cx:cx + cw], mask[cy:cy + ch, cx:cx + cw], cx + dx, cy + dy)
            out[f"{NAMES[e]} {LOOKS[k]}"] = (q2, info2)
    for k, v in out.items():
        print(k, v)
    return out


if __name__ == "__main__" and len(sys.argv) == 1:
    main_measure()


# ------------------------------------------------------------------------------------------------ the drawing
R_TB, R_LR = 8.0, 2.5   # corner radii: the top / bottom corners (obtuse, flattened over ~5-7 px in the art: the bottom ring row
                        # 1.6 px above the edges' meeting point) and the left / right ones (acute: 2 px inside it)


def tile_of(Q):
    """the top: the quadrilateral T, R, B, L with circular corners of radius R_TB (T, B) and R_LR (L, R), as a polygon (8 points
    per arc)"""
    P = [np.array(p, float) for p in Q]
    rad = [R_TB, R_LR, R_TB, R_LR]
    pts = []
    for k in range(4):
        a, p, b = P[k - 1], P[k], P[(k + 1) % 4]
        u, v = (a - p) / np.linalg.norm(a - p), (b - p) / np.linalg.norm(b - p)
        th = math.acos(max(-1.0, min(1.0, float(u @ v))))
        t = rad[k] / math.tan(th / 2)
        bis = (u + v) / np.linalg.norm(u + v)
        c = p + bis * rad[k] / math.sin(th / 2)
        p0, p1 = p + u * t, p + v * t
        a0, a1 = math.atan2(*(p0 - c)[::-1]), math.atan2(*(p1 - c)[::-1])
        da = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi
        for i in range(9):
            ang = a0 + da * i / 8
            pts.append((round(c[0] + rad[k] * math.cos(ang), 3), round(c[1] + rad[k] * math.sin(ang), 3)))
    return poly(*pts)


def faces(Q, bottom):
    """the box's left and right faces under the top's two lower edges, down to `bottom` (a y, or the cut's lower boundary lines)"""
    T, R, Bv, L = Q
    yb = bottom
    left = poly((L[0], L[1] - 0.6), (Bv[0] + 0.5, Bv[1] - 0.6), (Bv[0] + 0.5, yb), (L[0], yb))
    right = poly((Bv[0] - 0.3, Bv[1] - 0.6), (R[0], R[1] - 0.6), (R[0], yb), (Bv[0] - 0.3, yb))
    return left, right


def window_of(sx, sy, w, h):
    rgb, mask = sheet()
    return rgb[sy:sy + h, sx:sx + w], mask[sy:sy + h, sx:sx + w]


def object_silhouette(c, m, x0, y0, tile, lower_cut):
    """the object's pixels outside the top (sheet window c / m at scene point (x0, y0)): not the lilac panel / faces, outside the
    ring, above the top's lower edges; as a union of pixel row runs (inside the ring the object is in the kept top already)"""
    dark, gold, lilac = classes(c)
    H, W = m.shape
    X, Y = B.grid(x0, y0, W, H)
    d = sdf.sd(tile, X, Y)
    below = sdf.sd(lower_cut, X, Y) < 0
    # round 2 (fix b): the ring's own band and its outer fringe (d < 2.5) belong to the drawn ring, not to the object: there only
    # the object's own colours count (saturated or bright, not the navy / gold of a ring), so its pixels never chew the ring's edge
    sat = (c.max(-1) - c.min(-1)) > 70
    ringish = dark | gold | ~sat
    panel = lilac & ((c.max(-1) - c.min(-1)) < 80)   # round 3: the panel's lavender, not the object's saturated blues
    obj = m & ~panel & (d > 0.3) & ~below & ~((d < 2.5) & ringish)
    # round 3 (fix a): one connected silhouette. The object stands on the top, so its pixels outside the ring connect to the top:
    # keep the 8-connected groups of these pixels that reach within 8 px of the top's edge (the ring band can cut a thin pole), and of those only the ones of 6 pixels
    # or more (an isolated speck of the panel's shading or of the ring's soft edge is dropped, wherever it is)
    lab = np.zeros(obj.shape, int)
    keep = np.zeros(obj.shape, bool)
    n = 0
    for j0 in range(H):
        for i0 in range(W):
            if obj[j0, i0] and not lab[j0, i0]:
                n += 1
                stack, pts = [(j0, i0)], []
                lab[j0, i0] = n
                while stack:
                    j, i = stack.pop()
                    pts.append((j, i))
                    for jj in (j - 1, j, j + 1):
                        for ii in (i - 1, i, i + 1):
                            if 0 <= jj < H and 0 <= ii < W and obj[jj, ii] and not lab[jj, ii]:
                                lab[jj, ii] = n
                                stack.append((jj, ii))
                if len(pts) >= 6 and min(d[j, i] for j, i in pts) < 8.0:
                    for j, i in pts:
                        keep[j, i] = True
    # where the object stands in front of the ring (the washer's base and pole cross the top's edge), the ring's band there is the
    # object's: band pixels (d -RING_W - KEEP_IN .. 2.5) of the object's own colours (saturated, not the navy, the gold or the
    # grass's green) reached from a kept pixel through such pixels (8-connected flood)
    green = (c[..., 1] > c[..., 0] + 8) & (c[..., 1] > c[..., 2] + 8)
    band = m & ~panel & ~dark & ~gold & ~green & sat & (d > -RING_W - KEEP_IN) & (d < 2.5) & ~below
    stack = [(j, i) for j in range(H) for i in range(W) if keep[j, i]]
    while stack:
        j, i = stack.pop()
        for jj in (j - 1, j, j + 1):
            for ii in (i - 1, i, i + 1):
                if 0 <= jj < H and 0 <= ii < W and band[jj, ii] and not keep[jj, ii]:
                    keep[jj, ii] = True
                    stack.append((jj, ii))
    obj = keep
    runs = []
    for j in range(H):
        i = 0
        while i < W:
            if obj[j, i]:
                k = i
                while k < W and obj[j, k]:
                    k += 1
                runs.append(G.rect(x0 + i, y0 + j, x0 + k, y0 + j + 1))
                i = k
            else:
                i += 1
    return runs, int(obj.sum())


def pillar_layers(Q, c, m, x0, y0, bottom, ring_fill, tag, exclude=None):
    """faces (measured gradients on the window's face pixels) and the ring of one pillar, scene coordinates"""
    tile = tile_of(Q)
    left, right = faces(Q, bottom)
    H, W = m.shape
    X, Y = B.grid(x0, y0, W, H)
    dt = sdf.sd(tile, X, Y)
    layers = []
    for shp, nm in ((left, "the box's lit left face under the top's lower left edge (measured gradient)"),
                    (right, "the box's shaded right face under the top's lower right edge (measured gradient)")):
        k = m & (sdf.sd(shp, X, Y) < -0.5) & (dt > 1.0)
        if exclude is not None:
            k &= sdf.sd(exclude, X, Y) > 0.5
        layers.append({"shape": shp, "fill": B.measure_linear(c, k, x0, y0, n=3), "name": f"{tag}: {nm}"})
    top = m & (dt < -RING_W - 0.5)
    layers.append({"shape": tile, "fill": B.measure_linear(c, top, x0, y0, n=3),
                   "name": f"{tag}: the top's ground under the kept picture (its measured gradient: shows only in the band between the "
                           f"ring and the picture)"})
    layers.append({"shape": {"t": "outline", "of": G.grow(tile, -RING_W / 2), "w": RING_W}, "fill": ring_fill,
                   "name": f"{tag}: the top's {RING_W} px ring (rounded corners r {R_TB} / {R_LR})"})
    return layers, tile


def ring_colour(c, m, x0, y0, tile, gold_ring):
    dark, gold, lilac = classes(c)
    H, W = m.shape
    X, Y = B.grid(x0, y0, W, H)
    d = sdf.sd(tile, X, Y)
    band = m & (np.abs(d + RING_W / 2) < 0.6)
    sel = band & (gold if gold_ring else dark)
    if sel.sum() < 5:
        return slot2.dark_mode(c[band])
    return [round(float(v), 1) for v in np.median(c[sel], 0)]


def lower_cut(Q):
    """the region under the top's two lower edges (where the object never is)"""
    T, R, Bv, L = Q
    return poly((L[0] - 3, L[1]), (Bv[0], Bv[1]), (R[0] + 3, R[1]), (R[0] + 3, 700), (L[0] - 3, 700))


QUADS = None


def quads():
    """the top of each button in root coordinates, measured on its hover cell (the cleanest ring: navy against green), then put
    where the panel's pillar is: the hover look is drawn 1 px higher than the panel's own pillar (the cell matches the panel one
    row down: 54 / 58 / 50 % of the cell's pixels equal against 48 / 51 / 44 % for the other looks at no shift)"""
    global QUADS
    if QUADS is None:
        rgb, mask = sheet()
        QUADS = {}
        for e in range(3):
            cx, cy, cw, ch = cell(e, 0)
            dx, dy = offset(e, 0)
            q, info = measure_top3(rgb[cy:cy + ch, cx:cx + cw], mask[cy:cy + ch, cx:cx + cw], cx + dx, cy + dy)
            QUADS[e] = ([(p[0], p[1] + 1.0) for p in q], info)
        # the washer's and the sign's upper edges are behind their objects; the three tops are one tile translated (their lower
        # edges agree within 0.8 px: B -> R (25.98, -17.41) / (25.96, -17.14) / (24.65, -16.51), B -> L (-26.76, -17.04) /
        # (-25.93, -17.35) / (-26.79, -16.93)), so their top vertex is the path's (the only top seen whole) moved with B
        Tp, _, Bp, _ = QUADS[1][0]
        for e in (0, 2):
            q, info = QUADS[e]
            Bv = q[2]
            QUADS[e] = ([(round(Bv[0] + Tp[0] - Bp[0], 2), round(Bv[1] + Tp[1] - Bp[1], 2))] + q[1:], dict(info, top="path's"))
    return QUADS


def look_shift(k):
    return (0.0, -1.0) if k == 0 else (0.0, 0.0)


def cell_scene(e, k):
    """the look k of button e in its cell's sheet coordinates"""
    cx, cy, cw, ch = cell(e, k)
    dx, dy = offset(e, k)
    sx, sy = look_shift(k)
    Q = [(p[0] - dx + sx, p[1] - dy + sy) for p in quads()[e][0]]
    c, m = window_of(cx, cy, cw, ch)
    # the faces run to the cut's lower boundary: below the cut nothing is drawn (the record is clipped to its cut)
    tile = tile_of(Q)
    ring = ring_colour(c, m, cx, cy, tile, k == 1)
    # the faces end at one root row for every look (below every cut: the record is clipped to its cut), so the looks share them
    layers, tile = pillar_layers(Q, c, m, cx, cy, AT[e][1] + 70 - dy + sy, ring, f"{NAMES[e]} {LOOKS[k]}")
    # round 2 (fix c): the faces carry the panel pillar's own paint (moved into this cell, and up 1 px for the hover), so where
    # the cut ends and the panel's pillar goes on below it there is no seam (each look's own measured gradient differed there)
    for j, f in enumerate(panel_faces(e)):
        layers[j]["fill"] = G.moved(json.loads(json.dumps(f)), -dx + sx, -dy + sy)
        layers[j]["name"] = layers[j]["name"].replace("(measured gradient)", "(the panel pillar's measured gradient)")
    # round 2 (fix a): the selected look's gold band is as wide as the art's (d -2.0 .. +0.8: the ring plus a 0.8 px gold band
    # outside it, a ring layer the other looks do not draw)
    if k == 1:
        layers.append({"shape": {"t": "outline", "of": G.grow(tile, 0.4), "w": 0.8}, "fill": ring,
                       "name": f"{NAMES[e]} {LOOKS[k]}: the gold band's outer part, outside the ring (the art's band is 2.8 px wide)"})
    # the object's silhouette: the union of the three looks' (root coordinates, moved into this cell), so every look keeps the same
    # shape and only its own pixels differ (states.py then sees one figure, the looks as paint)
    runs, n = [], 0
    for k2 in range(3):
        cx2, cy2, cw2, ch2 = cell(e, k2)
        dx2, dy2 = offset(e, k2)
        sx2, sy2 = look_shift(k2)
        Q2 = [(p[0] - dx2 + sx2, p[1] - dy2 + sy2) for p in quads()[e][0]]
        c2, m2 = window_of(cx2, cy2, cw2, ch2)
        r2, n2 = object_silhouette(c2, m2, cx2, cy2, tile_of(Q2), lower_cut(Q2))
        # into this look's coordinates: root = sheet + offset; the hover's top stands 1 px higher (its object too)
        runs += [G.moved(r, dx2 - dx - sx2 + sx, dy2 - dy - sy2 + sy) for r in r2]
        n += n2
    keep = {"t": "union", "of": [G.grow(tile, -RING_W - KEEP_IN)] + runs}
    # the cell's own silhouette clips the faces (its lower boundary is the cut's)
    return [{"box": [cx - 2, cy - 2, cx + cw + 2, cy + ch + 2], "layers": layers},
            {"keep_art": keep, "name": f"{NAMES[e]} {LOOKS[k]}: the top's grass / path and the object on it, kept as art "
                                       f"(the picture: inside the ring, and the object's pixels above it, the three looks' union: {n} pixels)"}]


FACES = {}   # e -> the panel pillar's (left, right) face paints in root coordinates (panel_items)


def panel_faces(e):
    if e not in FACES:
        panel_items()
    return FACES[e]


def panel_items():
    """the three pillars of the panel (root = sheet), drawn back to front (the path behind), to the frame's bottom"""
    rgb, mask = sheet()
    items, keeps = [], []
    order = [1, 0, 2]
    front = {1: G.U(*[tile_of(quads()[e][0]) for e in (0, 2)], *[f for e in (0, 2) for f in faces(quads()[e][0], 600)])}
    for e in order:
        Q = quads()[e][0]
        x0, y0 = int(math.floor(min(p[0] for p in Q))) - 2, int(math.floor(min(p[1] for p in Q))) - 14
        x1 = int(math.ceil(max(p[0] for p in Q))) + 2
        c, m = rgb[y0:600, x0:x1], mask[y0:600, x0:x1]
        tile = tile_of(Q)
        ring = ring_colour(c, m, x0, y0, tile, False)
        layers, tile = pillar_layers(Q, c, m, x0, y0, 601, ring, f"{NAMES[e]} pillar", exclude=front.get(e))
        runs, n = object_silhouette(c, m, x0, y0, tile, lower_cut(Q))
        FACES[e] = (layers[0]["fill"], layers[1]["fill"])
        items.append({"box": [x0 - 1, y0 - 1, x1 + 1, 602], "layers": layers})
        keeps.append(G.grow(tile, -RING_W - KEEP_IN))
        keeps += runs
    keep = {"keep_art": {"t": "union", "of": keeps},
            "name": "P42B item 4: the three buttons' tops (grass, path) and their objects, kept as art; the pillars under them drawn"}
    return items, keep


# ------------------------------------------------------------------------------------------------ judge sheets
WIN = (262, 496, 138, 104)   # root window over the three pillars


def art_root(look=None):
    """the art in root pixels over WIN: the panel, and (look = (e, k)) that look's cell drawn at its point"""
    rgb, mask = sheet()
    x, y, w, h = WIN
    a = rgb[y:y + h, x:x + w].copy()
    if look:
        e, k = look
        cx, cy, cw, ch = cell(e, k)
        dx, dy = offset(e, k)
        c, m = rgb[cy:cy + ch, cx:cx + cw], mask[cy:cy + ch, cx:cx + cw]
        sub = a[cy + dy - y:cy + dy - y + ch, cx + dx - x:cx + dx - x + cw]
        sub[m] = c[m]
    return a


def mine_root(look, z):
    """the drawing in root pixels over WIN at z: the panel's art with its pillars drawn, then the look's cell scene (moved to the
    root and clipped to its cut), kept art sampled from the same art the game shows there"""
    x, y, w, h = WIN
    # round 3: the panel as the game draws it: the approved amenities-palette scene (its tray, recess, tabs and the drawn pillars;
    # the art only where a keep item samples it), over the world's green, at the target scale z (not a 1x raster enlarged)
    with open(os.path.join(SC, "amenities-palette.json"), encoding="utf-8") as f:
        pal = json.load(f)["states"]["idle"]["scene"]
    world = np.zeros((h, w, 3)) + (70.0, 110.0, 70.0)
    base = hp.render_state(pal, x, y, w, h, z, bg=world, art=art_root(None))
    if not look:
        return base
    e, k = look
    cx, cy, cw, ch = cell(e, k)
    dx, dy = offset(e, k)
    sc = G.moved(json.loads(json.dumps(cell_scene(e, k))), dx, dy)   # (a JSON copy: the scene shares shape objects)
    clip = G.rect(cx + dx, cy + dy, cx + dx + cw, cy + dy + ch)
    for it in sc:
        if "layers" in it:
            for L in it["layers"]:
                L["clip"] = G.inter(L["clip"], clip) if "clip" in L else clip
        else:
            it["keep_art"] = G.inter(it["keep_art"], clip)
    img = base.copy()
    sdf.render([it for it in sc if "layers" in it], img, z, origin=(x, y))
    a = np.asarray(Image.fromarray(np.clip(art_root(look), 0, 255).astype(np.uint8)).resize((w * z, h * z), Image.NEAREST), float)
    jj, ii = np.mgrid[0:h * z, 0:w * z]
    X, Y = (ii + 0.5) / z + x, (jj + 0.5) / z + y
    kk = np.clip(0.5 - sdf.sd(sc[1]["keep_art"], X, Y) * z, 0, 1)[..., None]
    return img * (1 - kk) + a * kk


def up(a, z, smooth=False):
    im = Image.fromarray(np.clip(a + 0.5, 0, 255).astype(np.uint8))
    return np.asarray(im.resize((a.shape[1] * z, a.shape[0] * z), Image.BILINEAR if smooth else Image.NEAREST), float)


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
    yy = 0
    for r in rows:
        xx = 0
        for c in r:
            big[yy:yy + c.shape[0], xx:xx + c.shape[1]] = c
            xx += c.shape[1] + gap
        yy += max(c.shape[0] for c in r) + gap
    Image.fromarray(np.clip(big + 0.5, 0, 255).astype(np.uint8)).save(out)
    print("wrote", out)


def judge():
    os.makedirs(JUDGE, exist_ok=True)
    looks = [None] + [(e, k) for e in range(3) for k in range(3)]
    nm = lambda lk: "panel" if lk is None else f"{NAMES[lk[0]]} {LOOKS[lk[1]]}"  # noqa: E731
    for z in (1, 4):
        rows = []
        for i in range(0, len(looks), 2 if z == 4 else 5):
            row = []
            for lk in looks[i:i + (2 if z == 4 else 5)]:
                art = art_root(lk)
                if z == 1:
                    row += [label(up(art, 2), f"art {nm(lk)} (1x, x2)"), label(up(mine_root(lk, 1), 2), f"P42B {nm(lk)} (1x, x2)")]
                else:
                    row += [label(up(art, 4, True), f"art {nm(lk)} (4x, as now)"), label(mine_root(lk, 4), f"P42B {nm(lk)} (4x)")]
            rows.append(row)
        grid(rows, os.path.join(JUDGE, f"corner_{'1x' if z == 1 else '4x'}.png"))


def measure_top2(c, m, ox, oy):
    """the top as a general quadrilateral (the art's tiles are not parallelograms: their upper edges are steeper), from the
    ring's outer side per ROW: the leftmost and rightmost pixel per row that is navy ring or green / grey top (the object's
    pixels stand inside, so they do not move the sides); each side's points split into two lines at its corner (L, R)"""
    dark, gold, lilac = classes(c)
    r, g, b = c[..., 0], c[..., 1], c[..., 2]
    green = (g > r + 8) & (g > b + 8)
    edge_cls = (dark | gold | green) & m
    H, W = m.shape
    lx, ly, rx, ry = [], [], [], []
    for j in range(H):
        row = np.nonzero(m[j] & ~lilac[j])[0]
        if len(row) == 0:
            continue
        i0, i1 = row.min(), row.max()
        if edge_cls[j, i0]:
            lx.append(float(i0)); ly.append(j + 0.5)
        if edge_cls[j, i1]:
            rx.append(i1 + 1.0); ry.append(j + 0.5)
    # x as a function of y on each side: two lines
    lu, ll, _ = two_lines(np.array(ly), np.array(lx))
    ru, rl, _ = two_lines(np.array(ry), np.array(rx))
    sw = lambda L: (L[0][::-1], L[1][::-1])  # noqa: E731  (y, x) -> (x, y)
    lu, ll, ru, rl = sw(lu), sw(ll), sw(ru), sw(rl)
    T, Lv, Rv, Bv = inter(lu, ru), inter(lu, ll), inter(ru, rl), inter(ll, rl)
    q = [(T[0] + ox, T[1] + oy), (Rv[0] + ox, Rv[1] + oy), (Bv[0] + ox, Bv[1] + oy), (Lv[0] + ox, Lv[1] + oy)]
    return [tuple(round(float(v), 2) for v in p) for p in q], {"left_rows": len(lx), "right_rows": len(rx)}


def measure_top3(c, m, ox, oy):
    """the two lower edges from the ring's lowest pixel per column (measure_top: clean, no object below the top) and the two
    upper edges from the ring's outer side per row (measure_top2: the object stands inside); the four corners where they meet"""
    dark, gold, lilac = classes(c)
    ring = (dark | gold) & m
    H, W = m.shape
    lo_x, lo_y = [], []
    for i in range(W):
        js = np.nonzero(ring[:, i])[0]
        if len(js) == 0:
            continue
        j = js.max()
        if j + 1 < H and (lilac[j + 1, i] or not m[j + 1, i]):
            lo_x.append(i + 0.5)
            lo_y.append(j + 1.0)
    ll, lr, _ = two_lines(np.array(lo_x), np.array(lo_y))
    r, g, b = c[..., 0], c[..., 1], c[..., 2]
    green = (g > r + 8) & (g > b + 8)
    edge_cls = (dark | gold | green) & m
    Bv = inter(ll, lr)
    lx, ly, rx, ry = [], [], [], []
    for j in range(H):
        if j + 0.5 > Bv[1] - 8:      # the upper edges only (above the lower edges' corners)
            break
        row = np.nonzero(m[j] & ~lilac[j])[0]
        if len(row) == 0:
            continue
        i0, i1 = row.min(), row.max()
        if edge_cls[j, i0]:
            lx.append(float(i0)); ly.append(j + 0.5)
        if edge_cls[j, i1]:
            rx.append(i1 + 1.0); ry.append(j + 0.5)
    # the upper edge on each side: the rows above that side's corner (the corner from the lower line's end is found by trying)
    def upper(xs, ys, low):
        # the rows from the top down to the side's corner (a row past the corner belongs to the lower edge)
        best = None
        P = np.c_[xs, ys]
        for n in range(5, len(P) + 1):
            L = line_fit(P[:n])
            corner = inter(L, low)
            if corner[1] < ys[n - 1] - 1.5:
                break
            best = (L, n)
        return best
    lu, nl = upper(np.array(lx), np.array(ly), ll)
    ru, nr = upper(np.array(rx), np.array(ry), lr)
    T, Lv, Rv = inter(lu, ru), inter(lu, ll), inter(ru, lr)
    q = [(T[0] + ox, T[1] + oy), (Rv[0] + ox, Rv[1] + oy), (Bv[0] + ox, Bv[1] + oy), (Lv[0] + ox, Lv[1] + oy)]
    return [tuple(round(float(v), 2) for v in p) for p in q], {"lower_cols": len(lo_x), "upper_left_rows": nl, "upper_right_rows": nr}


# ------------------------------------------------------------------------------------------------ writing the scenes
def write_scenes():
    rows = []
    for e in range(3):
        eid = f"amenities-corner-{NAMES[e]}"
        doc = {"id": eid, "coords": "source sheet pixels",
               "note": ("P42B item 4 (G35-3b): drawAmenitiesPanel's corner button " + NAMES[e] + " in its three looks (hover = look 0, "
                        "drawn 1 px higher than the panel's pillar; selected = look 1, the gold ring; disabled = look 2): the box's "
                        "faces and the top's ring authored and measured (p42_corner.py), the top's ground and its object kept as art"),
               "states": {}}
        for k in range(3):
            doc["states"][LOOKS[k]] = {"sheet": SHEET, "cut": list(cell(e, k)), "scene": cell_scene(e, k)}
        with open(os.path.join(SC, eid + ".json"), "w", encoding="utf-8", newline="\n") as f:
            json.dump(doc, f)
        rows.append(eid)
    p = os.path.join(SC, "amenities-palette.json")
    with open(p, encoding="utf-8") as f:
        pal = json.load(f)
    sc = pal["states"]["idle"]["scene"]
    k6 = [i for i, it in enumerate(sc) if "keep_art" in it and "on their pillars" in it.get("name", "")]
    if k6:   # the first run: the kept-art pillars replaced (a later run finds the P42B items and replaces them)
        at = k6[0]
        sc.pop(at)
    else:
        at = [i for i, it in enumerate(sc) if it.get("name", "").startswith("P42B item 4")][0]
        n_items = 3
        del sc[at - n_items:at + 1]
        at -= n_items
    items, keep = panel_items()
    for j, it in enumerate(items + [keep]):
        sc.insert(at + j, it)
    pal["p42b"] = "item 4: the three corner buttons' pillars drawn (faces, ring), their tops and objects kept as art (p42_corner.py)"
    with open(p, "w", encoding="utf-8", newline="\n") as f:
        json.dump(pal, f)
    with open(MANIFEST, encoding="utf-8", newline="") as f:
        lines = f.read().splitlines()
    out = []
    for ln in lines:
        if ln.startswith("hud_palettes\tamenities-corner-"):
            continue
        if ln.startswith("hud_palettes\tamenities-palette\t"):
            parts = ln.split("\t")
            if "p42_corner.py" not in parts[3]:
                parts[3] += " + re/tools/uivec/areas/hud_palettes/p42_corner.py (P42B item 4: the pillars)"
            ln = "\t".join(parts)
        out.append(ln)
    out += [f"hud_palettes\t{eid}\tP42\tre/tools/uivec/areas/hud_palettes/p42_corner.py" for eid in rows]
    with open(MANIFEST, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    print("wrote", rows, "and amenities-palette")


if __name__ == "__main__" and len(sys.argv) > 1:
    if "--write" in sys.argv:
        write_scenes()
    if "--judge" in sys.argv:
        judge()
