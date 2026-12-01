"""P42C (decision G35-4, play switch updateGolfers.partnerWaitOffLand, log/roadmap/P42/P42C_notes.md).

A golfer whose ball lies nearer the cup than its partner's waits for the partner's shot one tile from the partner's ball, at
-D(cup direction - ((record & 1) + 1)) (updateGolfers+0x15bc..updateGolfers+0x1657), and the only test of that spot is the water
test (updateGolfers+0x1659). Next to the land's edge the golfer waits off the land (Mariano's Scorpion Cove hole 9). At 1 (the
original) that is kept; at 0 the spot is used only when canStep allows the step into it from the ball's tile, else the mirror spot
(or another side, or straight behind the ball), else the golfer's own ball.

Setting: mood5_fixture/00 with one pair left on hole 5 (tee (29, 23), cup (28, 16)): the partner P held at its ball (a long
wait, so it never plays), the golfer G at its own ball one tile nearer the cup, both with a shot played (flag bit 10). A first
run with nothing changed finds the tile G waits on (the original's spot S, beside P's ball). Then every tile within 3 tiles of P's ball on S's side of the line from
P's ball through G's ball (S included) is made type 0x14, the type clearTile gives land outside the course, and updateGolfers runs
for a few hundred frames. The test counts the frames in which G stands on a 0x14 tile. A last case clears every tile around P's
ball but G's: at 0 G then waits at its own ball. The turn case: G's ball is the farther one, at the edge of its tile away from the
cup with the land ending behind it; G walks to the point 0x140 behind its ball before it plays (updateGolfers+0x167d..
updateGolfers+0x16ba, no test): at 1 that point is off the land, at 0 G stands at its ball, and it still plays.
Run as one file per process: `pytest port/test/test_golfers_partnerwait.py`.
"""
from __future__ import annotations

import struct

import pytest

from port.test.test_defects_p28 import _seg_image

pytestmark = pytest.mark.port

SWITCH = "updateGolfers.partnerWaitOffLand"
DX = (0, 1, 1, 1, 0, -1, -1, -1)   # f_tab_dirDx_4c2878 / f_tab_dirDy_4c2898
DY = (-1, -1, 0, 1, 1, 1, 0, -1)
OFF_LAND = 0x14
HOLE = 5
FRAMES = 400


@pytest.fixture(autouse=True)
def _reset(portlib):
    portlib.defect_reset()
    yield
    portlib.defect_reset()


def _run(lib, switch, clear_side=None, frames=FRAMES, turn=False):
    """G's positions per frame, the tile types at the end, P's ball and G's ball; clear_side = (sx, sy) a tile offset from P's ball
    tile: the tiles on its side of the P -> G line are made 0x14. turn: G's ball is the farther one (G plays first), on P's ball
    tile at its edge away from the cup, every tile behind that tile (within 3) made 0x14; P's ball one tile nearer the cup"""
    from port.test.test_golfers import VL
    lib.defect(SWITCH, switch)
    o = {n: v for n, v, _ in lib.objects()}
    with lib.state() as st:
        st.set_data_base(VL.DATA_VA)
        st.write(0, _seg_image("mood5_fixture", "00"))
        G, H, T = o["g_golfers"], o["g_holes"], o["g_tileType"]
        live = [g for g in range(0x98) if st.read(G + g * 0x100 + 0x21, 1)[0] not in (0, 0xFF)]
        assert len(live) >= 2, live
        gp, gg = sorted(live[:2])   # P plays first (its ball is farther), G waits
        for g in range(0x98):
            if g not in (gp, gg):
                st.write(G + g * 0x100 + 0x21, b"\x00")
        fl = struct.unpack("<I", st.read(o["g_flags"], 4))[0]
        st.write(o["g_flags"], struct.pack("<I", fl & ~0x4200000))            # outside a championship / pro match
        st.write(o["g_playerGolfer"], struct.pack("<i", -1))
        hr = H + HOLE * 0x208
        tx, ty = struct.unpack("<ii", st.read(hr + 8, 8))
        cx, cy = struct.unpack("<ii", st.read(hr + 0x18, 8))
        # the step from the tee towards the cup (the hole's long axis), P's ball 2 steps out, G's ball one step further (both still
        # at least 2 steps short of the cup tile, off the green); both tiles the type of the tile one step from the tee
        hdir = max(range(8), key=lambda k: (DX[k] * (cx - tx) + DY[k] * (cy - ty)) / (DX[k] ** 2 + DY[k] ** 2) ** 0.5)
        assert max(abs(cx - tx), abs(cy - ty)) >= 5, ((tx, ty), (cx, cy))
        bx, by = tx + 2 * DX[hdir], ty + 2 * DY[hdir]
        ox, oy = bx + DX[hdir], by + DY[hdir]
        ground = st.read(T + (tx + DX[hdir]) * 50 + ty + DY[hdir], 1)
        st.write(T + bx * 50 + by, ground)
        st.write(T + ox * 50 + oy, ground)
        pball = ((bx << 10) + 0x200, (by << 10) + 0x200)
        gball = ((ox << 10) + 0x200, (oy << 10) + 0x200)
        start = gball
        if turn:   # G plays first: its ball 0x1f0 from its tile's centre away from the cup, so the point behind it is in the next tile
            start = pball
            gball = (pball[0] - DX[hdir] * 0x1f0, pball[1] - DY[hdir] * 0x1f0)
            pball = ((ox << 10) + 0x200, (oy << 10) + 0x200)
            for ddx in range(-3, 4):
                for ddy in range(-3, 4):
                    if ddx * DX[hdir] + ddy * DY[hdir] < 0:
                        st.write(T + (bx + ddx) * 50 + by + ddy, bytes([OFF_LAND]))
        if clear_side == "all":
            for ddx in range(-2, 3):
                for ddy in range(-2, 3):
                    x, y = bx + ddx, by + ddy
                    if (x, y) not in ((bx, by), (ox, oy)):
                        st.write(T + x * 50 + y, bytes([OFF_LAND]))
        elif clear_side is not None:
            sx, sy = clear_side
            ax, ay = DX[hdir], DY[hdir]                                   # the P -> G line
            side = sx * ay - sy * ax
            assert side != 0, clear_side
            for ddx in range(-3, 4):
                for ddy in range(-3, 4):
                    if (ddx * ay - ddy * ax) * side > 0:
                        x, y = bx + ddx, by + ddy
                        if 0 <= x < 50 and 0 <= y < 50:
                            st.write(T + x * 50 + y, bytes([OFF_LAND]))

        def golfer(g, partner, pos, ball, wait):
            r = G + g * 0x100
            st.write(r, struct.pack("<ii", *pos))
            st.write(r + 0x10, struct.pack("<I", 1 << 10))                    # GF_BALL_IN_PLAY: a shot played on this hole
            st.write(r + 0x14, struct.pack("<h", 0))
            st.write(r + 0x18, b"\x00\x00")                                  # kind 0, kind flags 0 (no drinks / restrooms)
            st.write(r + 0x1d, b"\x0b")
            st.write(r + 0x20, bytes([0, HOLE, 1]))                           # no swing, hole, 1 stroke
            st.write(r + 0x84, b"\x01")
            st.write(r + 0x9e, struct.pack("<h", wait))
            st.write(r + 0xa2, struct.pack("<hhhhh", partner, 100, 0, 0, 0))   # partner, mood, not hungry / thirsty / tired
            st.write(r + 0xbe, struct.pack("<h", 1))
            st.write(r + 0xd4, struct.pack("<ii", *ball))
            st.write(r + 0xdc, struct.pack("<i", 0))
            st.write(r + 0xe4, struct.pack("<i", 0))
        golfer(gp, gg, pball, pball, -30000)
        golfer(gg, gp, start, gball, 0)
        date = struct.unpack("<i", st.read(o["g_date"], 4))[0]
        pos, swing = [], None
        for f in range(frames):
            st.write(o["g_date"], struct.pack("<i", date + f))
            st.call("updateGolfers", [0])
            pos.append(struct.unpack("<ii", st.read(G + gg * 0x100, 8)))
            if swing is None and st.read(G + gg * 0x100 + 0x20, 1)[0] != 0:   # +0x20 swing step: G's shot began
                swing = f
        types = st.read(T, 2500)
        holes = [st.read(G + g * 0x100 + 0x21, 1)[0] for g in (gp, gg)]
        pnow = struct.unpack("<ii", st.read(G + gp * 0x100 + 0xd4, 8))
    off = [f for f, (x, y) in enumerate(pos)
           if not (0 <= x >> 10 < 50 and 0 <= y >> 10 < 50) or types[(x >> 10) * 50 + (y >> 10)] == OFF_LAND]
    return dict(off=off, pos=pos, holes=holes, pball=pball, gball=gball, pnow=pnow, btile=(bx, by), swing=swing)


def _spot(lib):
    """the tile G ends on with nothing cleared, as an offset from P's ball tile (the original's spot S)"""
    r = _run(lib, 1)
    x, y = r["pos"][-1]
    return r, ((x >> 10) - r["btile"][0], (y >> 10) - r["btile"][1])


def test_switch_registered_default_on(portlib):
    d = portlib.defects()
    assert SWITCH in d and d[SWITCH]["on"] == 1 and d[SWITCH]["ref"] == "model_defects#57"


def test_setting_reaches_the_partner_wait(portlib):
    r, s = _spot(portlib)
    print(f"no clearing: G ends at {r['pos'][-1]} = P's ball tile {r['btile']} + {s}; P's ball {r['pball']} -> {r['pnow']}")
    assert r["holes"] == [HOLE, HOLE]
    assert r["pnow"] == r["pball"], "P never plays during the run"
    assert max(abs(s[0]), abs(s[1])) == 1, "G walked from its ball to a tile next to P's ball (updateGolfers+0x15bc)"
    assert s != (0, 0)


def test_original_waits_off_the_land(portlib):
    _, s = _spot(portlib)
    r = _run(portlib, 1, clear_side=s)
    print(f"switch 1: {len(r['off'])} of {FRAMES} frames with G off the land; last {r['pos'][-1]}")
    assert r["holes"] == [HOLE, HOLE]
    assert len(r["off"]) > FRAMES // 4, "at 1 G waits on the cleared spot (the original: only water is tested)"


def test_fixed_waits_on_the_land(portlib):
    _, s = _spot(portlib)
    r = _run(portlib, 0, clear_side=s)
    x, y = r["pos"][-1]
    e = ((x >> 10) - r["btile"][0], (y >> 10) - r["btile"][1])
    print(f"switch 0: {len(r['off'])} of {FRAMES} frames off the land; last {r['pos'][-1]} = P's ball tile + {e} (original {s})")
    assert r["holes"] == [HOLE, HOLE]
    assert r["off"] == [], f"at 0 G never stands off the land (first frames {r['off'][:5]})"
    # it still waits beside P's ball: on the other side of the line, next to the ball
    assert max(abs(e[0]), abs(e[1])) == 1 and e != s, (e, s)


def test_switch_without_land_edge_changes_nothing(portlib):
    a = _run(portlib, 1)
    b = _run(portlib, 0)
    assert a["pos"] == b["pos"], "with the spot on the land the switch changes no position"


def test_fixed_no_free_spot_waits_at_own_ball(portlib):
    a = _run(portlib, 1, clear_side="all")
    b = _run(portlib, 0, clear_side="all")
    print(f"all cleared: switch 1 {len(a['off'])} frames off the land, last {a['pos'][-1]}; switch 0 {len(b['off'])}, last "
          f"{b['pos'][-1]}, own ball {b['gball']}")
    assert len(a["off"]) > FRAMES // 4
    assert b["off"] == [] and b["pos"][-1] == b["gball"], "at 0 with no spot on the land G waits at its own ball"


def test_turn_stands_behind_its_ball_on_the_land(portlib):
    a = _run(portlib, 1, turn=True)
    b = _run(portlib, 0, turn=True)
    pre = lambda r: [f for f in r["off"] if r["swing"] is None or f < r["swing"]]  # noqa: E731
    print(f"turn: switch 1 {len(pre(a))} frames off the land before the swing (frame {a['swing']}), last {a['pos'][-1]}; switch 0 "
          f"{len(pre(b))} (swing frame {b['swing']}), ball {b['gball']}")
    assert len(pre(a)) > 0, "at 1 G stands behind its ball, off the land, before it plays"
    assert pre(b) == [], "at 0 G never stands off the land before it plays"
    assert b["swing"] is not None, "at 0 G still plays its shot"
