# Per-tile thought counters g_tileMoodUp / g_tileMoodDown (P37C, 2026-12-09)

Static reading of `original/golf_clean.exe` (image base 0x00400000, capstone over .text; every instruction that names
0x005a6378 or 0x0056c7e4 as an immediate or a displacement, `log/semantics/B/scanref.py`), with the port's transcriptions
(`port/src/sim/events_think.inc`, `tick_frame.inc`, `tick_golfers.inc`, `terrain.cpp`, `routing.cpp`) as a reading aid.
No game boot. Tile index everywhere below is `x * 50 + y` with x, y the tile (world unit >> 10), the g_tileFlags order.

| global | address | size | model type |
|---|---|---|---|
| g_tileMoodUp | 0x005a6378 | 0x9c4 | uint8_t [50][50] |
| g_tileMoodDown | 0x0056c7e4 | 0x9c4 | uint8_t [50][50] |
| g_ballStopCount | 0x0053ea24 | 0x9c4 | uint8_t [50][50] (read with them, section 5) |

## 1. What they hold

**g_tileMoodDown counts the thoughts that lowered a golfer's mood while that golfer stood on the tile; g_tileMoodUp counts
the thoughts that raised it.** One count per thought, whatever its size (a -3 thought counts 1, as a -1 thought does).

The only writer of either grid in play is emitGolferThought 0x00467a00:
- ebx is the thought's final mood change: the same register is added to the golfer's mood word +0xa4
  (`add word ptr [ebp + 0x57955c], bx` 0x0046868c; g_golfers 0x005794b8, record stride 0x100, ebp = golfer << 8) and to the
  hole record's mood sum +0x158 of the golfer's hole (`add word ptr [ecx*8 + 0x575c08], bx` 0x004686c1; g_holes 0x00575ab0,
  stride 0x208, ecx = 65 * golfer +0x21).
- ebx > 0 (`jle 0x468811` at 0x004687e3): byte [g_tileMoodUp + (golfer +0x00 >> 10) * 50 + (golfer +0x04 >> 10)] += 1
  (0x004687e5..0x0046880d: loads [ebp + 0x5794b8] / [ebp + 0x5794bc], `sar 0xa` both, `lea` x * 25 * 2 + y, `inc cl`).
- ebx < 0 (`jge 0x46883d` at 0x00468811): the same index into g_tileMoodDown += 1 (0x00468813..0x0046883b).
- ebx = 0: neither.
- The increments are `inc cl` on a byte with no limit test: 255 wraps to 0 in the original (model_defects D26). The port's
  play switch `emitGolferThought.tileMoodWrap` (re/port/play_profile.tsv, value 0 in the play profile) saturates at 255 instead
  (events_think.inc, the `SG_DEFECT(g_defect_tile_mood_wrap)` branch).
- Thought kind 0x32 still counts: the `cmp [esp + 0x128], 0x32` that returns early sits after the counters (0x0046883d).

How ebx is formed (port transcription events_think.inc, from `int delta = 0` on): a per-kind starting value from the thought
switch (examples: kind 2 / 3 the bad-lie reaction -1 / -2, kind 4 -2, kind 9 -3, kind 0x18 the growth complaint -2, kind
0x1c the admiring remark +1); while [unk_00543cf4] != 2, a -1 of a golfer whose kind byte +0x18 is 0 becomes 0 unless the
same kind is among its recent thoughts (bytes +0x71.., 2 / 4 / 9 of them for g_difficulty 0x00822c88 = 0 / 1..2 / 3) or its word
+0x8a has bit 0x8000 (mode 1 makes it 0 always); a change still negative is then halved as (d - 1) / 2 (C division: -1 stays
-1, -2 becomes -1, -3 becomes -2) for every golfer whose class bits (+0x18 & 0xe0) are not 0x40. So a mild complaint that a
golfer has not repeated recently changes no mood and is not counted.

Position, not the ball: the index comes from golfer +0x00 / +0x04 (Golfer.x / Golfer.y, the golfer's own world position), never
from the ball (+0xd4 / +0xd8). Consequences read from the callers:
- Thoughts emitted by prepareShot (the difficulty complaint kind 4, the growth complaint 0x18, the admiring remark 0x1c) are
  counted on the tile the golfer stands on while it plans its next shot, which is its ball's tile.
- The bad-lie reaction (kinds 2 / 3, arg = the ball tile's type) is emitted by updateGolfers in its ball-at-rest branch
  (updateGolfers+0x4cf7 / +0x4d94 in the port's transcription, 0x0042d6c4.. in the semantics note), which also writes
  g_ballStopCount at the ball's tile (0x0042d593..0x0042d5a0) but does not move the golfer: the reaction is counted on the tile
  the golfer hit from.
- Walking, waiting, thirst / hunger, scenery and building thoughts are counted where the golfer stands at that moment.

## 2. Readers

| reader | where | what it does |
|---|---|---|
| mainLoop, year end | 0x00418247..0x004182a4, gated by `g_date & 0x80001fff == 0` (g_date 0x00834170, 0x0041822b..0x00418241) | every byte b -= b >> 3 in both grids and in g_ballStopCount (`shr dl, 3; sub cl, dl` 0x0041825f / 0x00418274 / 0x00418289) |
| spreadAllShade 0x004616f0 | 0x00461746..0x004617cd | for each tile with up != 0: spreadShade(x, y, up * 20000 / total) (`lea` x5 four times, `shl 5`, `idiv ebx` 0x00461769..0x00461779); down != 0: spreadShade(x, y, down * -40000 / total) (0x00461791..0x004617ac); total = sum of g_ballStopCount (0x004616f6..0x00461713), nothing spread when total < 10 (0x00461721 / 0x00461732), capped at 0x6d6 (0x00461738..0x00461740). It first zeroes g_tileShadeB 0x0082376c and g_tileShadeA 0x00822da0 (0x00461715..0x00461730) |
| showRoutingMapScreen 0x00456c00 | `call 0x4616f0` at 0x00456ce1 when [g_ui_4d20dc] == 1 (0x00456cd8) | the routing map's aura view (mode 1) colours each tile from g_tileShadeA (red) and g_tileShadeB (green) (port routing.cpp, the mode 1 colour) |
| mainLoop tile pass, debug bars | 0x004123bd..0x0041246b | three bars per tile (g_ballStopCount, g_tileMoodUp x 2, g_tileMoodDown x 2 pixels high) only while g_flags bit 0x20 (SGB_GF_DBG_OVERLAY) is set (`test byte ptr [0x59e7b8], 0x20` 0x004123bd). That bit has no setter in the image (semantics_shots_state.md, g_flags table): dormant debug code |
| serializeCourse 0x0040afa0 | saveFieldIo(0x5a6378, 0x9c4) 0x0040b32a..0x0040b334, (0x56c7e4, 0x9c4) 0x0040b339..0x0040b343, then g_ballStopCount 0x0040b348..0x0040b352 | written to the .sve by saveGame and read back by loadGame (the mode word 0x0053e638 selects read / write); .sve body fields 66 / 67 / 68 (re/model/sve_fields.tsv) |

So in the original the counters reach the player only through the routing map's aura view (spread around each tile, scaled
by the course's ball-stop total). Nothing else reads them: no golfer decision, no rating, no money.

## 3. Cleared, decayed, saved

- Decay: x 7/8 (rounded toward the higher count: b - (b >> 3)) once a game year, at g_date % 0x2000 == 0 (section 2). A count
  below 8 never decays (7 >> 3 = 0): a tile keeps 1..7 until a new course.
- Cleared: only by generateRandomCourse (`rep stosd` 0x271 dwords from 0x5a6378 at 0x00470c00 and from 0x56c7e4 at
  0x00470c0c, with g_ballStopCount at 0x00470bf4). deserializeCourse 0x0040bbf0 (the course file loader, 57 fields) does not
  name them, and buildGolferBioText 0x004316e1 and loadInterfaceArt 0x00442269 clear g_ballStopCount only. The scan found no
  other instruction naming either grid. The port also zeroes them in generateFlatCourse (port-only, terrain_gen.cpp).
- Saved: yes, with the game (.sve, section 2). Not in a course file.

## 4. Tying a tile to a hole

The tile counters carry no hole: the write uses only the golfer's x / y (section 1). The golfer's hole (+0x21, 0x005794d9)
goes into the hole record at the same moment (mood sum +0x158 at 0x004686c1, the comment count +0xd8 at 0x004687ae when
ebx != 0), but not into the tile byte. A tile's count can therefore be tied to a hole only by the tile's position. The game's
own position-to-hole rule is nearestHole 0x00407357 (port course.cpp nearest_hole): the hole whose tee, cup or second fairway
target point (HolePoints +0x10 / +0x14, semantics_tiles_course.md section 5) is nearest.

## 5. The landing areas: what the game keeps

The game keeps no landing points of shots. What it keeps is where balls came to rest:
- g_ballStopCount 0x0053ea24: +1 below 0xff at the ball's tile when a golfer's ball stops (updateGolfers 0x0042d57d..0x0042d5a0:
  `cmp al, 0xff; jae` then `inc al`), skipped on a blocked tile (tileBlocked 0x0040bf60, call 0x0042d583). The tile is the ball's
  (golfer +0xd4 / +0xd8 >> 10 in the port's transcription). Every stroke of every golfer counts, putts included; no hole is stored.
  Same yearly decay (0x00418280..0x0041828e), same clears, saved as .sve field 68.
- Per hole only totals: +0x20 tee shots, +0x15c.. statistics (fairway hits +0x15e, greens in regulation +0x160), no positions.
- The golfer's current ball position (+0xd4 / +0xd8) and shot start (+0xc4 / +0xc8) live only for the shot in progress.
- g_holePoints 0x0059ae80: the hole's three fairway target points (100 / 150 / 200 yards from the cup), planned, not played.
So the nearest thing to "that hole's landing areas on rough" the data supports is: rough tiles (types 4 rough and 5 deep
rough) of that hole's area where balls came to rest, weighted by g_ballStopCount.

## 6. What P37C draws from this (port/src/sim/holeadvice.cpp, problem spots)

- The selected hole: the open hole nearest the view's centre (gCameraTileX / Y; the hole keys 4..9 and the routing map's hole
  jump put the camera on a hole's middle). The player's golfer's hole (+0x21) is not preferred: a save with the player's golfer
  out keeps g_panelMode at 3 while the camera looks at other holes.
- A tile belongs to the open hole (par byte != 0) whose course line is nearest: the line from the tee through the set fairway
  target points (g_holePoints, 200 / 150 / 100 yards) to the cup. This differs from nearestHole (section 4), which measures
  only to three points and also counts unbuilt holes (their tee and cup read 0, 0).
- Bad thoughts: the hole's tiles with g_tileMoodDown > 0, four strengths by count (1, 2..3, 4..7, 8 and more).
- Balls at rest in the rough: the hole's tiles of type 4 or 5 with g_ballStopCount > 0.
Nothing written; the GameState is read only (port/test/test_p37c_problem_spots.py).
