"""P43B item 1 (2026-12-09): the crown on the terrain palette's YELLOW grass tab, measured on that tab's own art.

What was wrong. The terrain-palette scene (els_trays.py) draws its upper tab's glyph with tab_glyph("tab-grass"): the glyph of the BLUE
grass tab (AmenitiesPanel.pcx cut 0,400: a turf band with eight thin spikes, blades 2 px wide at the base) moved onto the yellow tab.
The yellow tab of BaseTerrainPanel.pcx draws a different glyph: a lower band whose top lies at y 499.5..500 between the blades and five
wide navy blades (2 - 4 px at the base, their edges antialiased as olive pixels) plus a short grey stalk at its right end. On the
yellow tab the thin spikes read as a ragged comb (Mariano: "looks rougher").

This script reads the yellow tab's glyph off BaseTerrainPanel.pcx pixel by pixel (coverage of navy over the tab's yellow, per pixel,
from the colour's position on the yellow-to-navy segment), fits only the numbers of the parts it really is (one band, five pointed
blades, one stalk; a concave-flank parameter was tried and the fit keeps it at 0) to that coverage by exact-area rendering (16 x 16
samples per pixel), writes them into terrain-palette.json in place of the tab-grass layers of the upper tab, and clips the tray's
light rail off the upper tab's socket (see --write below). Every other layer of the approved scene is left as it was.

    py -3.12 p43_crown.py            # fit, print the parts and the residual
    py -3.12 p43_crown.py --write    # also replace the layers in re/tools/uivec/scenes/hud_palettes/terrain-palette.json

Run it from inside a worker tree (it writes the scene next to it).
"""
import json
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", "..", ".."))
SCENE = os.path.join(ROOT, "re", "tools", "uivec", "scenes", "hud_palettes", "terrain-palette.json")
SHEET = os.path.join(ROOT, "original", "Interface", "BaseTerrainPanel.pcx")

NAVY = np.array([33.0, 41.0, 82.0])     # the glyph's navy (212952 at the band's inside, rows 500..502)
X0, X1, Y0, Y1 = 259, 284, 492, 506     # the window read (sheet pixels)
SS = 16


def art():
    return np.asarray(Image.open(SHEET).convert("RGB")).astype(float)


def coverage(im):
    """Per pixel of the window: the share of navy over the tab's yellow. The yellow of a row is the median of that row's pure yellow
    pixels inside the window (blue <= 16); a pixel off the yellow-to-navy segment (the grey stalk, the ring) gets its projection."""
    win = im[Y0:Y1, X0:X1]
    cov = np.zeros(win.shape[:2])
    for j in range(win.shape[0]):
        row = win[j]
        yl = row[(row[:, 2] <= 16) & (row[:, 0] > 200)]
        Y = np.median(yl, axis=0) if len(yl) else np.array([247.0, 206.0, 8.0])
        d = Y - NAVY
        cov[j] = np.clip(((Y - row) @ d) / (d @ d), 0.0, 1.0)
    return cov


def tri_in(px, py, a, b, c):
    def side(p, q):
        return (q[0] - p[0]) * (py - p[1]) - (q[1] - p[1]) * (px - p[0])
    s1, s2, s3 = side(a, b), side(b, c), side(c, a)
    return ((s1 >= 0) & (s2 >= 0) & (s3 >= 0)) | ((s1 <= 0) & (s2 <= 0) & (s3 <= 0))


def parts(p):
    """p: band (x0, x1, top, bottom); blades k: (apex x, apex y, foot left, foot right); stalk: (x, top, half width)."""
    bx0, bx1, bt, bb = p[0:4]
    blades = [tuple(p[4 + 4 * k: 8 + 4 * k]) for k in range(5)]
    sx, st, sw = p[24:27]
    return (bx0, bx1, bt, bb), blades, (sx, st, sw)


def bow(p):
    return float(p[27]) if len(p) > 27 else 0.0


def blade_ring(ax, ay, fl, fr, base, b, n=8):
    """A blade's outline: foot left, up the left flank to the apex, down the right flank to the foot right. b > 0 bows each flank
    inward (towards the blade's centre line) by b * 4 t (1 - t) pixels at height share t: a grass blade's concave sides."""
    pts = []
    for k in range(n + 1):
        t = k / n
        x, y = fl + (ax - fl) * t, base + (ay - base) * t
        pts.append((x + b * 4 * t * (1 - t), y))
    for k in range(n - 1, -1, -1):
        t = k / n
        x, y = fr + (ax - fr) * t, base + (ay - base) * t
        pts.append((x - b * 4 * t * (1 - t), y))
    return pts


def poly_in(px, py, pts):
    inside = np.zeros(px.shape, bool)
    n = len(pts)
    for i in range(n):
        x1, y1 = pts[i]
        x2, y2 = pts[(i + 1) % n]
        if y1 == y2:
            continue
        c = ((y1 > py) != (y2 > py)) & (px < x1 + (py - y1) * (x2 - x1) / (y2 - y1))
        inside ^= c
    return inside


def render(p):
    (bx0, bx1, bt, bb), blades, (sx, st, sw) = parts(p)
    n = (X1 - X0) * SS
    m = (Y1 - Y0) * SS
    xs = X0 + (np.arange(n) + 0.5) / SS
    ys = Y0 + (np.arange(m) + 0.5) / SS
    PX, PY = np.meshgrid(xs, ys)
    navy = (PX >= bx0) & (PX <= bx1) & (PY >= bt) & (PY <= bb)
    for ax, ay, fl, fr in blades:
        navy |= poly_in(PX, PY, blade_ring(ax, ay, fl, fr, bt + 0.6, bow(p)))
    grey = tri_in(PX, PY, (sx, st), (sx - sw, bt + 0.6), (sx + sw, bt + 0.6)) & ~navy
    cn = navy.reshape(Y1 - Y0, SS, X1 - X0, SS).mean(axis=(1, 3))
    cg = grey.reshape(Y1 - Y0, SS, X1 - X0, SS).mean(axis=(1, 3))
    return cn, cg


# the start: read off the coverage table (P43B_notes.md section 1): band 261.5..280.8 x 499.6..503.8, blade apexes at the columns
# whose coverage climbs highest: x 262 (row 495), 266 (495.5), 270 (496), 273 (494.3), 277.5 (495); the stalk at x 280.5 from row 495.6
START = [261.5, 280.8, 499.6, 503.8,
         262.4, 495.0, 261.4, 264.0,
         266.2, 495.4, 264.6, 267.8,
         270.2, 496.0, 268.6, 271.6,
         273.4, 494.2, 271.8, 275.2,
         277.6, 495.0, 275.8, 279.4,
         280.6, 495.6, 0.9,
         0.0]


def fit_parts(cov, mask):
    p = np.array(START, float)

    def err(q):
        cn, cg = render(q)
        return float((((cn + cg) - cov) ** 2 * mask).sum())
    e = err(p)
    step = np.full(len(p), 0.4)
    for _ in range(14):
        moved = False
        for i in range(len(p)):
            for d in (+1, -1):
                q = p.copy()
                q[i] += d * step[i]
                eq = err(q)
                if eq < e - 1e-6:
                    p, e, moved = q, eq, True
        if not moved:
            step *= 0.5
    return p, e


def grey_colour(im, p):
    (_, _, bt, _), _, (sx, st, sw) = parts(p)
    xs = [int(np.floor(sx - 0.3)), int(np.floor(sx + 0.3))]
    px = [im[y, x] for y in range(int(np.ceil(st)), int(np.floor(bt))) for x in set(xs)]
    px = [c for c in px if c[2] > c[0] and c[2] > 60]   # greys and grey-navy (blue the largest channel)
    return [float(round(v, 1)) for v in np.median(np.array(px), axis=0)]


def layers(p, grey, clip):
    (bx0, bx1, bt, bb), blades, (sx, st, sw) = parts(p)
    r = lambda v: round(float(v), 3)  # noqa: E731
    out = [{"shape": {"t": "rrect", "c": [r((bx0 + bx1) / 2), r((bt + bb) / 2)], "half": [r((bx1 - bx0) / 2), r((bb - bt) / 2)],
                      "r": 0.4, "rot": 0.0},
            "fill": [float(c) for c in NAVY], "name": "upper tab (yellow grass, P43B): turf: the band under the blades", "clip": clip}]
    for k, (ax, ay, fl, fr) in enumerate(blades):
        ring = [[r(x), r(y)] for x, y in blade_ring(ax, ay, fl, fr, bt + 0.6, bow(p), n=8 if bow(p) else 1)]   # straight: 3 points
        out.append({"shape": {"t": "poly", "rings": [ring]},
                    "fill": [float(c) for c in NAVY],
                    "name": f"upper tab (yellow grass, P43B): blade {k + 1}: a pointed blade", "clip": clip})
    out.append({"shape": {"t": "poly", "rings": [[[r(sx - sw), r(bt + 0.6)], [r(sx), r(st)], [r(sx + sw), r(bt + 0.6)]]]},
                "fill": grey, "name": "upper tab (yellow grass, P43B): the short grey stalk at the band's right end", "clip": clip})
    return out


def main():
    im = art()
    cov = coverage(im)
    # read only the glyph's own pixels: inside the tab body (r < 13.3 round the tab centre), off the tab's dark ring
    jj, ii = np.mgrid[Y0:Y1, X0:X1]
    mask = (np.hypot(ii + 0.5 - 271.65, jj + 0.5 - 500.60) < 12.8).astype(float)
    p, e = fit_parts(cov, mask)
    cn, cg = render(p)
    res = ((cn + cg) - cov) * mask
    print("residual rms %.3f, max |d| %.2f over %d px" % (np.sqrt((res ** 2).sum() / mask.sum()), np.abs(res).max(), int(mask.sum())))
    band, blades, stalk = parts(p)
    print("band x %.2f..%.2f y %.2f..%.2f" % band)
    for k, b in enumerate(blades):
        print("blade %d apex (%.2f, %.2f) feet %.2f..%.2f" % ((k + 1,) + b))
    grey = grey_colour(im, p)
    print("stalk x %.2f top %.2f half width %.2f colour %s" % (stalk + (grey,)))
    print("flank bow %.2f px (started at 0.0 and at 0.3: the fit keeps 0.0, rms 0.085 against 0.092 at 0.3: straight flanks)" % bow(p))
    print("coverage art / fit (rows %d..%d, cols %d..%d):" % (Y0, Y1 - 1, X0, X1 - 1))
    for j in range(Y1 - Y0):
        print("%4d " % (Y0 + j) + "".join("%4d" % round(100 * cov[j, i]) for i in range(X1 - X0)))
        print("     " + "".join("%4d" % round(100 * (cn + cg)[j, i]) for i in range(X1 - X0)))
    if "--write" in sys.argv:
        d = json.load(open(SCENE, encoding="utf-8"))
        sc = d["states"]["idle"]["scene"]
        hit = [it for it in sc if any(L.get("name", "").startswith("upper tab (tab-grass): rim") for L in it["layers"])]
        assert len(hit) == 1
        it = hit[0]
        keep = [L for L in it["layers"] if L.get("name", "").startswith("upper tab (tab-grass): rim")]
        clip = keep[-1]["shape"]
        it["layers"] = keep + layers(p, grey, clip)
        # the tray's light rail (els_trays.py chrome: rect x 254..797, y 494..497.5) ran across the upper tab's socket: a pale band
        # over the socket's left side (x 254..257) and its right ring (x 286..290), where the art has the socket's own ring pixels
        # (BaseTerrainPanel.pcx rows 494..497: bdbdde-like ring colours at x 254..256, the rail's d6d6e7 from x 290 on). The rail is
        # now the rect minus the socket's circle (271.5, 500.7) r 19.2 (els_trays.R1): it starts where the art's does
        rails = [L for L in sc[0]["layers"] if L.get("name") == "tray: light rail along the top"]
        assert len(rails) == 1
        if rails[0]["shape"].get("t") != "sub":
            rails[0]["shape"] = {"t": "sub", "a": rails[0]["shape"], "b": {"t": "circle", "c": [271.5, 500.7], "r": 19.2}}
        with open(SCENE, "w", encoding="utf-8", newline="\n") as f:   # the scene files' own form (hp.save_scene: one line)
            f.write(json.dumps(d))
        print("wrote", SCENE)


if __name__ == "__main__":
    main()
