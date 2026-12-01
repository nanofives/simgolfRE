# Semantics pass C: shot planning, game flags, events, panels, no-writer globals (2026-12-01)

Static pass over `original/golf_clean.exe` (image base 0x00400000). Nothing was booted, attached or built. Every
instruction address below was read in the disassembly (`log/semantics/C/all.dis`, built by `log/semantics/C/build_dis.py`
from the ranges of `re/functions_ghidra.tsv`; `log/semantics/C/w.py` for windows, strings and data searches). Where the
port's transcription (`port/src/sim/*.cpp|inc`) was used as a reading aid, the original instructions it cites were
re-read. Game text is paraphrased or quoted only for a few words, with the string address. Proposed tracker rows:
`log/semantics/C/proposed.tsv`.

Golfer record base used below: `g_golfers` = 0x005794b8, 0x100 bytes per golfer (so `[r + 0x5794c8]` = field +0x10,
`+0x5794d0` = +0x18, `+0x5794d1` = +0x19, `+0x5794da` = +0x22). Tile-type attribute records: 0x00578350, stride 0x30,
copied at start from file data 0x004c1a40; the signed byte +0x22 per type (from that data) is: tees 0, green -1, fairway 0,
firm fairway 0, rough 1, deep rough 2, mound 2, sand trap 3, waste bunker 2, pot bunker 5, ravine 5, brush 3, rocks 3,
trees 4, water 8, wetlands 3, marsh 3, out of bounds 8, buildings 4. Below, "clean lie" means a tile type whose +0x22 is
<= 0 (tees, green, fairway, firm fairway).

Summary: 35 items. 33 resolved, 2 partial (U-0160, U-0163, because several g_flags bits have no setter in the image and
their game meaning cannot come from a writer), 0 not determined.

---------------------------------------------------------------------------------------------------------------------

## Shots

### U-0128 g_playerShotStyle 0x0058f330: the five shot buttons

Meaning: the player's chosen shot shape. -1 = fade (left to right), 0 = straight, 1 = draw (right to left),
3 = high backspin, 4 = low punch. Value 2 is never stored.

Proposed name: `g_playerShotStyle`, values `SHOT_STYLE_FADE = -1`, `SHOT_STYLE_STRAIGHT = 0`, `SHOT_STYLE_DRAW = 1`,
`SHOT_STYLE_BACKSPIN = 3`, `SHOT_STYLE_PUNCH = 4`.

Evidence:
- clickGolferPanel switches on the hit index (`jmp [esi*4 + 0x4362b8]` 0x0043615b; ebx = 1 at 0x00436098, ebp = -1 at
  0x004360d7). Hits 4..8 land at 0x0043624c (store 0, 0x00436250), 0x0043625c (ebp = -1), 0x00436268 (ebx = 1,
  0x0043626b), 0x00436274 (3, 0x00436278), 0x00436284 (4, 0x00436288).
- drawGolferActionPanel's hover tip switches on hit - 1 (`jmp [eax*4 + 0x436ad0]` 0x00436941). Hit 4 -> 0x004369fd
  "Straight shot" (0x004c8334); hit 5 -> 0x00436a04 "Fade shot, L to R" (0x004c8320); hit 6 -> 0x00436a26 "Draw shot,
  R to L" (0x004c830c); hit 7 -> 0x00436a2d "High backspin shot" (0x004c82f8); hit 8 -> 0x00436a4f "Low punch shot"
  (0x004c82e8). Same hit index -> same value as the click.
- panelListSelect mode 3 (keys) stores the same set in item order 3..7: 0, -1, 1, 3, 4 (0x0040d8c3..0x0040d8f7).
- prepareShot: `setle` on style <= 1 (0x004241ed..0x00424205) keeps the style as the curve sign in frame slot +0xb30
  only for -1 / 0 / 1; +1 adds 0x15555554 (30 degrees of the 2^32 circle) to the aim angle (0x00424eec..0x00424f02),
  -1 subtracts it (0x0042512e..0x00425133), and the spin is divided by golfer skill bytes +0xf5 (draw, 0x0042500b) or
  +0xf6 (fade, 0x0042503d). Style 3 with club byte < 5 forces club 5 and speed = reach * 13 / 18 (0x00424b06..0x00424b38).
  Style 4 sets the vertical speed dword +0xe8 to clamp(speed / 12, 0, 0x100) (0x00425260 -> 0x0042530e..0x00425337),
  where the normal path stores speed / 8 + 0x200 (0x00424bac..0x00424bb4): a low trajectory.
- Buttons 5..7 (fade, draw, backspin) are drawn greyed when the ball's lie is not clean (drawGolferActionPanel, port
  gfx_hud.cpp b_action_panel); mainLoop resets the style to 0 with sound 0x18 when the lie's +0x22 byte is > 0
  (0x0041b424..0x0041b438). Button 8 (punch) and 4 (straight) are always available.

STATUS: resolved

### U-0129 g_tournamentPrep 0x005a47e0: the tournament-preparation check list

Meaning: the accepted-items mask of the pre-tournament popup. Bit 0 = install TV towers and booths, bit 1 = roll the
greens fast, bit 2 = deepen the rough, bits 3+i = accept the par change of the i-th listed hole. -1 = all items (set when
the tournament field is built and kept until the popup runs; buildTournamentPrep answers 0xfffff without asking in a
championship, flag 0x4000000). -2 = the popup is due. 0 after the results.

Proposed name: `g_tournamentPrep`, bits `TPREP_TV_TOWERS 0x1`, `TPREP_FAST_GREENS 0x2`, `TPREP_DEEP_ROUGH 0x4`,
`TPREP_PAR_CHANGE_SHIFT 3`.

Evidence:
- buildTournamentPrep builds the popup text: caption 0x004e3d54 (no leading space), then three option lines with a
  leading space: TV towers 0x004e3d20, fast greens 0x004e3cf4, rough depth 0x004e3cc0 (0x0046d20a..0x0046d2ab), then one
  "Change hole" line per hole whose par differs from its length class (0x004e3cb0..0x004e3c94, 0x0046d2f9..0x0046d43a).
- showPopup numbers option lines only (`cmp byte [edx], 0x20` 0x0046d95e; the first option's index is kept in [esp+0x1c],
  0x0046d988..0x0046d997) and builds `1 << (line - first_option)` (0x0046d99b..0x0046d9b2). So line order = bit order.
- The result is stored at 0x0046d4bf; each rejected par change (bit 3 + i clear, 0x0046d4cd..0x0046d4d9) has the par byte
  restored (`inc` 0x0046d4e5). Bit 0 gates the walk that stamps objects 0x11 / 0x12 near each hole marker (0x0046d517,
  stampCourseTiles 0x0046d61f): the TV structures.
- Bit 1: prepareShot's error width is 12 with the bit, else 20 (`and cl, 2; neg; sbb; and -8; add 0x14`
  0x00424bd1..0x00424bf0); err = rand(w/2) + w/2 + 4 (0x00424c7d..0x00424caa). For a putt (club 0xd) a random sideways
  break is applied when k * distance > err (k = 2 in a tournament; port shots.cpp, the putt block after the err
  computation), so fast greens make the break apply on shorter putts.
- Bit 2: in prepareShot's lie switch (`jmp [ecx*4 + 0x426634]` 0x00426245, byte index table 0x00426658 over tile type
  + 1) the case at 0x004263a0 serves tile types 4 (rough), 5 (deep rough), 8 (waste bunker), 21, 22; inside it, with the bit
  set, speed becomes speed + speed / 4 - rand(speed / 2) (0x00426433..0x00426470 -> 0x004264fc..0x00426500): an extra
  +-25 % distance scatter from the rough. Types 10 and 13..16 (ravine, trees) take the same scatter always (case
  0x00426440).
- Writers: -1 by loadGolfPro (0x0046d01a), -1 -> -2 by mainLoop (0x0041e12e..0x0041e13a), the popup result
  (0x0046d4bf), 0 by resetGolferState (0x0046d1e3); saved (serializeCourse 0x0040b410).

STATUS: resolved

### U-0148 shot simulation mode 0x005a9cc4

Meaning: how much randomness the shot model applies. 0 = a real shot (full randomness); 1 = a trial shot evaluated by
the target search (randomness reduced to a third); 2 = a deterministic probe (no wobble, no speed scatter, no deflection).

Proposed name: `g_shotSimMode`, values `SHOT_SIM_REAL 0`, `SHOT_SIM_TRIAL 1`, `SHOT_SIM_PROBE 2`.

Evidence:
- 2: mainLoop stores 2 (0x0041369b), calls prepareShot(0x9a, 0, -1, 0, 0) for the probe golfer slot 0x9a, whose position
  it set to a hole's tee (0x0041360c..0x0041366f), copies the resulting target 0x005a8828 / 0x005a8830 (>> 10) into the
  per-hole arrays 0x00542dfc / 0x00542e24, then stores 0 (0x004136e3). Runs only while g_flags bit 18 is clear
  (0x00413682). chooseShotTarget keeps 2 at its exit (`cmp ecx, 2; je` 0x004240c3..0x004240cc) and stops after the first
  pass (0x00423dcc).
- 1: chooseShotTarget stores ebx = 1 (0x004230b2) when the mode is 0 (0x0042308c), the golfer's flag +0x10 bit 0 is
  clear (0x00423090) and either the lie is clean (attribute +0x22 <= 0, 0x0042309e..0x004230a6) or the golfer kind byte
  +0x18 is 0 (0x004230a8..0x004230b0); it resets 0 at its exit (0x004240ce). Its trials run trialShot, which calls
  prepareShot (0x00422706), so the nested prepareShot sees mode 1.
- prepareShot: spin = wobble * 5 << 16 only for mode < 2 (0x00424cc8..0x00424cea), divided by 3 for mode 1
  (0x00424cf0..0x00424d0d); speed scatter kept whole for 0, pulled two thirds toward the base for 1, removed for 2 (port
  shots.cpp lines citing 0x00426542). trialShot: the in-flight object deflection is skipped for mode 2 (0x0042299f..0x004229af),
  the edge / inner-cell bounce changes apply only to mode 0 (0x00422ca2, 0x00422ed8).
- mainLoop also stores 0 at 0x0041d3c0 / 0x0041d574 (edx / edi zeroed just before).

STATUS: resolved

### U-0149 0x005a9ce4 / 0x005a9ce8: what chooseShotTarget leaves for prepareShot

Meaning: 0x005a9ce4 = 1 when no candidate target of the search had enough trial landings on a clean lie (a "no safe
landing" flag); 0x005a9ce8 = the aim variant of the chosen target (0 = the cell centre, 1 = the cell corner).

Proposed names: `g_shotNoSafeLanding` (int32 bool), `g_shotAimCorner` (int32 0/1).

Evidence:
- Both set at chooseShotTarget entry: 0x005a9ce4 = ebx = 1 (0x00423013; ebx = 1 at 0x00422fee), 0x005a9ce8 = 0
  (0x00423019).
- Per candidate (cell, variant, aim) the counter [esp+0x28] grows for each trial whose landing tile has +0x22 <= 0
  (0x004238d9..0x004238e3). When counter >= (g_difficulty + 4) * trials / 8 the flag is cleared (0x00423c21..0x00423c3f).
- The best candidate stores its variant (eax) into 0x005a9ce8 (0x00423c76) with the landing point into 0x005a8828 /
  0x005a8830 (0x00423c63, 0x00423c82); no candidate: 0x005a9ce8 = 0 (0x004240f1).
- prepareShot: 0x005a9ce8 == 0 aims at target tile * 1024 + 0x200 and clears golfer flag 0x10000000; == 1 aims at the
  tile corner and sets that flag (0x004243bb..0x0042440a; port shots.cpp 'qx0').
- prepareShot: flag 0x005a9ce4 set, the target tile not clean, the ball's lie clean, a real shot ([esp+0xb24] == 0) and
  golfer flag bit 0 clear -> emitGolferThought(g, 8, 0x14) (0x00425816..0x00425883). Thought kind 8 is the course-design
  complaint line 0x004e36f8 (buildGolferComment case table 0x0046c730 entry 7 -> 0x0046a754).

STATUS: resolved

### U-0150 0x0059b738 / 0x0059b73c

Meaning: 0x0059b738 = "a target search already ran this frame": a per-frame throttle that allows at most one
chooseShotTarget search per frame. 0x0059b73c = write-only zero.

Proposed names: `g_shotSearchDoneThisFrame`; `g_dead59b73c`.

Evidence: mainLoop stores 0 before updateGolfers (0x004175f7); chooseShotTarget stores ebx = 1 (0x00423009); updateGolfers
compares with esi (0) and skips the golfer's prepareShot when set (`cmp [0x59b738], esi; jne` 0x0042bfd7..0x0042bfdd),
else calls prepareShot(g, 0, -1, 0, 0) (0x0042bfe3..0x0042bff0); the port tags this skip kGwShotThrottle
(tick_golfers.inc). 0x0059b73c: the only reference is `mov [0x59b73c], ecx` with ecx = 0 (0x00428a04..0x00428a08); no
reader, no data pointer.

STATUS: resolved

### U-0165 g_shotFlags5a7140 0x005a7140

Meaning: the search's verdict on the shot, used to pick a golfer thought before a real shot. Bits 0..1: 1 = the surviving
candidates spread more than 75 units in distance to the hole (long or safe), 2 = they spread more than 30 degrees in
angle (left or right). Bit 2: the chosen target's trials ended much closer to the hole than the aim point (the slope
carries the ball).

Proposed name: `g_shotDilemma`; `SHOT_DILEMMA_LONG_OR_SAFE 1`, `SHOT_DILEMMA_LEFT_OR_RIGHT 2`, `SHOT_USES_SLOPE 0x4`.

Evidence:
- After the 4-trial pass: 0 (0x00424005), 1 when maxB - minB > 0x4b (0x0042400f..0x00424014), else 2 when maxAngle -
  minAngle > 0x15555555 (0x0042402a..0x00424031). B = tile distance from the candidate cell to the hole, angle = the
  candidate's probe angle relative to the hole direction (port shots.cpp prune loop).
- Bit 2: ORed when the best candidate's angle word has bit 0 (0x0042409d..0x004240a8); that bit is set for a trial whose
  aim-to-hole distance minus landing-to-hole distance is > 25 and is more than twice the landing distance (port shots.cpp
  'ang |= 1').
- prepareShot: bits 0..1 cleared for distance < 100 or a non-real shot (0x00425937..0x0042593e); then, with the word
  non-zero and shot kind word +0xac != 4: bits 0..1 non-zero -> thought ((~v) & 1) | 0x20 (0x00425958..0x00425967),
  i.e. v = 1 -> 0x20, v = 2 -> 0x21; only bit 2 and a clean lie -> thought 6 (0x00425974..0x00425991).
- buildGolferComment (table 0x0046c730, index kind - 1): kind 0x20 -> 0x0046a09e "go long or play it safe" (0x004e39d0);
  0x21 -> 0x0046a0da "left or right" (0x004e39ac); 6 -> 0x0046a790 "use the slope" (0x004e36d4).

STATUS: resolved

### U-0147 0x005a9cbc / 0x005a9cc0: 2x zoom view

Meaning: a 2x magnified view around the screen centre. 0x005a9cbc is the mode; 0x005a9cc0 is the per-frame copy that the
projection functions read. No instruction ever sets 0x005a9cbc to non-zero: the mode is dormant.

Proposed names: `g_zoom2x` (0x005a9cbc), `g_zoom2xFrame` (0x005a9cc0).

Evidence: worldToScreen with 0x005a9cc0 != 0 maps x -> 2x - 0x190, y -> 2y - 0x12c (0x0042ffa8..0x0042ffc7);
screenToTile applies the inverse (0x00430020..0x0043003a); playSoundAt doubles the same way about 0x190 (0x0040c572..
0x0040c58a); the port's transcription of mainLoop ML+0x9545 blits the centre 400 x 300 of the root surface over 800 x 600
while it is set. Stores: 0x005a9cbc only `mov [0x5a9cbc], ebp` after `cmp [0x5a9cbc], ebp; je` (0x0041c8e7..0x0041c8ef,
a clear); no indexed store into 0x005a9c80..0x005a9cff except 0x005a9cf0 table reads; no data-section pointer to it
(`w.py data` finds only instruction operands). 0x005a9cc0 = copy at 0x00419a14, 0 at 0x0041c0c7.

STATUS: resolved (constant zero in the stock game)

### U-0156 0x005a9cc8: current sprite cell

Meaning: the Surface (0x2c-byte object) last returned by cellAt, pushed as the image argument of the next draw call.

Proposed name: `g_curCell` (`SgSurfaceObj *`).

Evidence: cellAt 0x0043d6f0 returns `0x5aaa30 + 0x2c * (base[sheet] + row * cols[sheet] + col)` (g_cellPool) or the
fallback 0x0053ba48 (0x0043d6f4..0x0043d72a). 36 of the 88 stores take eax right after `call 0x43d6f0`; others store a
register copied from that result (0x0041152a call, 0x0041152f `mov ecx, eax`, 0x00411545 store). Readers push it as an
argument (0x0041220d..0x0041221d).

STATUS: resolved

### U-0189 g_soundVariationCycle 0x004c2fa4: which playSound parameter

Meaning: (v - 5) * 100 is the pitch offset argument (Snd::setPitch). The 36 table bytes are 0, 2, 4, 7, 5, 5, 9, 7, 7,
12, ... (semitone-like steps); so the cycle plays a pitch sequence of -500..+700 in setPitch units.

Proposed name: `g_soundPitchCycle` (int8[36]).

Evidence: playSoundAt pushes arg5 (ebx), then (v - 5) * 100 (0x0040c673..0x0040c687) as arg4, then pan / volume / id.
playSound: arg4 (`[esp+0x14]` after `push esi`, 0x004481c7) -> Snd::setPitch 0x00484f40 (0x004481ce); arg2 -> setVolume
0x00485140; arg3 -> setPan 0x004847f0; arg5 -> setDelay 0x004846b0. Snd::setPitch clamps to [-0x4b0, 0x4b0]
(re/names row). The other path of playSoundAt passes 300 - rand(600) in the same slot (0x0040c5d9..0x0040c604): a random
pitch.

STATUS: resolved

---------------------------------------------------------------------------------------------------------------------

## Game flags g_flags 0x0059e7b8 (U-0160, U-0161, U-0162, U-0163)

Method: every instruction that names 0x0059e7b8..0x0059e7bb, plus a register follow after each `mov r, [g_flags]`
(`log/semantics/C/flagbits.py` -> `flagbits.tsv`), then each site read by hand. The store list (54 direct stores, the save
read at deserializeCourse 0x0040be86 and loadGameBrowserScreen's stack-copy restores 0x0043c8ff / 0x0043caaa) is complete:
`w.py data 0x59e7b8` finds the value only as instruction operands, no data pointer. Bits marked "no setter" change only
through whole-word writes: the title menu (exactly 0x40000000, 0x00420e50), startNewCourse (0x4000000 / 0, 0x0046de04 /
0x0046de17), loadGame (keeps 0x4, clears 0x8, sets 0x40000000, 0x0040bae7..0x0040bb08) and the save file. Fixture saves
hold 0x41040000 or 0x41000000.

| bit | mask | proposed name | set | clear / toggle | tested | meaning (status) |
|---|---|---|---|---|---|---|
| 0 | 0x1 | SGB_GF_DRAWING_WORLD | drawWorldObjects 0x00430b24 | 0x00430e34 | slopeX 0x0040c3a8, slopeY 0x0040c2f8, heightBlend | drawWorldObjects is running (resolved, model_b) |
| 1 | 0x2 | SGB_GF_PLACING_BUILDING | frame head when g_buildPanelPick 0x0055e928 != 0 and bit 27 clear 0x0040fd40..0x0040fd54; clickBuildTool 0x00433e33 | frame head otherwise 0x0040fd69..0x0040fd70; panelListSelect 0x0040d89b; cancel 0x00433d56; 0x0041c9db, 0x0041cffd | mainLoop 0x00415ec2 and others | a building picked from the build panel is held for placement (resolved) |
| 2 | 0x4 | SGB_GF_PAUSED | - | key 'P' (code 0x50) xor 0x0041d020 | 19 sites, 0x00417601 | pause (resolved, model_b) |
| 3 | 0x8 | SGB_GF_DBG_DATE_STEP2 | none | loadGame 0x0040baef | 0x0041763b, 0x00414f8d, 0x00415067 | date advances by 2 per tick; no setter (partial: dormant) |
| 4 | 0x10 | SGB_GF_DBG_B4 | none | - | updateGolfers 0x0042bc3a | when set, a golfer reaching that branch is moved to (ebx, esi) and step word +0x14 zeroed (0x0042bc43..0x0042bc4f); no setter (partial: dormant) |
| 5 | 0x20 | SGB_GF_DBG_OVERLAY | none | - | drawWorldObjects 0x00430a82 (itoa of a value into g_textBuf), drawQueuedSprite 0x00462d73, prepareShot 0x00424171 (0x004c2fcc = g_msgState53df54 - 1), updateGolfers 0x0042917d | debug number overlay and debug shot golfer select; no setter (partial: dormant) |
| 6 | 0x40 | SGB_GF_DBG_B6 | none | - | openHole 0x0040e74f, updateMembership 0x00421c51, showCourseReport 0x0044fe78 | no setter (partial: dormant) |
| 7 | 0x80 | SGB_GF_DBG_B7 | none | - | drawWalkers 0x00403d41 (skips a label draw) | no setter (partial: dormant) |
| 8 | 0x100 | SGB_GF_PATH_FOR_WALKER | updateWalkers 0x004035b4 | 0x004035d6 | pathStep 0x0042e94f (term 0 / 0x5a) | pathStep 0x0042e7e0 is running for a walker record of 0x00585850 (resolved mechanically) |
| 9 | 0x200 | - | - | - | none | unused |
| 10 | 0x400 | SGB_GF_TREES_HIDDEN | - | key 'T' (code 0x54) xor 0x0041d02c | mainLoop 0x0041408c | when set mainLoop skips the per-tile block for tiles whose attribute +0x26 is 0xd (the four tree types) at zoom > 1 (0x0041406d..0x0041408f) (resolved) |
| 11 | 0x800 | SGB_GF_CLUBHOUSE_NEEDED | clearObjectFootprint when the removed object type is 0xf (0x0040e4cc..0x0040e4df); mainLoop after a course reset 0x0041ca8b | after stampCourseTiles(.., 0xf, 0x60) 0x0041f89d..0x0041f8be | 0x00419785 | the clubhouse (building 0xf, name 0x004c27dc) must be placed: the frame forces panel mode 1 and building 0xf (0x0041979a..0x004197aa) (resolved) |
| 12 | 0x1000 | SGB_GF_DBG_B12 | none | updateGolfers 0x0042b38e | pathStep 0x0042eb6a | no setter (partial: dormant) |
| 13 | 0x2000 | SGB_GF_PRO_MATCH_OFFERED | mainLoop 0x00410361 after startMessage of the pro challenge text (0x004c6ad0 / 0x004c6aa0) returns non-zero; showCourseReport 0x00452fb7 | clickGolferPanel hit 1 0x004361d6; customizeCharacter 0x0040f4a5 | clickGolferPanel hit 2 0x004361e7; drawGolferActionPanel 0x0043673b | a pro match is available; passed to customizeCharacter as its argument (U-0162, resolved) |
| 14 | 0x4000 | SGB_GF_START_ROUND | clickGolferPanel 0x004361da / 0x0043621f | customizeCharacter 0x0040f4a5 | frame head 0x0040fd08 | start the player's round next frame (resolved, model_b) |
| 15 | 0x8000 | SGB_GF_TUTORIAL | none | showTutorialText 0x00460d58; mainLoop 0x0041c13d | tickMessage 0x0040d72a; mainLoop 0x0041c0ef | tutorial running: a key shows the next page (showTutorialText 0x0041c147), Esc calls loadGame("Tutorial Save.sve" 0x004c60b0) and clears the bit (0x0041c0f4..0x0041c140); the message timer stops (partial: no setter in the image) |
| 16 | 0x10000 | - | - | - | none | unused |
| 17 | 0x20000 | SGB_GF_DBG_SLOW_FRAME | none | - | mainLoop 0x0041e668 / 0x0041e697; updateGolfers 0x0042ba19 | frame period 0xfa ms instead of 0xaf (`and 0x20000; neg; sbb; and 0x4b; add 0xaf`) (partial: dormant) |
| 18 | 0x40000 | SGB_GF_HOLE_PROBES_VALID | mainLoop 0x00413908 after the per-hole probe loop | rebuildHeightfield 0x0042f929 | 0x00413682 | the cached mode-2 probe landing points 0x00542dfc / 0x00542e24 are valid; terrain edits invalidate them (resolved) |
| 19 | 0x80000 | SGB_GF_PATH_TURNED | pathStep 0x0042ee1c | updateGolfers 0x0042b367 | updateGolfers 0x0042b45f | while set the golfer step word +0x14 is forced to 3 (0x0042b466) (partial: mechanical) |
| 20 | 0x100000 | SGB_GF_DBG_B20 | none | - | mainLoop 0x0040fe07 | no setter (partial: dormant) |
| 21 | 0x200000 | SGB_GF_TOURNAMENT | loadGolfPro 0x0046d009 | showTournamentResults 0x0045adf7; mainLoop 0x0041c8c3 | 31 sites | tournament in progress (resolved, model_b) |
| 22 | 0x400000 | SGB_GF_TOURNAMENT_READY | mainLoop 0x004181cb (sound 0x2f, purse 0); showCourseReport 0x00452fb7 | 0x004181fc, 0x0041c8c3, showCourseReport 0x00452d65 | clickGolferPanel hit 3 0x0043622d (returns 0x4a); mainLoop 0x0041661c (pro line "ready to play a tournament" 0x004c675c); drawGolferActionPanel 0x00436774 | a tournament invitation is open: the "Begin Tournament" button (tip 0x004c8344) is live (resolved) |
| 23 | 0x800000 | SGB_GF_AI_SHOT_SEARCH | chooseShotTarget entry 0x00422fdf | its exit 0x004240bd | prepareShot 0x004250a2 | the target search is running; the nested prepareShot skips one random draw (resolved) |
| 24 | 0x1000000 | SGB_GF_SANDBOX | title item "Sandbox Mode" 0x0042141b (cash 0x186a0, building level 0x11, amenities 0x3fff, difficulty 1); 0x00420b36 | - | canAfford 0x00406c48, frame head cash 0x0040fc57, seedCourseTable acres 250 0x0046f37c, 15 more | sandbox mode (rename of FREE_MONEY; resolved) |
| 25 | 0x2000000 | SGB_GF_DBG_EDIT_QUEUE | none | stepCourseEditQueue 0x00409d7c | mainLoop 0x0041c587; emitGolferThought 0x00467a31 | while set the frame runs stepCourseEditQueue and thoughts are muted; no setter (partial: dormant) |
| 26 | 0x4000000 | SGB_GF_CHAMPIONSHIP | title item "Play a Championship" 0x00421552 (course type -1); startNewCourse 0x0046de04 | 0x0040fb2e, 0x00420e15 | 18 sites, 5 as 0x4200000 | championship mode (U-0161, resolved) |
| 27 | 0x8000000 | SGB_GF_DBG_B27 | none | 0x0041c9db, 0x0041cffd, 0x00415bd1 | 0x0040fd4d, drawTerrainToolbar 0x00433ec0, drawBuildingPanel 0x004346c7, mainLoop 0x00419c28 | blocks bit 1 and draws an extra panel image; no setter (partial: dormant) |
| 28 | 0x10000000 | SGB_GF_STORY_FALLBACK | loadGolferRoster 0x00465ab4 | 0x004659fe | loadStoryStrings 0x00466c1b | theme has no text files (resolved, model_b) |
| 29 | 0x20000000 | SGB_GF_CASH_KEY_USED | key '+' (code 0x2b) with cash += 100 0x0041d049 | - | mainLoop 0x0041955b | the cash label gets a '*' (0x004c61dc) when set and not sandbox (0x00419554..0x00419562). Correction: model_b says never tested (resolved) |
| 30 | 0x40000000 | SGB_GF_SAVE_TAIL_A | title 0x00420e50, loadGame 0x0040baf9 | - | serializeCourse 0x0040b44c | (resolved, model_b) |
| 31 | 0x80000000 | - | - | - | none | unused |

### U-0161 bit 26 = championship

Title menu (mainLoop): labels F+0x1f4.. = "Continue Saved Game" 0x004c6c98, "Start New Game" 0x004c6c88, "Select A Theme"
0x004c6c78, "Play a Championship" 0x004c6c64, "Sandbox Mode" 0x004c6c54 (0x0040f779..0x0040f7b6, the last after four
pushes = F+0x204). The hover hit index is the label index (both read with the same index, port tick_menu.inc). Remap
`jmp [eax*4 + 0x421b04]` (0x0042134a): hit 0 -> 1, hit 1 -> 0, hit 2 -> 4, hit 3 -> 2, hit 4 -> 3, hit 5 -> -2.
Selection 2 (Play a Championship) stores course type 0xff and ORs 0x4000000 (0x00421541..0x00421557); selection 3 (Sandbox)
ORs 0x1000000 (0x00421407..0x0042142a). startNewCourse runs only when bit 26 is already set (0x0040fb14..0x0040fb25)
and pickAProScreen precedes it; it rewrites the word to exactly 0x4000000 and to 0 on cancel. STATUS: resolved.

### U-0162 bit 13 = pro match offered

customizeCharacter's argument (0x0040fcfd..0x0040fd14): non-zero makes the partner the challenger pro (its `.pro` file
read by loadThemeFile 0x0040f32a, record copied into golfer type 76; analysis note 0040f190). Set when the player accepts
the pro's challenge message (0x0041034e..0x00410368), cleared by golfer-panel hit 1 (Practice Round, tip 0x004c836c,
0x004361d6) and kept by hit 2 ("Play vs. a pro", tip 0x004c8364 + pro name, 0x004361e7..0x0043621f, which also needs
g_proChallenger 0x004c2e14 != -1). STATUS: resolved.

### U-0160 / U-0163 verdicts

U-0160: bit 10 resolved (trees hidden); bit 15 meaning established (tutorial) but no setter in the image; bits 3, 4, 5, 6,
7, 17, 20 have only whole-word writers: their mechanical effect is listed, their game meaning cannot come from a writer;
bits 9, 16, 31 unused. STATUS: partial. Single measurement that settles bit 15: the flags word of the save file the
tutorial starts from (the shipping media carries no "Tutorial Save.sve"; sve.py on it would show 0x8000).

U-0163: bits 1, 11, 18, 22, 23 resolved; 19 mechanical (golfer step capped while set); 12, 25, 27 no setter (dormant).
STATUS: partial.

---------------------------------------------------------------------------------------------------------------------

## Events and state

### U-0144 g_eventHistory 0x00568600 kinds

logTick 0x0040c6f0 stores (kind | arg) at the month slot. showHistographScreen decodes `kind = v & 0xe0`, arg = v & 0x1f
(0x00456402..0x00456409): kinds 0x20..0xa0 via byte table 0x00456a48 / jump table 0x00456a30 (0x00456434), 0xc0 by `je`
0x00456417, 0xe0..0x160 via 0x00456ae4 / 0x00456acc (0x004566d0). Source of each kind = the push before `call 0x40c6f0`.

| kind | proposed name | text (address) | caller |
|---|---|---|---|
| 0x20 | EVT_HOLE_OPENED | "Hole N opened" 0x004d294c | openHole 0x0040e779 |
| 0x40 | EVT_BUILT | building name (0x004c26b0 + arg * 0x14) + " built" 0x004d2944 | mainLoop 0x0041fa77 |
| 0x60 | EVT_MATCH_WON | "Won match vs." 0x004d2914 | matchUpdate 0x00428068 |
| 0x80 | EVT_HOLE_TOP100 | "Hole N rated top 100" 0x004d2934 | rateCourseHoles 0x0042e5f6 |
| 0xa0 | EVT_HOLE_TOP18 | "Hole N rated top 18" 0x004d2924 | rateCourseHoles 0x0042e72b |
| 0xc0 | EVT_BUYS_HOME | name + " buys a home" 0x004d2904 | mainLoop 0x00417bce, patronEvent 0x00427252 |
| 0xe0 | EVT_PRO_PLACED | pro name + " places N in tournament" 0x004d28f8 / 0x004d28e8 | showTournamentResults 0x0045aaa8 |
| 0x100 | EVT_JOINS_BOARD | name + " joins the board" 0x004d28d4 | patronEvent 0x00426798 |
| 0x120 | EVT_STORY_ENDING | "Happy Ending." 0x004d3330 | advanceStory 0x0046677c |
| 0x140 | EVT_LAND_BOUGHT | "Additional land purchased." 0x004d2894 | showBuyLandScreen 0x004593cc |
| 0x160 | EVT_LANDMARK_DONATED | donor + landmarkName(arg) 0x004d28b0, call 0x004074a0 | patronEvent 0x00426fe7 |

STATUS: resolved

### U-0166 g_preferences 0x005a5a00 bits

showPreferencesMenu: caption "Preferences..." 0x004c7c34 then, per pointer of 0x004c2ca8..0x004c2cbc, " " + text + "\n"
(0x00432573..0x004325e3); showPopup bit = 1 << option index (0x0046d99b..0x0046d9b2).

| bit | proposed name | option text (address) | tester |
|---|---|---|---|
| 0x01 | PREF_SHOW_NAMES | show golfer names (0x004c3690) | drawQueuedSprite 0x00462dff (golfer labels when set); key 'N' (0x4e) toggles 0x0041cc7f |
| 0x02 | PREF_SNAPSHOTS | snapshots of great shots (0x004c3670) | narrateShot 0x00409108 |
| 0x04 | PREF_FULL_COMMENTS | full explanation of comments (0x004c3648) | emitGolferThought 0x004697eb: startMessage of the comment only when set |
| 0x08 | PREF_NEW_MEMBER_MSG | message for new members (0x004c3624) | membershipReport 0x00406bd0 |
| 0x10 | PREF_SHOW_THOUGHTS | golfer thoughts on screen (0x004c3600) | mainLoop 0x00416d43 |
| 0x20 | PREF_ANIMALS | animals and habitats (0x004c35e0) | placeHabitat 0x00405ec0, drawWorldObjects 0x0043037f |

mainLoop 0x00412615 / 0x004129d8 draw a label when bit 0 is clear; what that label is was not traced. STATUS: resolved.

### U-0168 g_eventFlags567a1c bit 0

Meaning: a land-expansion offer is pending. patronEvent builds the "has decided to approve an expansion request" line
(0x004c7058) with the patron's return condition (fun rating over (g_difficulty + 2) * (g_landPurchaseCount + 3) * 50,
0x00426a8e..0x00426ab2), starts the message, plays sound 0x2f and ORs 1 (0x00426b90..0x00426b9a). mainLoop tests it
(0x0041e2a0), plays sound 0x38, asks "purchase additional land" (0x004c5d74, showPopup 0x0041e325) and on yes runs
showBuyLandScreen (0x0041e331), then clears the word (0x0041e366). Proposed: `g_eventFlags`, `EVF_LAND_OFFER 0x1`.
STATUS: resolved

### U-0152 g_difficulty 5 and 6

6 = "Continue Saved Game" was chosen (title hit 0 -> selection 1 -> 0x004215f7). mainLoop then calls loadThemes(difficulty
!= 6) (0x0040f9fc..0x0040fa0e) and, for 6, loadGameBrowserScreen(1, 0) (0x0040fb3d..0x0040fb49); the loaded save
overwrites g_difficulty (deserializeCourse 0x0040bd84). 5: writers are -1 (0x0040f8ab), 1 (0x00421439),
selectDifficultyScreen's result (-1..3 only, port commands_screens.inc), 6, startNewCourse's restore (0x0046dde9) and the
save. None stores 5, so the branch at 0x00421567 (5 -> showThemePackSelect) is unreachable from the title menu.
Proposed: `DIFFICULTY_CONTINUE_SAVED 6`; 5 dead. STATUS: resolved

### U-0151 0x0059b734

Meaning: "Exit the Game" was chosen in the System popup. Popup options (0x004c7cac + course title + 0x004c7c48): save,
load, save for championship (two lines), rename, preferences, cancel match/tournament, exit. Answer switch `jmp
[eax*4 + 0x432b80]` (0x00432936): answer 7 -> 0x00432af0 stores 1 and returns 0x1b (Esc) (0x00432af1..0x00432afb); answer 6
returns 0x6e. mainLoop takes the quit path when set (0x0041e6da -> 0x00420ac6) and clears it (0x00420ad1).
Proposed: `g_exitRequested`. STATUS: resolved

### U-0134 g_landPurchaseCount bit 7

Writers: `inc` after showBuyLandScreen returns non-zero (0x0041e33a), `and 0xffffff7f` (patronEvent 0x004269d2..0x004269df),
0 at a new game (buildGolferBioText 0x00431b7b), the save. Bit 7 becomes 1 only by the 128th increment. The buy screen
has 9 lots, but a lot with nothing for sale is still priced and buyable (port buyland.cpp, c3fr finding), so purchases are
not bounded by 9 and 128 is reachable. No instruction sets bit 7 as a flag. Readers mask it away (buildGolferName `and
0x7f` 0x00467780) or use the whole count (pairGolfersWithStory 0x0045ea55, showBuyLandScreen price bit `1 << count`
0x00458c78..0x00458c85). STATUS: resolved

### U-0119 g_golferStats +0x0c

Both writers count putts. Site 1 (0x0042bdb9..0x0042bdc8): the ball rests within distance 0x100 (a quarter tile) of the
cup (distance 0x0040acd0 against hole +0x18/+0x1c, 0x0042bd63..0x0042bd8e): strokes +0x22 + 1 (0x0042bd98), stat +0x0c + 1,
hole word +0x162 + 1 (0x0042bdd8), then the hole-out call 0x00427380. Site 2 (0x0042c034..0x0042c043): a simulated shot
taken from tile type 1 (green; L14 = tile type of the ball, port tick_golfers.inc), stat +0x0c + 1 and the same hole word
+0x162 + 1. Proposed: `GolferStats.putts`, hole record `+0x162 putts`. STATUS: resolved

### U-0154 tournament purse 0x00567b04

purse = ((score - 50) / 5 + 5) * (class + 1) * g_holesPlusOne * 2 (0x00452ef2..0x00452f32). score = ebx = [esp+0x10], the
course report's total printed as "N/100" (`__itoa` 0x00452d81, "/100" 0x004d2f88; it also picks the tournament tier
string by (score - 40) / 5 - 1, 0x00452e15..0x00452e36). class = [esp+0x18] = the course size class 0..3 from bucketValue
0x0044faf0 (5 / 9 / 17 / 18 holes, 0x0045107e..0x004510cb). Units: $1,000. The report prints the purse followed by ",000
first prize." (appendNumber 0x00452f44, 0x004d2e5c); a won tournament adds purse * 1000 / 100 to the cash word in $100
units (0x0045aac1..0x0045aaef). Proposed: `g_tournamentPurseK`. STATUS: resolved

### U-0159 acres byte (course record +0x1d, 0x00571ff5)

acres = (slot + 4) * 10; + 20 (+ 10 for slots 0..3) when the location byte +0x3f is 0, - the same when it is 2
(0x0046f331..0x0046f379); 250 in sandbox (bit 24, 0x0046f37c..0x0046f388). Location record (0x004c1e90, stride 0x82): +0x3e =
course type (Scotland 3, stories9 = 3), +0x3f = setting printed as inland 0x004e3f80 / coastal 0x004e3f8c / island
0x004e3f98 (courseActionMenu 0x0046fc5d..0x0046fc84), +0x40 = relief flat / rolling / hilly (0x004e3fa4 / 0x004e3fac /
0x004e3fb4, 0x0046fbe7..0x0046fc0b). So inland sites get more land, island sites less. Consumer: generateRandomCourse
takes r = the largest value <= 24 with 4 * r^2 <= 10 * acres (0x004720e8..0x00472104); with 250 acres r = 24. The code
is the formula; a career save would only add a witness value. Proposed names: `CourseRecord.acres`,
`F_Location.setting` (+0x3f), `F_Location.relief` (+0x40). STATUS: resolved

---------------------------------------------------------------------------------------------------------------------

## Panels

### U-0601 g_panelListMode 0x00567afc

Meaning: which bottom panel is open. 0 = build-course (terrain tools) panel, 1 = buildings panel, 2 = employees / people
panel, 3 = golfer action panel during the player's shot, 4 = golfer action panel, 5 = none.

Proposed: `g_panelMode`, `PANEL_COURSE 0 .. PANEL_NONE 5`.

Evidence: click dispatch for y > 0x1e0 (0x0041e461..0x0041e48c): 0 -> clickSlotPanel 0x00433040, 1 -> pickBuilding
0x00434140, 2 -> clickEmployeeView 0x00435680, 3 / 4 -> clickGolferPanel 0x00436060. Draw dispatch (port tick_frame.inc
ML+0xa1ba..ML+0xa37e, original 0x0041977a..0x0041993e): 0 showInfoCursorPanel, 1 drawBuildingPanel, 2 drawEmployeeViewPanel, 3 / 4
drawGolferActionPanel. Advisor lines by mode (0x0041665c..0x00416715): 0 hole / path / flower hints (0x004c6600..
0x004c664c), 1 building hints (0x004c6680..0x004c66d8), 2 the hire-employees line (0x004c6720). Writers: 3 by updateGolfers
together with g_playerGolfer = that golfer (0x0042bfa2..0x0042bfac); 2 by golfer-panel hit 9 (0x00436298); 4 by clickEmployeeView 0x00435702,
handleEmployeeAction 0x00436c21, mainLoop 0x0041f2bf; 1 by the build tools 0x00433d58 / 0x00433e03 / pickBuilding
0x00434219 and the clubhouse rule 0x0041979a; 0 by clickSlotPanel 0x00433170 and loadGame 0x0040bafe; 5 at session start
0x0040fb0a and 0x0041d002. The menu bar's spots 0..2 toggle 0 / 1 / 2 against 5 (showSystemMenu 0x00432740..0x004327a3).
Correction: port commands_menus.inc calls this word "the speed word". STATUS: resolved

### U-0600 0x004c2848: selected terrain tool

Meaning: the tile type the course-painting tool lays (-1 = none). clickSlotPanel slot i < 0x14 stores the signed byte
0x004c79a0[i] (0x00433077..0x00433083); that table is 0, 1, 7, 4, 9, 10, 17, 2, 3, 5, 8, 11, 12, 13, 14, 15, -1 (tile types:
tee, green, sand, rough, pot bunker, ravine, water, fairway, firm fairway, deep rough, waste bunker, brush, rocks, trees).
panelListSelect stores the item or g_themeSlots59bfc4[item] and reads the type's +0x26 (0x0040d9dd..0x0040da27); -1 stores at
openHole 0x0040f132, showSystemMenu 0x00432756, clickBuildTool 0x00433e35. Proposed: `g_courseTool` (TileType).
STATUS: resolved

### U-0602 0x004c2854: selected building

Meaning: the building / amenity type picked for placement (index into the 0x14-byte building table 0x004c26b0: 0 Pathway,
1 Benches, 4 Landmark, 0xf Clubhouse), -1 = none. Not a hole. Evidence: panelListSelect mode 1 refuses an id not below
g_buildingUnlockLevel 0x005a6364 or id 4 without amenities 0x00543cfc (0x0040d98b..0x0040d9af); the clubhouse rule stores
0xf with panel mode 1 (0x004197aa); clickAmenityPanel stores 3, 0, 1, 4, 2, 0x10, 0x13 (0x00434ae5..0x00434c4d); type 4 needs
a landmark choice (0x00419d73..0x00419d7f). stepCourseEditQueue stores a queued type (0x00409df5..0x00409e05) and -1
(0x00409e77). Proposed: `g_buildingPick`. STATUS: resolved

### U-0170 g_infoPanelToggle 0x00824144

Meaning: the golfer info panel shows the story page (1) instead of the thoughts page (0), for a golfer with a story
(word +0xb0 != -1). Toggled by clicking info-panel button 3: `jmp [eax*4 + 0x421a88]` with eax = g_infoPanelTab + 1
(0x0041e6fa..0x0041e704), case 4 -> xor (0x0041e70b..0x0041e718). drawGolferInfoPanel: +0xb0 != -1 and toggle set
(0x0045c5ab..0x0045c5c0) draws the story frame and sets the page local to 1 (0x0045c5db); later that local picks the story
branch with loadStoryStrings (0x0045d243..0x0045d28d) over the thoughts branch with buildGolferComment (0x0045dc60).
Proposed: `g_infoPanelStoryPage`. STATUS: resolved

### U-0172 0x00587ea0: message window height

drawWindow computes h = lines * 15 + 0x20 (wrapMessageBuffer 0x0045af30 line count, 0x0040d34d..0x0040d361), at least 0x60
when 0x004c2e08 != -1 (0x0040d36f..0x0040d37e), and stores it (0x0040d3a5). mainLoop: while a message shows (0x00569498)
and g_rootInput[3] (0x00822d64) < h + 8 and |g_rootInput[2] - 0x190| < 0xc8, it hides the message (0x0041f30f..0x0041f342):
the pointer over the top message box dismisses it. Proposed: `g_messageWindowHeight`. STATUS: resolved

### U-0157 0x0056a514: selected landmark

Meaning: the landmark variant chosen for building type 4 (-1 = none). mainLoop requires it != -1 for type 4
(0x00419d73..0x00419d7f), draws landmarkName(v, 0) and its sprite cellAt(v + 0x168, ...) and a radius (25 v + 200) / 4
(port tick_frame.inc ML+0xa7b8..ML+0xab08; original 0x0041a000..0x0041a0b9), passes its low byte when placing
(0x0041f849). Writers: the click handlers' return values (clickSlotPanel 0x0041eabf, pickBuilding 0x0041ec95,
clickEmployeeView 0x0041ecb1), Random::range(5) on a key path (0x0041c9b0..0x0041c9ba), panelListSelect's copy of
0x004c2e20 (0x0040d9c7). Proposed: `g_landmarkPick`. STATUS: resolved

### U-0188 g_panelSelectPending 0x004c2e20

Constant -1: file default -1 (`w.py dw 0x4c2e20`), stores 0x0040d9cc (edx = -1 from 0x0040d988) and 0x00419892 (ebx; the
port transcription of ML+0xa2d2 stores -1), no data pointer. The consumer moves it into frame slot F+0x14 (0x0041988c..
0x00419898) and panelListSelect copies it into 0x0056a514 (so a key pick of a building clears the landmark choice). A
value other than -1 never exists in the stock game. Proposed: `g_panelSelectPending` (constant -1). STATUS: resolved

---------------------------------------------------------------------------------------------------------------------

## Globals with no writer

Search: every instruction naming the address or a neighbour within 0x400 below it (`log/semantics/C/blockwrites.py`),
every `rep stos` / `rep movs` with an immediate destination whose range covers it, data-section pointers (`w.py data`),
the save field list (serializeCourse / deserializeCourse pushes and sizes), and gap code outside Ghidra's functions
(`gaps.dis`).

| row | address | verdict |
|---|---|---|
| U-0145 | 0x0059b04c | constant zero / dead. Readers only (0x00419981, 0x0041e631, updateGolfers 0x0042ba65, 0x0042ba8e, 0x0042c111). The neighbouring save field is 4 bytes at 0x0059b048 (0x0040b264..0x0040b266); g_holePoints' fill ends at 0x0059b048 (0x1c8 bytes from 0x0059ae80, 0x0040be0f..0x0040be14). When non-zero mainLoop would skip the frame wait (0x0041e631..0x0041e63f). Proposed `g_dbgNoFrameWait59b04c`. resolved |
| U-0146 | 0x0056a518 | constant zero / dead. One read (0x0041c150); no store, no pointer, no covering block write. The branch fires when g_date == 0x10. resolved |
| U-0125 | 0x00543cf8 | constant zero / dead. The only store writes edi (0x0041c16f); edi = 0 from `xor edi, edi` 0x0041c0c5, the only entry of the block (8 jumps target 0x0041c0c5), and every call between is to cdecl functions that preserve edi. So the OR into g_forcedEventBits (0x0041c161..0x0041c175) adds 0. resolved |
| U-0136 | 0x0056a520 | write-only zero. The store writes ebp (0x0041951d); ebp = 0 from `xor ebp, ebp` 0x004194bb, kept across thiscall / cdecl calls. No reader, no pointer. resolved |
| U-0169 | 0x0056199c (and g_panelListIds 0x0054131c..0x00541580) | constant zero / dead. One read (0x0040d90c); 0x0056199c is the end of g_surfaces5612e8[39] (0x005612e8 + 39 * 0x2c), compared as a loop end by loadInterfaceArt (0x00446246), not written. The ids array has only the three reads in panelListSelect (0x0040d91e, 0x0040d93f, 0x0040d98b); the nearest store is 0x00541318 (holeQuadrants 0x00407081, one dword). So panelListSelect mode 2 always takes its "item >= count" exit and mode 1 always picks building 0. resolved |
| U-0153 | 0x0053fc20 | writer found through a pointer. 0x0053fc20 = g_sheetCols[0x20e] (0x0053f3e8 + 4 * 0x20e). loadInterfaceArt zeroes the array (`mov edi, 0x53f3e8; mov ecx, 0x24e; rep stosd` 0x00442358..0x00442364); loadFlic passes &g_sheetCols[id] as the frame-count output (0x0043d8a6, 0x0043d95f). showHireEmployeeDialog divides by the frame count of sheet 0x20e + k (0x0045977d, with `lea edx, [edi + 0x20e]` 0x00459784): an animation frame wrap. resolved |

---------------------------------------------------------------------------------------------------------------------

## Side findings for the model

- TileTypeAttr +0x22 (named `walk` in simgolf_model.h) is also the shot model's lie class: <= 0 = clean lie (tee, green,
  fairway, firm fairway). It gates the fade / draw / backspin buttons, mode 1, the no-safe-landing count and the lie
  scatter.
- The enum's `TILE_TYPE_3` is firm fairway, `TILE_TYPE_6` mound, `TILE_TYPE_8` waste bunker, `TILE_TYPE_19` marsh,
  `TILE_STREAM` (10) is named ravine in the stock data (names from data 0x004c1a40 + 0x30 t).
- F_Location: +0x3e course type, +0x3f setting (inland / coastal / island), +0x40 relief (flat / rolling / hilly).
- Mode-2 probe shots (golfer slot 0x9a) give each hole a cached landing route drawn with drawMapLine (0x004137fe,
  0x0041382f).
