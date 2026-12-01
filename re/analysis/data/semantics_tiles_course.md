# Tile, course and object semantics (static pass, 2026-12-01)

Static reading of `original/golf_clean.exe` (capstone on the anchored binary, image base 0x00400000) together with the port's
transcriptions (port/src/sim/tick_frame.inc, tick_golfers.inc, shots.cpp, events_think.inc) used as a reading aid only. No game
boot, no Frida, no build. Every claim cites the instruction it rests on. Game strings are cited by address; names of a word or
two (tile types, art files, landmarks) are given as the identification itself. Scratch tools: `log/semantics/B/sgdis.py`
(range disassembly, byte dump, string read), `scanref.py` (operand regex over .text), `types.py` (TileTypeAttr dump),
`flics.py` (sheet id -> art file from the port's loader manifests), `renames.py` (theme renames), `landmarks.py`
(landmarkName cases). Proposed tracker rows: `log/semantics/B/proposed.tsv`.

Verdicts: 13 uncertainty rows. Resolved 11: U-0200, U-0190, U-0201, U-0142, U-0205, U-0132, U-0155, U-0203, U-0212,
U-0120, U-0130. Partial 2: U-0204 (+0x27 is a class only, +0x2c bits 0x100 / 0x200 / 0x400 have no reader), U-0211 (cheap
pass only). Not determined 0. The STATUS line of each section is authoritative.

## 1. Tile flag word (U-0200)

### 1.1 Bit 0x0100: TF_SCENIC (scenic feature on the tile)

Meaning: the tile carries a scenic feature drawn as an extra sprite (a scenic tree species, scenic flowers, a dolphin / water
spray on water, a scenic bridge when TF_PATH is also set on water). It changes golfer thoughts and moods, not ball physics.

Setters:
- Scenic-tree tool (amenity tool 16, switch 0x0041f4dc..0x0041f4ed on [0x4c2854], byte table 0x421ac0 entry 16 -> case
  0x0041f4f4): tile type = 0x10 (0x0041f50d), flags `and bh, 0xe7` then `or bh, 0x41` = clear 0x1800, set 0x4100
  (0x0041f514 / 0x0041f51e), tile_variant = selected row item + 1 (0x0041f521 / 0x0041f523).
- Scenic-bridge tool (tool 19 -> case 0x0041f63a): only on type 0x11 (0x0041f64b); flags = (old & 0xe7f8) | 0x120 |
  (selected item [0x56a514] mod 8) (0x0041f654..0x0041f677).
- Terrain painting of type 0x10 when g_difficulty 0x822c88 == 0 (0x00420777..0x0042078e).
- generateRandomCourse: (8 - g_difficulty) random water tiles (0x0047182e..0x0047189d, ebx = 0x100 at 0x00471845, store
  0x0047188b); a second pass ORs bx at 0x00471452 on tiles of other types (types 0x15, 0x16, 4, 0x12 and one theme type
  excluded at 0x00471423..0x00471447).
Clearers: whole-word stamp (stampCourseTiles clears 0x1300, 0x0040e14d), the flowers draw block (0x0041299c), terrain
painting (`and bh, 0xd6` 0x00420608 clears 0x2900), placeHabitat (`and 0xde` high byte 0x00405e4c clears 0x2100), others in
`log/p1/c/ev_flags.md`.

Testers and what each does:
- Drawing: mainLoop 0x004129ac..0x004129bc skips to 0x0041311c without it; with it the tile gets the sceneryLabel text
  (0x00412a02) and a sprite chosen by TileTypeAttr +0x26 (collar class). Class 13 (trees): sheet 0xfc `Scenic\Scenic_Flowers`
  plus, on type 0x10, sheet 0x12e + (variant mod 8) (0x12f Plum .. 0x135 PeachTree) or 0xf9 `trees\WillowTree` for
  variant mod 8 == 0 (port P2_scenery, ML+0x35f6..ML+0x3672 = 0x00412bb6..0x00412c32); the same block clears 0x0800
  (0x00412c00). Class 17 (water): nothing when TF_PATH is set; else sheet 0x19f (Dolphin) or 0x1a0 (water spray) per theme,
  0x129 (Desert Water Rock) on course type 1. Sheet names: loader manifests, `flics.py`.
- canStep 0x00407400: a step onto a tile with 0x0120 set returns 0 (`and esi, 0x120` 0x0040745b, `jne 0x407493`).
- prepareShot, line walk: the last tile on the planned line with the bit stores its tile type in F+0x48 (0x0042480f..
  0x00424822). Sight probes: a probe tile with the bit or of type 0x13 (marsh) and not above the ball also sets it
  (0x00425614..0x0042562e). Effects of F+0x48 != 0: the difficulty complaints (thought 4, and 0x1f / 0x25 / 0x26 / 5) are
  skipped, and thought 0x1c (mood +1, comment strings 0x4e2f6c..0x4e2fd4: an admiring remark naming the tile type) is emitted
  when the lie's walk byte < 1. Ball flight, club, power and target are not read from it. **Answer to the shot-planning
  question: 0x0100 does not change the shot, only the golfer's thought and mood about it.**
- updateGolfers, ball at rest: the bad-lie reaction (thought 2 / 3, mood -1 / -2, react animation 0xd) is skipped on a
  scenic tile (0x0042d6c4..0x0042d6d5 and 0x0042d73f..0x0042d750; ball tile index at [esp+0x74]).
- updateGolfers, walking: a golfer on a type-0x11 tile with 0x20 and 0x100 emits thought 7 with arg = flags & 7
  (0x0042b2e7..0x0042b31c), i.e. the scenic-bridge thought.
- announceLandmark 0x0047230b tests 0x320 (path, scenic, bench) on candidate tiles.
STATUS: resolved

### 1.2 Bit 0x0800: TF_WEEDS (weeds / growth on the tile)

Meaning: a weed patch. It is set by negative golfer thoughts and spreads to neighbours, grows while TF_ANIMATING is set,
makes golfers complain, and employees remove it.

- Set with 0x4000 and frame 1: emitGolferThought, when the thought's mood delta < 0, a roll passes, holeQuadrants(...) == 0,
  the tile has neither 0x400 nor 0x800 and is not water (0x00468756..0x00468776, `or ah, 0x48` 0x0046876c). The random tile
  event in mainLoop (port P5_tileEvent, ML+0x80a2..ML+0x8258 = 0x00417662..0x00417818) marks a random free tile 0x4800 when
  neighbours already carry 0x800 (neighbour test 0x004176e9..0x004176fa) and the pattern passes (set 0x004177e9).
- Growth: mainLoop 0x00413dbb..0x00413e02: with 0x4000 and 0x800, the frame advances on a Random::range(8) == 0 roll, and
  0x4000 is cleared once the frame passes 0x18 (0x00413e02); 0x0800 stays.
- Drawing: with 0x800 the tile gets sheet 0x184 `flowers\crabgrass` when the tile type's walk byte <= 0, else sheet 0x190
  (dandelion_01 / DryGrass / OilSlick per theme) (0x00413fc2..0x0041402a). In the flowers block 0x800 selects sprite type 0xbb
  instead of 0x2d + variant mod 5 (ML+0x30b6..ML+0x30d9).
- Golfer reaction: prepareShot emits thought 0x18 (mood -2, comment string 0x4e3628: a complaint about something growing)
  when the ball tile has 0x800 without 0x4000 (port shots.cpp line 911); updateGolfers picks thought code 0x14 over 0xb on a
  0x800 tile (tick_golfers.inc 308..309).
- Removal: updateWalkers scans tiles around an employee's post for 0x800 (0x00402dee..0x00402dff), counts the frame down
  (0x00403481..0x00403494) and clears 0x4800 at frame <= 1 (`and ah, 0xb7` 0x00403496). mainLoop clears it when g_flags bit
  0x4000000 is set (0x00413f6b) and in the scenic-tree draw (0x00412c00); terrain painting clears it (0x00420608).
STATUS: resolved

### 1.3 Bit 0x2000: TF_PLACE_LABEL (generated place-name label)

Meaning: the tile carries a generated place-name label for the feature it belongs to (a grove, hollow, lake or marsh).

- Only setter: generateRandomCourse, while it paints a feature blob of type bl, on the tile where the blob's tile counter
  reaches 0x30 (0x00470d07..0x00470d19).
- Tester: mainLoop 0x0041246b..0x00412480 (port P2_label): builds a label from the tile type: types 13..15 a word + suffix
  0x4c69b4 (Grove), type 12 a word + 0x4c69bc (Hollow), type 17 prefix 0x4c69d0 (Lake) + a word, type 18 a word + 0x4c69c4
  (Marsh); type 16 and others no label. Drawn on one tile in eight by a date pattern, only with preferences bit 1 clear,
  zoom > 2, panel mode != 3.
- Clearers: terrain painting 0x00420608, placeHabitat 0x00405e4c, whole-word wipes.
STATUS: resolved

### 1.4 Complete tile flag table (uint16 at 0x53caf0, x * 50 + y)

| bits | proposed name | meaning (evidence) |
|---|---|---|
| 0x001f | TF_FIELD_MASK | tee / cup tiles: hole number (0x0040a0be, 0x0040a055); object origin tile: kind + 1 (0x0040e2d2); scenic-bridge water tile: bridge art style 0..7 = the selected amenity-row item mod 8 (0x0041f654..0x0041f671), drawn as sheet 0x226 + style (`Bridges\SCENICgen03..10`), passed as thought-7 argument (0x0042b30e). Correction: model_c's "0..7 phase" is this style index |
| 0x0020 | TF_PATH | path (0x0040a463); Terrain::layPath on (0x00449779) |
| 0x0040 | TF_FLOOD_REACHED | reached by the flood from the clubhouse (floodMark 0x0042f14a; rebuildTileCoverage 0x0042f363) |
| 0x0080 | TF_CUP | cup tile with the hole number (0x0040a047 / 0x0040a055) |
| 0x0100 | TF_SCENIC | section 1.1 |
| 0x0200 | TF_BENCH | bench (0x0040a3a5); bench tool sets 0x220 (0x0041f763) |
| 0x0400 | TF_COVERED | inside a placed object's footprint (0x0040e3af) |
| 0x0800 | TF_WEEDS | section 1.2 |
| 0x1000 | TF_FLOWERS | flower bed (0x0040a494; flower tool `or ah, 0x50` 0x0041f823) |
| 0x2000 | TF_PLACE_LABEL | section 1.3 |
| 0x4000 | TF_ANIMATING | one-shot tile animation running, frame in 0x578804 |
| 0x8000 | TF_PERMANENT | not demolishable (0x0040a51a) |

## 2. Tile types (U-0190)

Type 0x11 is **water** and type 1 is **green**: record 17 / record 1 of the file attribute table 0x004c1a40 (names at
0x004c1a40 + 0x30 k). The landing animation that starts at 0x0042d0ca (`cmp eax, 0x11` after typeAtPos) is the splash: sheet
0xf8 is `Scenic\splash` (loadInterfaceArt+0xfcf, string 0x4cf87c), drawn while g_landingAnimFrame 0x4c2e28 counts
(0x004159e5). g_probeType1Strokes is set when the tile is a green (`cmp ..., 1` 0x0041388c).

Full table (attribute bytes from `types.py`; palette slot from table 0x4c2d28, section 9; theme renames by loadWorldAssets
0x00440f9a.. from `renames.py`, course type 0 park, 1 desert, 2 tropical, 3 links):

| type | file name | proposed enum | bounce +0x20 | roll +0x21 | walk +0x22 | cost +0x23 | removal +0x24 | path +0x25 | collar +0x26 | class +0x27 | palette slot | theme renames |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 0 | tees | TILE_TEE | 4 | 3 | 0 | 5 | 0 | 2 | 0 | 0 | 0 | |
| 1 | green | TILE_GREEN | 3 | 3 | -1 | 10 | 0 | 1 | 1 | 1 | 1 | |
| 2 | fairway | TILE_FAIRWAY | 4 | 3 | 0 | 3 | 0 | 1 | 2 | 2 | 8 | |
| 3 | firm fairway | TILE_FIRM_FAIRWAY | 5 | 4 | 0 | 3 | 0 | 1 | 2 | 15 | 9 | |
| 4 | rough | TILE_ROUGH | 2 | 2 | 1 | 1 | 0 | 2 | 4 | 3 | 3 | desert: desert |
| 5 | deep rough | TILE_DEEP_ROUGH | 1 | 2 | 2 | 2 | 0 | 3 | 4 | 17 | 10 | desert: rough |
| 6 | mound | TILE_MOUND | 2 | 2 | 2 | 4 | 0 | 3 | 4 | 4 | none | |
| 7 | sand trap | TILE_SAND | 1 | 1 | 3 | 6 | 0 | 4 | 7 | 5 | 2 | |
| 8 | waste bunker | TILE_WASTE_BUNKER | 2 | 2 | 2 | 4 | 0 | 3 | 8 | 5 | 11 | |
| 9 | pot bunker | TILE_POT_BUNKER | 1 | 1 | 5 | 8 | 0 | 5 | 7 | 5 | 4 | |
| 10 | ravine | TILE_RAVINE | 2 | 2 | 5 | 10 | 0 | 3 | 4 | 6 | 5 | park / tropical: stream; links: burn; desert: brush |
| 11 | brush | TILE_BRUSH | 1 | 1 | 3 | 4 | 0 | 3 | 4 | 6 | 12 | park / tropical: brush; links: gorse; desert: ravine |
| 12 | rocks | TILE_ROCKS | 5 | 1 | 3 | 4 | 5 | 4 | 4 | 9 | 13 | |
| 13 | tree | TILE_TREE | 2 | 2 | 4 | 10 | 5 | 4 | 13 | 7 | 7 | desert: joshua tree; tropical: tropical bush; links: maple tree |
| 14 | pine tree | TILE_PINE_TREE | 2 | 2 | 4 | 10 | 5 | 4 | 13 | 7 | 14 | desert: cactus; tropical: tropical tree; links: pine |
| 15 | palm tree | TILE_PALM_TREE | 2 | 2 | 4 | 10 | 5 | 4 | 13 | 6 | none (slot 7 covers collar 13) | desert / tropical: palm tree; links: scots pine |
| 16 | elm tree | TILE_ELM_TREE | 2 | 2 | 4 | 25 | 10 | 4 | 13 | 7 | none (slot 7) | scenic trees are this type + TF_SCENIC |
| 17 | water | TILE_WATER | 0 | 0 | 8 | 50 | 10 | 16 | 17 | 8 | 6 | |
| 18 | wetlands | TILE_WETLAND | 2 | 1 | 3 | 2 | 50 | 4 | 4 | 14 | 15 | desert: canyon (and +0x28 = 0, +0x2c patched, 0x00441150 / 0x00441157) |
| 19 | marsh | TILE_MARSH | 2 | 1 | 3 | 6 | 100 | 4 | 4 | 14 | none | |
| 20 | out of bounds | TILE_OUT_OF_BOUNDS | 2 | 2 | 8 | 10 | 0 | 12 | 18 | 6 | none | |
| 21 | building | TILE_HOME_SITE_LOT | 2 | 2 | 4 | 0 | 0 | 4 | 18 | 16 | none | footprint of a kind-5 Home Site (stampCourseTiles `setne` + 0x15: kind 5 -> 0x15, 0x0040e060..0x0040e06d) |
| 22 | building | TILE_BUILDING | 2 | 2 | 4 | 0 | 0 | 4 | 18 | 16 | none | footprint of every other placed-object kind |

Corrections to the header's enum: 10 is ravine in the file data (renamed stream only by the park / tropical themes), 21 is the
kind-5 lot and 22 every other building (model_c section 2 had them as one pair "(kind != 5) + 21" with the order reversed in
words: kind 5 gives 21). Desert also writes +0x22 of record 4 = 1 (0x00441142) and +0x26 of record 5 = 5 (0x00441149).
STATUS: resolved

## 3. TileTypeAttr fields (U-0204)

- **+0x20 bounce** (int8): restitution when the ball lands. trialShot loads it (0x00422cb0), raises it to 2 at a type edge
  (0x00422cb9..0x00422cc4) and to 4 on a TF_PATH tile in the inner part of the tile (0x00422cda..0x00422ce4), then
  vz = clamp(-0x40 - bounce * vz / 12, 0, 9999) (0x00422ce9.., port shots.cpp 414..420). The live ball in updateGolfers uses
  the same rule (0x0042ce3e..0x0042ce52). showInfoCursorPanel draws a vertical bar 6 * v pixels high at 0x1d2 (0x004335c5..
  0x004335e0). Water 0 (no bounce), rocks / firm fairway 5. Name `bounce`.
- **+0x21 roll** (int8): rolling friction shift. On the ground speed -= (speed >> fr) / 2 for fr < 5, fr = clamp(v - slope,
  0, 0x63) (trialShot 0x00422abc, updateGolfers 0x0042ca24; on a green the raw value, 0x0042ca7f..0x0042ca89); decaySum
  0x004223c0 uses the green's value (0x005783a1 = record 1 +0x21) to integrate a putt's roll. showInfoCursorPanel draws a
  horizontal bar 6 << v pixels long (0x0043366b..0x0043367e). Firm fairway 4, green / fairway / tee 3, water 0. Name `roll`.
- **+0x24 removal cost** (int8, x $100): terrain painting charges old.+0x24 + new.+0x23 through canAfford (0x0041ff9f..
  0x0041ffb8, call 0x00420047), and plays sound 0x18 when the old type's value is >= 0x32 (wetlands 50, marsh 100)
  (0x00420000..0x00420013). evalPlacementArea sums it over 5 tiles (0x0040dcc0..0x0040dd34); the first read is gated by
  collar == 0xd (0x0040dcb7), the gating of the other four was not re-read.
  Name `removal_cost`.
- **+0x27 class** (int8): an equivalence class. Equal-class neighbours select the tree-clump sprite size (mainLoop
  0x00414136..0x004141c1, sheets 0x19b..0x19d TropicalBrush_Sm..Lg); classes 7 (trees), 8 (water) and 14 (wetlands /
  marsh) in the 3 x 3 around a golfer select the hunger counter over the thirst counter (updateGolfers 0x00428f97 /
  0x00428fd4: thoughts 0xf / 0xe, strings 0x4e2e80 / 0x4e2e9c); class 0x10 = the two building types (prepareShot
  0x004256b2 object test, rebuildHeightfield 0x0042f8cc). Not one single meaning beyond "class". Name `terrain_class`.
- **+0x2c bits 0x100 / 0x200 / 0x400**: set on rocks (0x100), pine / palm (0x200), tree / elm (0x400). Every reader of
  +0x2c in the exe tests only 1, 2, 4, 6, 8 or 0xe (0x0040c057, 0x0040c32f, 0x0040c3df, 0x0042f81e, 0x0042f84f, 0x0042f8a5,
  0x0042f8c3, 0x0042fa5f, 0x0042fe33), and the table address is never passed to Terrain.dll (passCollarInfo gets +0x26
  values, setWall +0x28). No reader: their meaning is not established. Single measurement: a hardware read breakpoint on
  0x57837d over a full scenario run (if it never fires, they are dead data).
STATUS: partial (+0x20 / +0x21 / +0x24 resolved, +0x27 class only, +0x2c bits have no reader)

## 4. HoleRecord fields (U-0201)

- **+0x002 green_octant** (uint8, never read): octant 0..7 of angleFixed(cup - second tee) (0x0040eb01..0x0040eb3b: +0x18 -
  +0x10, +0x1c - +0x14, `sar 0x1c`, `+1 >> 1 & 7`). Dead store.
- **+0x024 full_shots** (int32): +1 per real (non-trial) non-putt shot that prepareShot plans on the hole (0x00425506 skips
  club 0xd, inc 0x0042552b..0x0042553a); mainLoop saves and restores it around a trial call (0x0041d37c / 0x0041d39d); decays
  x -= x / 8 (0x00417e13..0x00417e22); fun rating divides by (+0x24 / 2 + 4 + first_shots).
- **+0x1ec play_time** (int32): matchUpdate adds (g_date - golfer +0xc0) / 2 for the golfer's hole and stores g_date back
  into the golfer (0x0042776a..0x00427799, add 0x00427792); decays (0x00417e40). Time golfers spent on the hole.
- **+0x1f4 fee_income** (int32, x $100): matchUpdate adds g_greensFee [0x4c2850] to the cash 0x571fd4 and to this field in
  the same step (0x00427689..0x004276c0); holeMagazineEvent compares it with 200 and 400 (0x0042e478 / 0x0042e649).
- **+0x028 score_hist[8][11]** (int16): matchUpdate increments [hole][(golfer +0x19 & 0xf) * 11 + clamp(golfer +0x22,
  0, 9)] when a golfer finishes the hole (0x0042739e..0x004273ef): row = the golfer's preference bits, column = strokes on the
  hole. Rows 8..15 (bit 3 of +0x19) would write past the 8 rows; whether bit 3 is ever set at that point is not established.
- Extra, same function: flags +0x200 bit 0x1000 = cup more than one level above the tee (0x004139c0..0x00413a0f), 0x2000 =
  more than one level below (0x00413a77), 0x20 / 0x40 = hole axis bent beyond +10 / -10 degrees (0x71c71c6 of a 2^32 turn,
  0x00413b3e / 0x00413b4f).
STATUS: resolved

## 5. HolePoints (U-0142, 0x59ae80, 19 x 0x18)

A record is **three world points** (x, y in 1/1024 tile) at +0x00, +0x08, +0x10, not two points with a gap: mainLoop writes
point j at record h + 8 j (`lea eax, [edx + edi*2]; add edi, eax; shl edi, 3` 0x00413cfc..0x00413d0a, j = [esp+0x10]).
When hole h (g_holesPlusOne) is finished the record is set to -1 (0x00413b87 rep stosd 6) and point j = the cup plus a
polar offset of (4 + 2 j) tiles (0x19000 + 0xc800 j, divided by 25, 0x00413bf0..0x00413c03) toward the reference point,
tried over 25 passes of alternating side offsets; it is stored only when the hole length exceeds 150 + 50 j yards and the
tile (and the neighbours the sub-tile position faces) is fairway (type 2 tests 0x00413c63..0x00413cf6); the base direction is
angleFixed from the cup toward the reference point at 0x00413b68. So: fairway target
points 100 / 150 / 200 yards out from the cup. Readers use point 2 (+0x10 / +0x14): nearestHole (0x00407357), rateLot
(0x0042efc7), the routing map (0x00457494, 0x00458855); mainLoop projects all three (0x00413d66..0x00413d9b).
mood5.sve record 5 holding only +0x10 / +0x14 fits a hole whose 100 / 150-yard tries missed fairway.
STATUS: resolved

## 6. Placed-object kinds (U-0205, U-0132, U-0155)

The per-kind table is `{char name[16]; int8 size; int8 pad; int16 price}` starting at **0x004c26b0** (stride 0x14); code
addresses its size at 0x4c26c0 + 0x14 k and price at 0x4c26c2 + 0x14 k, so each name precedes its numbers. PlacedObject +0x00
= this kind index (stampCourseTiles stores the kind argument 0x0040e31b; amenity tool switch on [0x4c2854] 0x0041f4dc).
Evidence that names precede: kind 2's amenity row draws the flower sheets 0x1a3.. (gfx_hud.cpp amenities_panel), kind 4's row
the landmark sheets 0x168.., kind 16's row the scenic-tree sheets 0x12f.., kind 19 is the bridge (water test 0x0041f64b) and
its price word 0x4c283e is 100; kind 6 stamps green tiles (0x0040e0eb); kind 15 is the clubhouse (rebuildTileCoverage reads
its size 0x4c27ec at 0x0042f373; record 19 tee = stampCourseTiles(c, r, 0xf, 0x60) 0x0041f89d).

| kind | name (address) | size | price x $100 | notes |
|---|---|---|---|---|
| 0 | Pathway (0x4c26b0) | 1 | 1 | tool case 0x0041f551 (tile flag, no object) |
| 1 | Benches | 1 | 2 | tool case 0x0041f6df sets 0x220 |
| 2 | Flower Bed | 1 | 5 | tool case 0x0041f7f7 sets 0x1000; also stamps an object whose +0x08 = row item + 0x40 (0x0041f9da) |
| 3 | Ball Washer | 1 | 50 | |
| 4 | Landmark | 1 | 15 | +0x08 = landmark index (tool 0x0041f9fa; generator 0x00471782 = 14, 0x00471801 = 7 or 13); index < 0x10 admired, >= 0x10 (water tower, radio antenna, oil pump) disliked (prepareShot sight probe, port shots.cpp 856..861; updateGolfers `cmp [obj+8], 0x10` 0x00428ddc picks thought 0xb below, 0x14 at or above) |
| 5 | Home Site | 2 | 10 | tile type 21; +0x08 = celebrity index + 1, 0 = vacant (0x00417bca..0x00417bd3); +0x0c = lot rating, running average with rateLot, 2500 on reset (0x00417a31..0x00417a63) |
| 6 | Putting Green | 3 | 100 | stamps tile type 1 |
| 7 | Snack Bar | 2 | 150 | |
| 8 | Pro Shop | 2 | 200 | |
| 9 | Swim Club | 3 | 300 | |
| 10 | Driving Range | 5 | 250 | |
| 11 | Cart Garage | 2 | 400 | |
| 12 | Marina | 2 | 1000 | g_activeObjectLevel[12] scales rateLot (economy.cpp) |
| 13 | Resort Hotel | 4 | 2500 | |
| 14 | Airstrip | 6 | 5000 | |
| 15 | Clubhouse | 4 | 200 | flood source of TF_FLOOD_REACHED |
| 16 | Willow Tree | 1 | 25 | scenic-tree tool (tile type 16 + TF_SCENIC, no object) |
| 17 | TV Tower | 1 | 10 | tournament prep |
| 18 | TV Booth | 1 | 10 | tournament prep |
| 19 | Scenic Bridge | 1 | 100 | water tile + 0x120 + style (no object) |

- **+0x08 for kinds >= 6 except 5** is the building's level: a new object takes g_objectLevel[kind] (0x5a8c38) (0x0041fa62..
  0x0041fa6e), stampCourseTiles enlarges the footprint by that value (0x0040e02d..0x0040e037), and mainLoop rebuilds
  g_objectLevel[k] = max(+0x08 + 1) over all objects and g_activeObjectLevel[k] (0x543ca0) the same over objects with
  +0x07 bit 0x40, plus the kind bitmask 0x5a6370 (0x0040fc6e..0x0040fcd8; kinds < 6 and 5 skipped at 0x0040fc76 /
  0x0040fc7c). U-0132: kinds 6..19 are Putting Green .. Scenic Bridge above.
- **+0x07**: only bit 0x40 is ever written (store 0 0x0040e332; OR 0x40 at 0x0041f8b4, 0x0046d632, 0x00471630;
  rebuildTileCoverage) or tested (0x0040ddef, 0x00413441, 0x0040fcab). Bit 0x40 = connected to the clubhouse flood
  (a footprint tile has TF_FLOOD_REACHED); other bits are always 0. Name OBJ_CONNECTED.
- **+0x0c**: written only by stampCourseTiles (0) and the kind-5 lot update; 0 for every other kind.
- **U-0155**: g_awardLots 0x5a9cb0 counts kind-5 objects whose +0x08 != 0 (0x00418c1f..0x00418c33) = home sites with a
  resident. patronEvent also fills a kind-5 lot whose +0x08 == -1 with the golfer kind & 0x1f (0x0042727a..0x004272a3); no
  store of -1 into +0x08 was found among the absolute-displacement writers (0x0040e33f, 0x0041f9dd, 0x0041f9fa, 0x0041fa6e,
  0x004272a3, 0x00471782, 0x00471801) or the register-based one 0x00417bd3, so that branch's source is not established.
STATUS: resolved (U-0205, U-0132, U-0155; the -1 lot state noted as open)

## 7. VipResident record (U-0203)

+0x38 heading 0..7 ((v + Random::range(3) - 1) & 7, 0x00401ab0..0x00401ac8) and +0x39 walk steps (decrement 0x00401bd0..
0x00401bda) are already in the header (G1 merge). +0x00 is written 0 by spawnObject through the record pointer 0x0040121b
and never read; +0x04..+0x1f have no reference outside the save block (0x0040b2bd / 0x0040be23; scan of 0x56d1b8..0x56d1d7
finds only those three). They carry no game meaning.
STATUS: resolved (fields with no reader are dead)

## 8. Tile animation frame grid after a load (U-0212)

loadCourse 0x0040b840 calls buildGolferBioText (0x0040b919) before deserializeCourse (0x0040b951); buildGolferBioText zeroes
the whole grid (eax = 0 at 0x004315ea, rep stosd 0x271 dwords from 0x578804 at 0x00431604). deserializeCourse never touches
0x578804. So after a load every tile whose saved flag word has TF_ANIMATING restarts its animation at frame 0 (weeds regrow
from 0, a cup flag replays its pop), and a weed being removed by an employee restarts its count-down from 0 (the walker
`dec` then wraps to 0xff, 0x00403487, and `cmp dl, 1; ja` keeps it).
STATUS: resolved

## 9. Tile-type map 0x58dd34 and table 0x4c2d28 (U-0120)

0x4c2d28 is the **terrain palette**: 16 slots, slot -> tile type: 0 tees, 1 green, 7 sand, 4 rough, 9 pot bunker, 10 ravine,
17 water, 13 tree, 2 fairway, 3 firm fairway, 5 deep rough, 8 waste bunker, 11 brush, 12 rocks, 14 pine, 18 wetlands. mainLoop
builds the inverse 0x58dd34[type] = slot (-1 default, 0x0040f939..0x0040f974). The build preview (0x0041aa9e..0x0041ab05)
draws the palette icon g_surfaces59ca58 + 44 (slot + 20 * course type) for the selected type, slot 7 also for any type of
collar 0xd (trees). showRoutingMapScreen draws a marker on tiles whose type has no palette slot and is not out of bounds
(0x00456d1e..0x00456d2c): mound, palm, elm, marsh and the two building types.
STATUS: resolved

## 10. g_amenityUnlockMask 0x543cfc (U-0130)

Bit k = landmark k: art sheet 0x168 + k and landmarkName case k (jump table 0x4076ac). Sandbox mode stores 0x3fff (port
tick_menu.inc ML+0x11e6f / ML+0x64c), the career unlocks bits one at a time: patronEvent picks lm in 0..15 with the bit clear
and sets it (events_news.inc 166), announceLandmark sets bit (id - 0x168) for a story landmark. The amenity panel's landmark
row draws 0xe entries from 0x168 filtered by the mask.

| bit | landmark (short name address) | sheet |
|---|---|---|
| 0 | sundial (0x4c4c3c) | 0x168 Landmarks\Sundial |
| 1 | barn (0x4c4c20) | 0x169 Barn |
| 2 | Civil War cannon (0x4c4bec) | 0x16a civilwarCannon |
| 3 | stonehenge (0x4c4bc4) | 0x16b Stone Two |
| 4 | water mill (0x4c4ba0) | 0x16c wmillA |
| 5 | rock face (0x4c4b80) | 0x16d ParklandRock |
| 6 | Civil War statue (0x4c4b4c) | 0x16e civilwarStatue |
| 7 | lighthouse (0x4c4b20) | 0x16f LighthouseC |
| 8 | Buddha (0x4c4b04) | 0x170 Buddha |
| 9 | windmill (0x4c4ae8) | 0x171 Windmill |
| 10 | historic statue (0x4c4ad4) | 0x172 equestrian |
| 11 | Easter Island head (0x4c4aa0) | 0x173 Easter |
| 12 | pagoda (0x4c4a84) | 0x174 Pagoda |
| 13 | historic lighthouse (0x4c4a50) | 0x175 LighthouseB |
| 14 | oriental house (0x4c4a28) | 0x176 ChineseHouse |
| 15 | dinosaur tarpit (0x4c4a00) | 0x177 Tarpit |

Landmark indexes 16..18 (water tower, radio antenna, oil pump, 0x4c49dc / 0x4c49b0 / 0x4c498c) have no unlock bit; they are
the disliked kind-4 objects (+0x08 >= 0x10).
STATUS: resolved

## 11. Terrain.dll type-name slots (U-0211, cheap pass only)

The exe's names for the DLL slots the ctor leaves unnamed: 6 mound, 7 sand trap, 14 pine tree, 15 palm tree, 16 elm tree,
20 out of bounds, 21 / 22 building (exe table 0x004c1a40). For 10 / 13 / 18 / 19 the exe's per-theme renames (section 2)
are the exe side of the disagreement. The DLL's run-time TerrainTypeInfo table was not read (static only).
STATUS: partial
