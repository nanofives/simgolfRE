"""P37C (re/roadmap/P37_HOLE_ADVISOR.md "P37C", re/analysis/course/TILE_MOOD.md): the problem spots on the course view
(port/src/sim/holeadvice.cpp problem_spots*, drawn by tick_frame.inc P37C_ProblemSpots and the "p37.spots" legend).

- Tile selection on a fixed record: three holes (one closed), mood-lowering counts (g_tileMoodDown) and ball rests
  (g_ballStopCount) on rough, deep rough, fairway and water tiles. problemSpots.select equals a Python reference of the rule: a tile
  belongs to the open hole whose course line (tee centre, the set g_holePoints from 200 to 100 yards, cup centre) passes nearest its
  centre (ties to the lower hole); bad = g_tileMoodDown > 0, rough = types 4 / 5 with g_ballStopCount > 0. The selected hole follows
  the camera tile only (not the player's golfer's hole: a save with the player out keeps g_panelMode 3 while the camera looks
  elsewhere).
- The strength of a bad tile (problemSpots.quads' kind) is 1, 2..3, 4..7, 8 and more -> kinds 0..3; the rough quads (kind 4) lie
  inside their tile's quad.
- The GameState is never written: the image is byte-identical after every entry, with the option on and off (the same input).
- The option off, or its toggle off, draws nothing (no quad), as the frame code calls the same builder. Round 2 (Mariano,
  2026-12-09): the toggle starts off in the library (the app's M shows the spots), so every test sets it with problemSpots.option.
Negative control: the reference with the game's nearestHole rule (three points, closed holes counted) selects other tiles on this
record (the test sees the rule).
"""
from __future__ import annotations

import ctypes as C
import math
import struct

import pytest

from port.test.test_terrain import need_exe, new_state, objs
from port.test.test_terrain_gen import _fixed_image

pytestmark = pytest.mark.port

OUT_VA = 0x30000000
CAP = 4096
N = 50
REC = 0x208

# the fixed record: (par, tee, cup, hole points [(x, y) world or None] x3 in record order 0, 1, 2)
HOLES = {
    1: (4, (10, 8), (10, 30), [None, None, None]),
    2: (5, (24, 8), (30, 34), [(30 << 10, 28 << 10), None, (26 << 10, 18 << 10)]),   # a dogleg through two set points
    3: (0, (40, 40), (44, 44), [None, None, None]),                                    # closed: never selected
}
# (x, y, type, mood_down, ball_stops)
TILES = [
    (10, 12, 4, 1, 3),    # hole 1 rough: bad 1 + rough
    (11, 20, 4, 0, 2),    # hole 1 rough: rough only
    (9, 22, 5, 9, 1),     # hole 1 deep rough: bad 9 + rough
    (10, 25, 2, 4, 5),    # hole 1 fairway: bad 4, ball stops on fairway (not rough)
    (12, 15, 17, 2, 0),   # hole 1 water: bad 2
    (17, 10, 4, 3, 1),    # between the holes (nearer hole 1's line)
    (18, 12, 4, 6, 2),    # between the holes (nearer hole 2's line)
    (25, 14, 4, 255, 4),  # hole 2 rough
    (29, 26, 2, 7, 0),    # hole 2 fairway
    (31, 33, 1, 2, 9),    # hole 2 green: bad, balls on the green (not rough)
    (42, 42, 4, 8, 8),    # near the closed hole: nearest open is hole 2
    (3, 45, 0, 0, 7),     # a tee type with stops, no bad: nothing
]


def _line(h):
    par, tee, cup, pts = HOLES[h]
    xs = [(tee[0] << 10) + 0x200]
    ys = [(tee[1] << 10) + 0x200]
    for j in (2, 1, 0):
        if pts[j] is not None:
            xs.append(pts[j][0])
            ys.append(pts[j][1])
    xs.append((cup[0] << 10) + 0x200)
    ys.append((cup[1] << 10) + 0x200)
    return xs, ys


def _seg2(px, py, ax, ay, bx, by):
    dx, dy = bx - ax, by - ay
    l2 = dx * dx + dy * dy
    t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / l2)) if l2 > 0 else 0.0
    ex, ey = ax + t * dx - px, ay + t * dy - py
    return ex * ex + ey * ey


def ref_tile_hole(x, y):
    px, py = (x << 10) + 0x200, (y << 10) + 0x200
    best_h, best = 0, None
    for h in sorted(HOLES):
        if HOLES[h][0] == 0:
            continue
        xs, ys = _line(h)
        d = _seg2(px, py, xs[0], ys[0], xs[0], ys[0])
        for k in range(len(xs) - 1):
            d = min(d, _seg2(px, py, xs[k], ys[k], xs[k + 1], ys[k + 1]))
        if best is None or d < best:
            best, best_h = d, h
    return best_h


def ref_nearest_hole_game(x, y):
    """the game's nearestHole (port course.cpp nearest_hole): tee, cup and fairway point 2 only, every hole record 1..18 (a closed
    hole reads tee = cup = (0, 0)), approximate distance replaced by the Euclidean one (the control only needs a differing pick)"""
    best_h, best = -1, None
    for h in range(1, 19):
        par, tee, cup, pts = HOLES.get(h, (0, (0, 0), (0, 0), [None, None, None]))
        cands = [tee, cup]
        if pts[2] is not None:
            cands.append((pts[2][0] >> 10, pts[2][1] >> 10))
        for cx, cy in cands:
            d = math.hypot(cx - x, cy - y)
            if best is None or d < best:
                best, best_h = d, h
    return best_h


def level(c):
    return 0 if c <= 0 else 1 if c == 1 else 2 if c <= 3 else 3 if c <= 7 else 4


def ref_spots(hole, rule=ref_tile_hole):
    bad, rough = [], []
    for x, y, t, down, stops in sorted(TILES, key=lambda r: r[0] * N + r[1]):
        if rule(x, y) != hole:
            continue
        if down > 0:
            bad.append((x * N + y, down))
        if stops > 0 and t in (4, 5):
            rough.append((x * N + y, stops))
    return bad, rough


def _state(portlib):
    st = new_state(portlib).__enter__()
    img = bytearray(_fixed_image(portlib))
    o = objs(portlib)

    def put(name, data, at=0):
        off = o[name][0]
        img[off + at:off + at + len(data)] = data
    put("g_date", struct.pack("<i", 0x4B0C))
    put("g_zoomScale", struct.pack("<i", 2))
    put("g_cameraRot", struct.pack("<i", 0))
    put("g_screenWidth", struct.pack("<i", 800))
    put("g_screenHeight", struct.pack("<i", 600))
    put("f_w_4c2e00", struct.pack("<i", 5))
    put("g_panelMode", struct.pack("<i", 0))
    put("g_playerGolfer", struct.pack("<i", -1))
    put("gCameraTileX", struct.pack("<i", 10))
    put("gCameraTileY", struct.pack("<i", 20))
    for h in range(20):
        rec = bytearray(REC)
        if h in HOLES:
            par, tee, cup, _ = HOLES[h]
            rec[0] = par
            struct.pack_into("<4i", rec, 8, tee[0], tee[1], tee[0], tee[1])
            struct.pack_into("<2i", rec, 0x18, cup[0], cup[1])
        put("g_holes", bytes(rec), REC * h)
        pts = HOLES[h][3] if h in HOLES else [None, None, None]
        put("g_holePoints", b"".join(struct.pack("<2i", *(p if p else (-1, -1))) for p in pts), 0x18 * h)
    st.load_image(bytes(img))
    types = bytearray([2]) * (N * N)
    down = bytearray(N * N)
    stops = bytearray(N * N)
    for x, y, t, d, s in TILES:
        types[x * N + y], down[x * N + y], stops[x * N + y] = t, d, s
    st.mem_write(st.grid_va("g_tileType"), bytes(types))
    st.mem_write(st.grid_va("g_tileMoodDown"), bytes(down))
    st.mem_write(st.grid_va("g_ballStopCount"), bytes(stops))
    st.mem_write(st.grid_va("g_cornerLevel"), bytes([4]) * ((N + 1) ** 2))
    buf = st.map(OUT_VA, (C.c_int32 * (9 * CAP))())
    return st, buf


def _grids(st):
    return b"".join(st.mem_read(st.grid_va(g), N * N) for g in ("g_tileType", "g_tileMoodDown", "g_ballStopCount", "g_tileMoodUp"))


def _select(st, buf, hole):
    k = st.call("problemSpots.select", [hole, OUT_VA, CAP]).eax
    rows = [tuple(buf[3 * i:3 * i + 3]) for i in range(k)]
    return [(t, c) for kind, t, c in rows if kind == 0], [(t, c) for kind, t, c in rows if kind == 1]


def _quads(st, buf):
    k = st.call("problemSpots.quads", [OUT_VA, CAP]).eax
    return [(buf[9 * i], tuple(buf[9 * i + 1:9 * i + 5]), tuple(buf[9 * i + 5:9 * i + 9])) for i in range(k)]


def _option(st, on, shown):
    return st.call("problemSpots.option", [1 if on else 0, 1 if shown else 0]).eax


@need_exe
def test_tile_selection_equals_reference(portlib):
    st, buf = _state(portlib)
    prev = _option(st, True, True)
    try:
        seen = 0
        for hole in (1, 2, 3):
            bad, rough = _select(st, buf, hole)
            assert (bad, rough) == ref_spots(hole), (hole, bad, rough, ref_spots(hole))
            seen += len(bad) + len(rough)
        assert seen > 8
        assert _select(st, buf, 3) == ([], [])   # closed hole
        for x, y, *_ in TILES:
            assert st.call("problemSpots.tileHole", [x, y]).eax == ref_tile_hole(x, y), (x, y)
        # the selected hole: the camera's tile, also while the player's golfer (on hole 1) aims
        o = objs(portlib)
        assert st.call("problemSpots.hole", []).eax == 1
        st.write(o["gCameraTileX"][0], struct.pack("<i", 28))
        st.write(o["gCameraTileY"][0], struct.pack("<i", 30))
        assert st.call("problemSpots.hole", []).eax == 2
        st.write(o["g_panelMode"][0], struct.pack("<i", 3))
        st.write(o["g_playerGolfer"][0], struct.pack("<i", 0))
        st.write(o["g_golfers"][0] + 0x21, struct.pack("<b", 1))
        assert st.call("problemSpots.hole", []).eax == 2
        st.write(o["gCameraTileX"][0], struct.pack("<i", 42))
        st.write(o["gCameraTileY"][0], struct.pack("<i", 43))
        assert st.call("problemSpots.hole", []).eax == 2   # beside the closed hole 3: the nearest open one
    finally:
        st.call("problemSpots.option", [prev & 1, (prev >> 1) & 1])
        st.close()


@need_exe
def test_negative_control_game_rule_differs(portlib):
    """the game's nearestHole rule on the same record picks other tiles for hole 1 or 2: the test sees the rule"""
    differs = any(ref_spots(h, ref_nearest_hole_game) != ref_spots(h) for h in (1, 2))
    assert differs


@need_exe
def test_quads_levels_and_option_off(portlib):
    st, buf = _state(portlib)
    prev = _option(st, True, True)
    try:
        bad, rough = ref_spots(1)
        q = _quads(st, buf)
        kinds = sorted(k for k, _, _ in q)
        assert kinds == sorted([level(c) - 1 for _, c in bad] + [4] * len(rough)), kinds
        assert {0, 3, 4} <= set(kinds)
        # a rough quad lies inside its tile's quad (the tile's middle half): its corners within the tile's bounding box
        # (every rough tile that is also a bad tile: its rough quad lies inside that bad quad)
        full = [(xs, ys) for k, xs, ys in q if k != 4]
        inside = sum(1 for k, xs, ys in q if k == 4 and any(
            min(fx) < min(xs) and max(xs) < max(fx) and min(fy) < min(ys) and max(ys) < max(fy) for fx, fy in full))
        assert inside == len({t for t, _ in bad} & {t for t, _ in rough}) >= 2, inside
        # the option off, or the toggle off: nothing
        _option(st, False, True)
        assert _quads(st, buf) == []
        _option(st, True, False)
        assert _quads(st, buf) == []
        assert st.call("problemSpots.option", [1, 1]).eax == 1   # previous: option on, toggle off
    finally:
        st.call("problemSpots.option", [prev & 1, (prev >> 1) & 1])
        st.close()


@need_exe
def test_gamestate_unchanged_with_option_on_and_off(portlib):
    st, buf = _state(portlib)
    prev = _option(st, True, True)
    try:
        img0, g0 = st.image(), _grids(st)
        for on in (True, False):
            _option(st, on, True)
            for hole in (0, 1, 2, 3):
                _select(st, buf, hole)
                st.call("problemSpots.legend", [hole, OUT_VA, 4 * CAP])
            st.call("problemSpots.hole", [])
            for x, y, *_ in TILES:
                st.call("problemSpots.tileHole", [x, y])
            n = len(_quads(st, buf))
            assert (n > 0) == on
            assert st.image() == img0 and _grids(st) == g0, f"the problem spots wrote the GameState (option {'on' if on else 'off'})"
        # the legend names the hole and counts the spots
        k = st.call("problemSpots.legend", [1, OUT_VA, 4 * CAP]).eax
        text = bytes(C.string_at(C.addressof(buf), k)).decode("latin-1")
        bad, rough = ref_spots(1)
        assert "Hole 1" in text and f"({len(bad)} spots" in text and f"({len(rough)} spots)" in text, text
    finally:
        st.call("problemSpots.option", [prev & 1, (prev >> 1) & 1])
        st.close()


@need_exe
def test_library_default_off(portlib):
    with new_state(portlib) as st:
        prev = st.call("problemSpots.option", [0, 0]).eax
        assert prev & 1 == 0, "the library default is off (the app sets it)"
        assert prev & 2 == 0, "the toggle starts off: the spots are hidden until M (round 2)"
        st.call("problemSpots.option", [prev & 1, (prev >> 1) & 1])
