"""P37E (re/roadmap/P37_HOLE_ADVISOR.md "P37E"): the course goals page (port/src/sim/holeadvice.cpp challenge_status /
challenge_lines, drawn by gfx_hud.cpp "p37.goals" while the app option --challenges and its O toggle are on).

On a fixed record (five open holes with awards, histograms on both sides of the band, an unjudged hole, three hole types
announced, a named course):
- the six goals' progress equals a Python reference: awards from the hole flags (bits 1 / 2), the hole types from g_holeNoticeMask
  bits 1..7, the band at Difficult and Impossible from HOLE_RATING.md section 3's formula with d = 2 and d = 3 on each hole's
  recorded plays (n >= 10 judged), sameness from the port's own analysis (holeAdvice.analyze, judged against rateCourseHoles by
  test_p37_hole_advice.py), the budget from each hole's spend +0x1f0 against the baseline the first page made;
- the record: the first page stores the spend baseline; a spend above the cap keeps goal 6 open, a cap step up meets it and marks
  it reached, a step down leaves "reached before"; another course name gets its own record, and the first one comes back with
  its cap and reached goals (the library's in-memory store; the app keeps them in settings.ini);
- the GameState is never written (byte-identical after every entry), the option is off in the library and the toggle starts off.
Round 2: U (challenges.resetSpend) restarts the spending count: the baseline becomes the spending now (record saved again), the
cap and the goals reached stay.
Negative control: the band judged at the current difficulty (Moderate) instead of Difficult and Impossible counts another number of
holes on this record (the test sees the rule).
"""
from __future__ import annotations

import ctypes as C
import struct

import pytest

from port.test.test_terrain import need_exe, new_state, objs
from port.test.test_terrain_gen import _fixed_image

pytestmark = pytest.mark.port

OUT_VA = 0x30000000
CAP = 4096
REC = 0x208
NAME = b"Test Links"

# hole: (par, flags, [(strokes, count)] in histogram column 7, spend +0x1f0)
HOLES = {
    1: (4, 0x3, [(4, 12)], 100),            # both awards, average par: passes everywhere
    2: (3, 0x1, [(5, 12)], 0),              # too hard at Difficult and Impossible
    3: (5, 0x0, [(5, 5)], 40),              # 5 plays: not judged
    4: (4, 0x0, [(3, 12)], 0),              # too easy
    5: (4, 0x2, [(5, 6), (6, 6)], 0),       # average 5.50: fine at Moderate, too hard at Impossible
}
TYPES_MASK = (1 << 1) | (1 << 2) | (1 << 5)


def _put(o, img, name, data, at=0):
    off = o[name][0]
    img[off + at:off + at + len(data)] = data


def _state(portlib):
    st = new_state(portlib).__enter__()
    img = bytearray(_fixed_image(portlib, difficulty=1))
    o = objs(portlib)
    _put(o, img, "g_holeNoticeMask", struct.pack("<I", TYPES_MASK))
    _put(o, img, "g_namePool", NAME + b"\0")
    _put(o, img, "g_namePoolOffset", struct.pack("<h", 0))
    _put(o, img, "g_namePoolLength", struct.pack("<h", len(NAME) + 1))
    for h in range(20):
        rec = bytearray(REC)
        if h in HOLES:
            par, flags, hist, spend = HOLES[h]
            rec[0] = par
            struct.pack_into("<4i", rec, 8, 10, 4 * h, 10, 4 * h)
            struct.pack_into("<2i", rec, 0x18, 20 + 3 * h, 4 * h + 1)
            struct.pack_into("<2i", rec, 0x20, 12, 4)
            for strokes, count in hist:
                struct.pack_into("<h", rec, 0x28 + 2 * (7 * 11 + strokes), count)
            struct.pack_into("<i", rec, 0x1f0, spend)
            struct.pack_into("<I", rec, 0x200, flags)
        _put(o, img, "g_holes", bytes(rec), REC * h)
    st.load_image(bytes(img))
    buf = st.map(OUT_VA, (C.c_int32 * CAP)())
    return st, buf


def band_ok(par, hist, d):
    n = sum(c for _, c in hist)
    s = sum(k * c for k, c in hist)
    if n < 10:
        return None
    hard = ((6 - d) * n) // 3 + par * n < s
    easy = s < par * n - ((3 - d) * n) // 6
    return not hard and not easy


def ref_band(ds):
    have = 0
    for h, (par, _, hist, _) in HOLES.items():
        ok = [band_ok(par, hist, d) for d in ds]
        have += all(x is True for x in ok)
    return have


def _status(st, buf):
    st.call("challenges.status", [OUT_VA])
    v = [struct.unpack("<i", struct.pack("<I", buf[i] & 0xFFFFFFFF))[0] for i in range(21)]
    return [tuple(v[3 * k:3 * k + 3]) for k in range(6)], v[18], v[19], v[20] & 0xFFFFFFFF


def _lines(st, buf):
    k = st.call("challenges.lines", [OUT_VA, 4 * CAP]).eax
    return bytes(C.string_at(C.addressof(buf), k)).decode("latin-1").splitlines()


def _record(st, buf):
    st.call("challenges.record", [OUT_VA])
    v = [struct.unpack("<i", struct.pack("<I", buf[i] & 0xFFFFFFFF))[0] for i in range(22)]
    return {"have": v[0], "cap": v[1], "reached": v[2] & 0xFFFFFFFF, "has_base": v[3], "base": v[4:22]}


def _sameness(st, buf, hole):
    st.call("holeAdvice.analyze", [hole, OUT_VA])
    return buf[25]


def _snap(st):
    return st.image()


@need_exe
def test_goals_equal_reference(portlib):
    st, buf = _state(portlib)
    try:
        st.call("challenges.reset", [])
        img0 = _snap(st)
        goals, open_, unjudged, mask = _status(st, buf)
        assert _snap(st) == img0
        n = len(HOLES)
        assert open_ == n and mask == TYPES_MASK
        best = sum(1 for p, f, *_ in HOLES.values() if f & 1)
        top = sum(1 for p, f, *_ in HOLES.values() if f & 2)
        assert goals[0] == (0, best, n) and goals[1] == (0, top, n)
        assert goals[2] == (0, 3, 7)
        band = ref_band((2, 3))
        assert goals[3] == (0, band, n) and band == 1, (goals[3], band)
        assert unjudged == sum(1 for p, f, hist, s in HOLES.values() if band_ok(p, hist, 2) is None)
        same = sum(1 for h in HOLES if _sameness(st, buf, h) == 0)
        assert goals[4] == (int(same == n), same, n), (goals[4], same)
        assert goals[5] == (0, 0, 0)   # no record yet: no hole counts as rebuilt
        lines = _lines(st, buf)
        assert lines[0].startswith("Course goals") and len(lines) == 8, lines
        assert f"Best 100 on every hole: {best} of {n}, open: " in lines[1]
        assert "missing: CHALLENGE, CREATIVE, STRATEGIC, CLASSIC" in lines[3], lines[3]
        assert "(1 not judged yet), off the band: 2, 4, 5" in lines[4], lines[4]
        assert "no hole rebuilt yet" in lines[6]
        assert _snap(st) == img0, "the goals page wrote the GameState"
    finally:
        st.call("challenges.reset", [])
        st.close()


@need_exe
def test_negative_control_band_at_current_difficulty(portlib):
    assert ref_band((1,)) != ref_band((2, 3))


@need_exe
def test_budget_record_cap_and_courses(portlib):
    st, buf = _state(portlib)
    o = objs(portlib)
    spend = lambda h: o["g_holes"][0] + REC * h + 0x1f0
    try:
        st.call("challenges.reset", [])
        _lines(st, buf)
        r = _record(st, buf)
        assert r["have"] == 1 and r["has_base"] == 1 and r["cap"] == 100 and r["reached"] == 0
        assert r["base"][:5] == [HOLES[h][3] for h in range(1, 6)]
        # rebuild holes 1 and 2: 50 and 150 spent since the baseline, the cap 100
        st.write(spend(1), struct.pack("<i", HOLES[1][3] + 50))
        st.write(spend(2), struct.pack("<i", 150))
        img0 = _snap(st)
        lines = _lines(st, buf)
        assert _snap(st) == img0
        assert "Budget cap 10,000 per rebuilt hole: 1 of 2 within, over: 2" in lines[6], lines[6]
        assert _status(st, buf)[0][5] == (0, 1, 2)
        st.call("challenges.capStep", [1])
        lines = _lines(st, buf)
        assert "Budget cap 15,000 per rebuilt hole: 2 of 2 within - done" in lines[6], lines[6]
        assert _record(st, buf)["reached"] == 1 << 5 and _record(st, buf)["cap"] == 150
        st.call("challenges.capStep", [-1])
        lines = _lines(st, buf)
        assert "over: 2 - reached before" in lines[6] and lines[-1].startswith("Reached: 1 of 6"), lines
        # another course: its own record (baseline now, nothing rebuilt)
        st.write(o["g_namePool"][0], b"Other\0")
        lines = _lines(st, buf)
        r2 = _record(st, buf)
        assert "no hole rebuilt yet" in lines[6] and r2["reached"] == 0 and r2["base"][0] == HOLES[1][3] + 50
        # back to the first: its cap and reached goals return
        st.write(o["g_namePool"][0], NAME + b"\0")
        _lines(st, buf)
        r = _record(st, buf)
        assert r["cap"] == 100 and r["reached"] == 1 << 5 and r["base"][0] == HOLES[1][3]
        # a course with no name of its own: keyed by its location and course slot, a record of its own
        st.write(o["g_namePoolOffset"][0], struct.pack("<h", -1))
        _lines(st, buf)
        assert _record(st, buf)["reached"] == 0
        st.write(o["g_namePoolOffset"][0], struct.pack("<h", 0))
        _lines(st, buf)
        assert _record(st, buf)["reached"] == 1 << 5
        # the cap stays within 50 .. 5000
        for _ in range(3):
            st.call("challenges.capStep", [-1])
        _lines(st, buf)
        assert _record(st, buf)["cap"] == 50
    finally:
        st.call("challenges.reset", [])
        st.close()


@need_exe
def test_reset_spending_count(portlib):
    """P43A round 2: U (challenges.resetSpend) makes each hole's spend now the baseline: the rebuilt count goes back to 0, the
    record is written again with the new baseline (the store's save; the library's store is in memory), the cap and the goals
    reached are kept, and the GameState is not written."""
    st, buf = _state(portlib)
    o = objs(portlib)
    spend = lambda h: o["g_holes"][0] + REC * h + 0x1f0
    try:
        st.call("challenges.reset", [])
        _lines(st, buf)
        st.write(spend(1), struct.pack("<i", HOLES[1][3] + 50))
        st.write(spend(2), struct.pack("<i", 150))
        st.call("challenges.capStep", [1])
        lines = _lines(st, buf)
        assert "2 of 2 within - done" in lines[6] and _status(st, buf)[0][5] == (1, 2, 2)
        assert "U: restart the spending count" in lines[-1]
        before = _record(st, buf)
        img0 = _snap(st)
        st.call("challenges.resetSpend", [])
        assert _record(st, buf)["base"] == before["base"]   # applied by the next page, not by the key itself
        lines = _lines(st, buf)
        assert _snap(st) == img0, "the reset wrote the GameState"
        r = _record(st, buf)
        assert r["base"][:2] == [HOLES[1][3] + 50, 150] and r["base"][2:5] == [HOLES[h][3] for h in range(3, 6)]
        assert r["cap"] == 150 and r["reached"] == before["reached"] == 1 << 5
        assert "no hole rebuilt yet - reached before" in lines[6], lines[6]
        assert _status(st, buf)[0][5] == (0, 0, 0)
        # spending after the reset counts from the new baseline
        st.write(spend(1), struct.pack("<i", HOLES[1][3] + 70))
        assert _status(st, buf)[0][5] == (1, 1, 1)
        # the stored record is the new one: another course and back loads it
        st.write(o["g_namePool"][0], b"Other\0")
        _lines(st, buf)
        st.write(o["g_namePool"][0], NAME + b"\0")
        _lines(st, buf)
        assert _record(st, buf)["base"][:2] == [HOLES[1][3] + 50, 150]
    finally:
        st.call("challenges.reset", [])
        st.close()


@need_exe
def test_library_default_off(portlib):
    with new_state(portlib) as st:
        prev = st.call("challenges.option", [0, 0]).eax
        assert prev & 1 == 0, "the library default is off (the app sets it)"
        assert prev & 2 == 0, "the toggle starts off: the page is hidden until O"
        st.call("challenges.option", [1, 1])
        assert st.call("challenges.option", [prev & 1, (prev >> 1) & 1]).eax == 3
        # P43A round 2: the overlay panel is off in the library (the bars, as before); the app sets it
        p = st.call("challenges.panel", [0]).eax
        assert p == 0
