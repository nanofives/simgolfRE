"""P37D (re/roadmap/P37_HOLE_ADVISOR.md "P37D", re/analysis/course/HOLE_RATING.md section 7): the price of each hole advisor
suggestion (port/src/sim/holeadvice.cpp paint_price / path_price / object_price / fix_cost), judged against the port's own build
code: the test entry tick.buildClick runs one left click through the frame body's world-click handlers (tick_frame.inc H2_Terrain,
H2_TerrainSpecial for the path tool 0xa0, H2_Build for an object tool) and returns the cash it took.

On a fixed record (two open holes, tiles of rough, deep rough, sand, water, tree, marsh and fairway with ball rests, a locked tile,
a one-tile Flower Bed and a small landmark on rough rest tiles):
- every per-tile price (paint_price for fairway, rough and sand over each terrain; path_price on land and water; object_price for
  the Snack Bar and a Pro Shop at levels 0 / 1 / 3, on plain fairway and over marsh) equals the charge of that click;
- the "rough to fairway" fix of a lie complaint names the hole's rough and deep rough tiles where balls came to rest (P37C's
  problem-spots selection) minus the ones a click would not charge, and its total equals the sum of the clicks on those tiles; the
  same for the bad-lie set of the too-hard hint;
- the per-tile and object suggestions equal the matching click; the staff wages equal the hire screen's table;
- the GameState is never written by any price entry or by the advisor's lines (option on and off); with the option off the lines
  carry no price, with it on the priced complaint lines do.
Negative control: the paint price with the two attribute bytes swapped (the new type's removal byte + the old type's cost byte)
differs from the handler's charge on this record (the test sees the rule).
"""
from __future__ import annotations

import ctypes as C
import struct

import pytest

from port.test.segments import INSTALL
from port.test.test_terrain import need_exe, new_state, objs
from port.test.test_terrain_gen import _fixed_image

pytestmark = pytest.mark.port

OUT_VA = 0x30000000
CAP = 4096
N = 50
REC = 0x208
FAIRWAY, ROUGH, DEEP, SAND, TREE, WATER, MARSH = 2, 4, 5, 7, 13, 17, 19
SNACK_BAR, PRO_SHOP = 7, 8
LOCK, OBJECT = 1 << 15, 1 << 10

HOLES = {
    1: (4, (10, 8), (10, 30)),
    2: (5, (30, 8), (30, 36)),
}
# (x, y, type, ball_stops, flags)
TILES = [
    (10, 12, ROUGH, 3, 0),
    (11, 20, ROUGH, 2, 0),
    (9, 22, DEEP, 1, 0),
    (11, 23, DEEP, 4, 0),
    (10, 25, FAIRWAY, 5, 0),     # balls on fairway: not a bad lie
    (12, 15, WATER, 0, 0),
    (9, 16, SAND, 2, 0),
    (11, 17, TREE, 0, 0),
    (8, 18, ROUGH, 6, LOCK),     # locked: the paint click refuses it
    (12, 19, ROUGH, 2, OBJECT),  # a one-tile Flower Bed on it: the click clears it and charges the paint
    (14, 21, ROUGH, 3, OBJECT),  # a small landmark on it (value 0x10): the click is refused
    (30, 14, ROUGH, 4, 0),       # hole 2
    (31, 20, SAND, 1, 0),
    (20, 40, MARSH, 0, 0),       # a marsh lot for the placement-area price
    (21, 40, MARSH, 0, 0),
]
CASH = 1000000


def _put(o, img, name, data, at=0):
    off = o[name][0]
    img[off + at:off + at + len(data)] = data


def _state(portlib, flags_extra=True):
    st = new_state(portlib).__enter__()
    img = bytearray(_fixed_image(portlib))
    o = objs(portlib)
    _put(o, img, "g_date", struct.pack("<i", 0x4B0C))
    _put(o, img, "g_screenWidth", struct.pack("<i", 800))
    _put(o, img, "g_screenHeight", struct.pack("<i", 600))
    _put(o, img, "g_panelMode", struct.pack("<i", 0))
    _put(o, img, "g_playerGolfer", struct.pack("<i", -1))
    _put(o, img, "g_cash_div100", struct.pack("<i", CASH))
    _put(o, img, "g_holesPlusOne", struct.pack("<i", 3))
    _put(o, img, "g_landmarkPick", struct.pack("<i", -1))
    _put(o, img, "f_w_4c2848", struct.pack("<4i", -1, 0, 0, -1))
    _put(o, img, "g_placed_objects", struct.pack("<hhhBBii", 2, 12, 19, 0, 0, 0, 0), 16 * 1)   # record 0 stays free
    _put(o, img, "g_placed_objects", struct.pack("<hhhBBii", 4, 14, 21, 0, 0, 0x10, 0), 16 * 2)
    for h in range(20):
        rec = bytearray(REC)
        if h in HOLES:
            par, tee, cup = HOLES[h]
            rec[0] = par
            struct.pack_into("<4i", rec, 8, tee[0], tee[1], tee[0], tee[1])
            struct.pack_into("<2i", rec, 0x18, cup[0], cup[1])
        _put(o, img, "g_holes", bytes(rec), REC * h)
        _put(o, img, "g_holePoints", struct.pack("<6i", -1, -1, -1, -1, -1, -1), 0x18 * h)
    st.load_image(bytes(img))
    st.files_root(str(INSTALL))
    st.call("audio_exe.stubRequests", [1])   # the click's sounds: stubbed (no audio state is judged here), as test_buyland.py does
    types = bytearray([FAIRWAY]) * (N * N)
    stops = bytearray(N * N)
    flags = bytearray(2 * N * N)
    for x, y, t, s, f in TILES:
        types[x * N + y], stops[x * N + y] = t, s
        struct.pack_into("<H", flags, 2 * (x * N + y), f)
    st.mem_write(st.grid_va("g_tileType"), bytes(types))
    st.mem_write(st.grid_va("g_ballStopCount"), bytes(stops))
    st.mem_write(st.grid_va("g_tileFlags"), bytes(flags))
    st.mem_write(st.grid_va("g_cornerLevel"), bytes([4]) * ((N + 1) ** 2))
    buf = st.map(OUT_VA, (C.c_int32 * (9 * CAP))())
    return st, buf


def _snapshot(st):
    return st.image(), b"".join(st.mem_read(st.grid_va(g), n) for g, n in
                                (("g_tileType", N * N), ("g_ballStopCount", N * N), ("g_tileFlags", 2 * N * N)))


def _restore(st, snap):
    img, grids = snap
    st.load_image(img)
    st.mem_write(st.grid_va("g_tileType"), grids[:N * N])
    st.mem_write(st.grid_va("g_ballStopCount"), grids[N * N:2 * N * N])
    st.mem_write(st.grid_va("g_tileFlags"), grids[2 * N * N:])


def _i32(v):
    return struct.unpack("<i", struct.pack("<I", v & 0xFFFFFFFF))[0]


def _click(st, x, y, tool, tool3=-1, variant=-1):
    return _i32(st.call("tick.buildClick", [x, y, tool & 0xFFFFFFFF, tool3 & 0xFFFFFFFF, variant & 0xFFFFFFFF]).eax)


def _paint(st, x, y, t):
    return _i32(st.call("fixCost.paint", [x, y, t]).eax)


def _fix(st, buf, hole, kind, word=0):
    k = st.call("fixCost.fix", [hole, kind, word, OUT_VA, CAP]).eax
    head = [_i32(v) for v in buf[:8]]
    return head, [buf[8 + i] for i in range(k)]


def _attr(portlib, st, t, off):
    o = objs(portlib)
    return struct.unpack_from("<b", st.image(), o["g_tileTypeAttrs"][0] + 0x30 * t + off)[0]


def _poke(portlib, st, name, fmt, value, at=0):
    st.write(objs(portlib)[name][0] + at, struct.pack(fmt, value))


@need_exe
def test_paint_prices_equal_the_handler(portlib):
    st, buf = _state(portlib)
    try:
        snap = _snapshot(st)
        seen = []
        for x, y, t, *_ in TILES:
            for to in (FAIRWAY, ROUGH, SAND):
                _restore(st, snap)
                want = _paint(st, x, y, to)
                got = _click(st, x, y, to)
                assert want == got, (x, y, t, to, want, got)
                seen.append(got)
        # a plain fairway tile: fairway on it charges nothing, sand on it its price
        _restore(st, snap)
        assert _paint(st, 40, 40, FAIRWAY) == 0 == _click(st, 40, 40, FAIRWAY)
        _restore(st, snap)
        assert _paint(st, 40, 40, SAND) == _click(st, 40, 40, SAND) > 0
        assert len({v for v in seen if v > 0}) >= 4, seen   # the record spreads the prices
        assert 0 in seen                                     # and holds refused clicks (lock, landmark, same type)
    finally:
        st.close()


@need_exe
def test_negative_control_swapped_bytes_differ(portlib):
    st, buf = _state(portlib)
    try:
        snap = _snapshot(st)
        differ = 0
        for x, y, t, s, f in TILES:
            if f:
                continue
            for to in (FAIRWAY, SAND):
                if t == to:
                    continue
                _restore(st, snap)
                swapped = _attr(portlib, st, to, 0x24) + _attr(portlib, st, t, 0x23)
                differ += swapped != _click(st, x, y, to)
        assert differ > 0
    finally:
        st.close()


@need_exe
def test_rough_fix_names_p37c_tiles_and_sums_the_clicks(portlib):
    st, buf = _state(portlib)
    try:
        snap = _snapshot(st)
        for hole in (1, 2):
            head, tiles = _fix(st, buf, hole, 0x02, ROUGH)
            priced, action, ntiles, total, new_type = head[:5]
            assert priced == 1 and action == 1 and new_type == FAIRWAY
            # P37C's problem-spots selection for the hole: its rough rest tiles (types 4 and 5)
            st.call("problemSpots.option", [1, 1])
            k = st.call("problemSpots.select", [hole, OUT_VA, CAP]).eax
            rows = [tuple(buf[3 * i:3 * i + 3]) for i in range(k)]
            st.call("problemSpots.option", [0, 0])
            rough = [t for kind, t, c in rows if kind == 1]
            refused = [x * N + y for x, y, t, s, f in TILES if t in (ROUGH, DEEP) and s > 0 and (x, y) in ((8, 18), (14, 21))]
            assert tiles == [t for t in rough if t not in refused], (hole, tiles, rough)
            _restore(st, snap)
            charged = sum(_click(st, t // N, t % N, FAIRWAY) for t in rough)   # every rest tile clicked: the refused ones charge 0
            assert charged == total and ntiles == len(tiles), (hole, charged, total)
            if hole == 1:
                assert ntiles == 5
            _restore(st, snap)
        # a sand complaint names the hole's sand rest tiles; the too-hard hint every bad-lie rest tile (walk byte > 0, not water)
        head, tiles = _fix(st, buf, 1, 0x03, SAND)
        assert tiles == [9 * N + 16] and head[3] == _click(st, 9, 16, FAIRWAY)
        _restore(st, snap)
        head, tiles = _fix(st, buf, 1, 0x100)
        walk = {t: _attr(portlib, st, t, 0x22) for t in range(23)}
        want = sorted(x * N + y for x, y, t, s, f in TILES if s > 0 and walk[t] > 0 and t != WATER and (x, y) not in ((8, 18), (14, 21))
                      and st.call("problemSpots.tileHole", [x, y]).eax == 1)
        assert tiles == want and len(want) >= 5, (tiles, want)
        assert head[3] == sum(_click(st, t // N, t % N, FAIRWAY) for t in want)
    finally:
        st.close()


@need_exe
def test_per_tile_path_object_and_wage_suggestions(portlib):
    st, buf = _state(portlib)
    o = objs(portlib)
    try:
        snap = _snapshot(st)
        # per-tile repaints: water to rough (0x0d), a tree to fairway (0x0c with the tree named), sand over fairway (0x04, too easy)
        for kind, word, at, to in ((0x0d, 0, (12, 15), ROUGH), (0x0c, TREE, (11, 17), FAIRWAY), (0x04, 0, (40, 40), SAND),
                                   (0x101, 0, (40, 40), SAND)):
            _restore(st, snap)
            head, _ = _fix(st, buf, 1, kind, word)
            assert head[0] == 1 and head[1] == 2, (kind, head)
            assert head[3] == _click(st, at[0], at[1], to), (kind, head)
        # the path tool 0xa0: land and water; the steep-slope suggestion quotes the land price
        _restore(st, snap)
        land = _i32(st.call("fixCost.path", [40, 41]).eax)
        assert land == _click(st, 40, 41, 0xa0) == 2
        _restore(st, snap)
        water = _i32(st.call("fixCost.path", [12, 15]).eax)
        assert water == _click(st, 12, 15, 0xa0) == 15
        assert _fix(st, buf, 1, 0x2b)[0][3] == land
        # objects: the Snack Bar (the thirst / hunger suggestion) and a Pro Shop at three levels, on fairway and over the marsh lot
        for typ, lvl, at in ((SNACK_BAR, 0, (40, 30)), (PRO_SHOP, 0, (40, 30)), (PRO_SHOP, 1, (40, 30)), (PRO_SHOP, 3, (40, 30)),
                             (SNACK_BAR, 0, (20, 40)), (PRO_SHOP, 1, (20, 40))):
            _restore(st, snap)
            _poke(portlib, st, "g_objectTypeLevel", "<i", lvl, 4 * typ)
            want = _i32(st.call("fixCost.object", [typ, at[0], at[1]]).eax)
            table = _i32(st.call("fixCost.object", [typ, 0xFFFFFFFF, 0xFFFFFFFF]).eax)
            word = struct.unpack_from("<h", st.image(), o["f_tab_buildItems_4c26b0"][0] + 20 * typ + 18)[0]
            assert table == word * (lvl + 2) // 2
            got = _click(st, at[0], at[1], -1, typ)
            assert want == got > 0, (typ, lvl, at, want, got)
            if at == (20, 40):
                assert want > table   # the marsh lot's clearing is in the price
            if typ == SNACK_BAR and lvl == 0 and at == (40, 30):
                assert _fix(st, buf, 1, 0x0f)[0][3] == table == want
        # wages: the hire screen's table (f_tab_bytes_4c2e2c, shown times 100)
        tab = st.image()[o["f_tab_bytes_4c2e2c"][0]:][:8]
        for k in range(8):
            assert _i32(st.call("fixCost.wage", [k]).eax) == struct.unpack("<b", tab[k:k + 1])[0]
        assert _fix(st, buf, 1, 0x15)[0][3] == struct.unpack("<b", tab[3:4])[0]
        assert _fix(st, buf, 1, 0x18)[0][3] == struct.unpack("<b", tab[4:5])[0]
        # suggestions with no build action stay unpriced
        for kind in (0x09, 0x17, 0x1e, 0x23):
            assert _fix(st, buf, 1, kind)[0][0] == 0
    finally:
        st.close()


def _complaints(portlib, st):
    """hole 1 judged with plays and complaints: rough lie (kind 2, word rough), thirst (0x0e), waiting (0x15)"""
    o = objs(portlib)
    base = o["g_holes"][0] + REC
    st.write(base + 0x20, struct.pack("<2i", 20, 10))
    for k, n, w in ((0x02, 12, ROUGH), (0x0e, 8, 0), (0x15, 5, 0)):
        st.write(base + 0xd8 + 2 * k, struct.pack("<h", n))
        st.write(base + 0x16c + 2 * k, struct.pack("<H", w))
    st.write(base + 0x158, struct.pack("<h", -20))


def _lines(st, buf, hole):
    k = st.call("holeAdvice.lines", [hole, OUT_VA, 4 * CAP]).eax
    return bytes(C.string_at(C.addressof(buf), k)).decode("latin-1")


@need_exe
def test_lines_priced_with_option_and_gamestate_unchanged(portlib):
    st, buf = _state(portlib)
    try:
        _complaints(portlib, st)
        prev = st.call("fixCost.option", [0]).eax
        assert prev == 0, "the library default is off (the app sets it)"
        snap = _snapshot(st)
        off = _lines(st, buf, 1)
        assert _snapshot(st) == snap
        st.call("fixCost.option", [1])
        on = _lines(st, buf, 1)
        assert _snapshot(st) == snap, "the priced lines wrote the GameState"
        for args in (("fixCost.paint", [10, 12, FAIRWAY]), ("fixCost.path", [12, 15]), ("fixCost.object", [7, 20, 40]),
                     ("fixCost.wage", [4]), ("fixCost.fix", [1, 0x02, ROUGH, OUT_VA, CAP]), ("fixCost.fix", [1, 0x100, 0, OUT_VA, CAP])):
            st.call(*args)
        assert _snapshot(st) == snap, "a price entry wrote the GameState"
        head, tiles = _fix(st, buf, 1, 0x02, ROUGH)
        money = f"{head[3] * 100:,}"
        assert f"    Cost: fairway on {head[2]} landing tiles: {money}" in on.splitlines(), on
        assert "Cost:" not in off
        assert sum(1 for l in on.splitlines() if l.startswith("    Cost: ")) == 3   # rough lie, thirst, waiting
        assert " a week" in on and " from " in on
        # the unpriced lines are the priced text without its cost lines, in order
        assert [l for l in on.splitlines() if not l.startswith("    Cost: ")] == off.splitlines()
    finally:
        st.call("fixCost.option", [0])
        st.close()
