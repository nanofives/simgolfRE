"""P41 feedback 1, item 8 (log/roadmap/P41/ITEM8_BRIEF.md, notes log/roadmap/P41/feedback1/item8_notes.md): the build palette's
building thumbnails drawn from the world art (portsim/sim/gfx_bthumb.h, port/src/sim/gfx_bthumb.cpp).

  * TABLE: port/src/sim/gfx_bthumb_table.inc is what log/roadmap/P41/feedback1/item8/gen_table.py writes from fit_all.tsv and
    parts.py: every course type x slot x level except the driving range (slot 4, kept as art), each with 1..6 parts, a positive
    scale, and the palette tag buildSceneSprites draws the object with (level 0: the case's tag; level 1: type + 0x90).
  * DLL: the library's bthumb.entries equals the table's entry count; bthumb.prepared is 0 in a fresh state (nothing composed
    before a theme-on draw).
  * WIRING (P42B item 7): 38518962 dropped the hook from gfx_uvgame.cpp and nothing failed, so the thumbnails silently went back
    to the art. Now: uvg_draw calls bthumb_draw before it matches any record, uvg_run_bounds / uvg_run_render take the "uvg:B"
    runs (source check), and the library renders a "uvg:B" run (uvgame.runRender returns its 75 x 100 cell, empty before a
    composition) where an unwired library refuses the text.
The in-game pictures (theme off LEFT, on RIGHT at 1334 x 750, 1920 x 1080, 4K) are judged by eye: log/roadmap/P41/feedback1/item8/.
"""
from __future__ import annotations

import ctypes as C
import pathlib
import re
import sys

import pytest

ROOT = pathlib.Path(__file__).resolve().parents[2]
ITEM8 = ROOT / "log" / "roadmap" / "P41" / "feedback1" / "item8"
INC = ROOT / "port" / "src" / "sim" / "gfx_bthumb_table.inc"
UVGAME = ROOT / "port" / "src" / "sim" / "gfx_uvgame.cpp"
ROW = re.compile(r"^\s*\{(\d), (\d), (\d), ([\d.]+)f, (-?[\d.]+)f, (-?[\d.]+)f, (0x[0-9a-f]+), (\d), \{(.*)\}\},", re.M)


def _rows():
    return [m.groups() for m in ROW.finditer(INC.read_text())]


@pytest.mark.static
def test_table_covers_every_slot_but_the_driving_range():
    rows = _rows()
    keys = {(int(t), int(s), int(v)) for t, s, v, *_ in rows}
    want = {(t, s, v) for t in range(4) for s in range(9) if s != 4 for v in (0, 1)}
    assert keys == want and len(rows) == len(want)
    tag0 = {0: 0xb1, 1: 0x10, 2: 0x0e, 3: 0x1c, 5: 0x17, 6: 0x1b, 7: 0x11, 8: 0x12}
    for t, s, v, scale, ox, oy, tag, n, parts in rows:
        s, v = int(s), int(v)
        assert 0.1 < float(scale) < 1.5
        assert 1 <= int(n) <= 6 and len(re.findall(r"\{0x", parts)) == int(n)
        want_tag = tag0[s] if (v == 0 or s == 0) else s + 6 + 0x90
        assert int(tag, 16) == want_tag, (t, s, v)


@pytest.mark.static
def test_table_is_the_generator_output():
    if not (ITEM8 / "fit_all.tsv").exists():
        pytest.skip("the fits (log/roadmap/P41/feedback1/item8/fit_all.tsv) are not in this checkout")
    before = INC.read_text()
    sys.path.insert(0, str(ITEM8))
    try:
        import gen_table  # noqa: WPS433
        gen_table.main()
        assert INC.read_text() == before
    finally:
        INC.write_text(before)


@pytest.mark.port
def test_dll_entries(portlib):
    if not portlib.has("bthumb.entries"):
        pytest.skip("the library has no gfx_bthumb module")
    with portlib.state() as s:
        assert s.call("bthumb.entries", []).eax == len(_rows())
        assert s.call("bthumb.prepared", []).eax == 0


def _body(src, head):
    """the body of the function whose definition starts with `head` (to the first line that is a lone closing brace)"""
    i = src.index(head)
    j = src.index("\n}\n", i)
    return src[i:j]


@pytest.mark.static
def test_uvg_draw_is_wired_to_the_thumbnails():
    src = UVGAME.read_text(encoding="utf-8").replace("\r\n", "\n")
    draw = _body(src, "bool uvg_draw(Gfx &g, Ctx &ctx, const Sprite8 &s, int32_t x, int32_t y) {")
    assert "bthumb_draw(g, ctx, s, x, y)" in draw, "uvg_draw does not call bthumb_draw: the building thumbnails would be art"
    assert draw.index("bthumb_draw(") < draw.index("uvg_match("), "bthumb_draw must run before the records are matched"
    for head in ("bool uvg_run_bounds(", "bool uvg_run_render("):
        assert "bthumb_is_text(text)" in _body(src, head), head + " does not take the \"uvg:B\" runs"


@pytest.mark.port
def test_dll_renders_a_thumbnail_run(portlib):
    if not portlib.has("bthumb.entries") or not portlib.has("uvgame.runRender"):
        pytest.skip("the library has no gfx_bthumb / uvgame module")
    text_va, out_va = 0x2E000000, 0x30000000
    tb = (C.c_uint8 * 4096)()
    out = (C.c_uint32 * (4 + 4 * 75 * 100))()
    with portlib.state() as s:
        s.map(text_va, tb)
        s.map(out_va, out)
        raw = b"uvg:B0.1.2 100 50\x00"
        C.memmove(C.addressof(tb), raw, len(raw))
        n = s.call("uvgame.runRender", [text_va, 1000, out_va, len(out)]).eax
        assert n == 4 + 4 * 75 * 100, "the library does not render a \"uvg:B\" run (uvg_run_bounds / uvg_run_render unwired)"
        w, h, x0, y0 = (C.c_int32 * 4).from_buffer(out)[:]
        assert (w, h, x0, y0) == (75, 100, 100, 50)
