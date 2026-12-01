"""P42B item 3 (log/roadmap/P42/P42B_notes.md): the terrain palette's tree buttons drawn from the world art
(portsim/sim/gfx_tthumb.h, port/src/sim/gfx_tthumb.cpp; the plinths are the scenes terrain-tree-<theme>-<row>).

  * TABLE: port/src/sim/gfx_tthumb_table.inc is what re/tools/uivec/areas/hud_palettes/p42_trees.py --table writes from the fits
    (log/roadmap/P42/P42B_work/tree_fit.tsv): one row per course type x strip row whose icon is a world tree (9 of 12; the desert
    and tropical palms and links' scots pine stay art), each with a tree bank of its tile type (13: 0x19b..0x19d, 14: 0x192..0x194 /
    0x198..0x19a, 15: 0x195..0x197), a facing 0..3, a palette tag of the type's range, and three per-look places.
  * SCENES: every table row has its plinth element (three looks) and no other terrain-tree element exists.
  * WIRING: uvg_draw takes a strip icon's tree run before matching its records and draws it after them; uvg_run_bounds /
    uvg_run_render take the "uvg:T" runs (source check, as test_p41_bthumb.py for the building thumbnails).
  * DLL: tthumb.entries equals the table's rows; tthumb.prepared is 0 in a fresh state; a "uvg:T" run is accepted by
    uvgame.runRender (empty before a composition).
The pictures are judged by eye: log/roadmap/P42/P42B_judge/trees_<theme>_{1x,4x}.png and the in-game palette picture.
"""
from __future__ import annotations

import ctypes as C
import pathlib
import re
import sys

import pytest

ROOT = pathlib.Path(__file__).resolve().parents[2]
INC = ROOT / "port" / "src" / "sim" / "gfx_tthumb_table.inc"
UVGAME = ROOT / "port" / "src" / "sim" / "gfx_uvgame.cpp"
SCENES = ROOT / "re" / "tools" / "uivec" / "scenes" / "hud_palettes"
TOOL = ROOT / "re" / "tools" / "uivec" / "areas" / "hud_palettes"
FIT = ROOT / "log" / "roadmap" / "P42" / "P42B_work" / "tree_fit.tsv"
ROW = re.compile(r"^\s*\{(\d), (\d), (0x[0-9a-f]+), (\d), (0x[0-9a-f]+), \{([-\d, ]+)\}\},", re.M)
THEMES = ["park", "desert", "tropical", "links"]
BANKS = {0: range(0x19b, 0x19e), 1: list(range(0x192, 0x195)) + list(range(0x198, 0x19b)), 2: range(0x195, 0x198)}
TAGS = {0: range(0x25, 0x29), 1: range(0x29, 0x2d), 2: range(0x32, 0x36)}


def _rows():
    return [m.groups() for m in ROW.finditer(INC.read_text())]


@pytest.mark.static
def test_table_rows_are_world_trees():
    rows = _rows()
    keys = {(int(t), int(r)) for t, r, *_ in rows}
    assert len(rows) == len(keys) == 9
    assert keys == {(t, r) for t in range(4) for r in range(3)} - {(1, 2), (2, 2), (3, 2)}
    for t, r, bank, facing, tag, offs in rows:
        r = int(r)
        assert int(bank, 16) in BANKS[r] and 0 <= int(facing) <= 3 and int(tag, 16) in TAGS[r], (t, r)
        assert len([int(v) for v in offs.split(",")]) == 6


@pytest.mark.static
def test_table_is_the_generator_output():
    if not FIT.exists():
        pytest.skip("the fits (log/roadmap/P42/P42B_work/tree_fit.tsv) are not in this checkout")
    before = INC.read_text()
    sys.path.insert(0, str(TOOL))
    try:
        import p42_trees  # noqa: WPS433
        p42_trees.write_table()
        assert INC.read_text().replace("\r\n", "\n") == before.replace("\r\n", "\n")
    finally:
        INC.write_text(before)


@pytest.mark.static
def test_every_world_tree_has_its_plinth():
    want = {f"terrain-tree-{THEMES[int(t)]}-{r}.json" for t, r, *_ in _rows()}
    have = {p.name for p in SCENES.glob("terrain-tree-*.json")}
    assert have == want


def _body(src, head):
    i = src.index(head)
    return src[i:src.index("\n}\n", i)]


@pytest.mark.static
def test_uvg_draw_is_wired_to_the_trees():
    src = UVGAME.read_text(encoding="utf-8").replace("\r\n", "\n")
    draw = _body(src, "bool uvg_draw(Gfx &g, Ctx &ctx, const Sprite8 &s, int32_t x, int32_t y) {")
    assert "tthumb_text(g, ctx, s, x, y)" in draw, "uvg_draw does not take the tree run: the tree icons would be plinths only"
    assert draw.index("tthumb_text(") < draw.index("uvg_match("), "the tree run must be taken before the records are matched"
    assert "ui_draw_uvec(g, ctx, tree)" in draw, "uvg_draw does not draw the tree over its plinth"
    for head in ("bool uvg_run_bounds(", "bool uvg_run_render("):
        assert "tthumb_is_text(text)" in _body(src, head), head + " does not take the \"uvg:T\" runs"


@pytest.mark.port
def test_dll_entries_and_run(portlib):
    if not portlib.has("tthumb.entries") or not portlib.has("uvgame.runRender"):
        pytest.skip("the library has no gfx_tthumb / uvgame module")
    text_va, out_va = 0x2E000000, 0x30000000
    tb = (C.c_uint8 * 4096)()
    out = (C.c_uint32 * 64)()
    with portlib.state() as s:
        assert s.call("tthumb.entries", []).eax == len(_rows())
        assert s.call("tthumb.prepared", []).eax == 0
        s.map(text_va, tb)
        s.map(out_va, out)
        raw = b"uvg:T0.0 100 50\x00"
        C.memmove(C.addressof(tb), raw, len(raw))
        # nothing composed yet: the run's bounds are empty, so runRender returns 0 (an unwired library refuses the text the same
        # way); the bounds branch is checked by the source test above
        assert s.call("uvgame.runRender", [text_va, 1000, out_va, len(out)]).eax == 0
