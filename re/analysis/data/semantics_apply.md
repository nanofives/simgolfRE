# Applying the 2026-12-01 semantics names (log/semantics/{A,B,C}/proposed.tsv, 212 rows)

Working tree only (nothing committed). Build tree: port/build/SEMN (P12_mirror.py at 008f0c30, then the changed files copied in).
Script: log/semantics/apply/apply_renames.py (report apply_report.tsv, changed list changed_files.txt). Logs: log/semantics/apply/.

## 1. How the header and the port headers are produced, and what was edited

- `re/model/include/sections/{b,c,d,e1,e2,f}.h` are the hand-edited SOURCE. `re/model/include/simgolf_model.h` is generated
  from them (`re/tools/model_merge.py header`, checked by tests/test_model_header.py), and so is `re/model/model_ctypes.py`
  (`re/tools/model_ctypes_gen.py`). Edited by hand: sections b.h, c.h, e1.h, f.h (class 1 constants, constant renames,
  struct member renames, comment corrections).
- Global symbols: `re/model/addresses.tsv` is the output of `model_merge.py merge` over the stream maps; the names files
  `re/names/*_globals.tsv` are the one naming source (a row's label becomes the object's symbol, the stream's own name stays
  in `stream_symbol`; G1 renamed f_w_4c2e14 -> g_proChallenger this way). So the globals were renamed by renaming / adding
  names-file rows (model_b, model_g3, model_f _globals.tsv); the stream maps, b_types.tsv, f_descriptors.tsv and
  execonst_desc.inc were not touched (execonst keeps the stream name, as it already does for g_proChallenger).
- Regenerated, never hand-edited: addresses.tsv (merge: exactly the 18 symbol cells changed), simgolf_model.h,
  model_ctypes.py, port/include/gamestate.h / gamestate_meta.inc / gamestate_addresses.inc (`re/tools/model_state_gen.py`),
  port/src/sim/saveload_fields.inc (`log/p38/gen_save_fields.py`, 86 rows, 0 mismatches), re/model/sve_fields.tsv
  (`re/tools/model_sve_fields.py`, one row). Every generator `--check` is current; soundstate.h and execonst_desc.inc unchanged.
  Each generator reproduced the committed file before any edit (checked first).
- Port code: apply_renames.py, bytes in / bytes out, whole plan checked before writing, a second run refuses. GameState symbols
  whole-word in port/src, port/include (generated files excluded), port/app, port/test; model members only qualified
  (`Type::member`) plus 10 listed unqualified spots; 21 literal edits each with an exact expected count.
- Corpus: never rewritten. re/port/corpus_aliases.tsv got 18 `global` rows (corpus_name = old symbol, port_name = new);
  port/test/renames.py already translates frames.json / checkpoints.json / .vec `sym` / framehash.json through them.
  re/port/*.tsv snapshots (scope, simcore_order, segments_manifest, play_profile, commands_split), UNCERTAINTIES.md,
  the stream *_uncertain.tsv, premise_check_* and the analysis notes keep the old spellings (history; S11.4 policy).
- re/analysis/data/model_name_changes.md: new section with the 18 global renames.
- Not touched: shim/, re/frida/, Ghidra, hooks.csv.
- Names: names_sanitize replaced one quoted binary string in a new row; `names_validate.py model_b model_g3 model_f`: bad 0,
  cross-file duplicates 0.

## 2. Applied names

### 2a. Class 2, GameState globals (names-file label; addresses.tsv, gamestate.*, port, alias row)

| old | new | U | port files (hits) |
|---|---|---|---|
| unk_005a9cc4 | g_shotSimMode | U-0148 | 2 (20) |
| unk_005a9ce4 | g_shotNoSafeLanding | U-0149 | 1 (3) |
| unk_005a9ce8 | g_shotAimCorner | U-0149 | 2 (5) |
| unk_0059b738 | g_shotSearchDoneThisFrame | U-0150 | 4 (4) |
| g_shotFlags5a7140 | g_shotDilemma | U-0165 | 2 (8) |
| unk_005a9cbc | g_zoom2x | U-0147 | 7 (26) |
| unk_005a9cc0 | g_zoom2xFrame | U-0147 | 7 (14) |
| unk_005a9cc8 | g_curCell | U-0156 | 6 (104) |
| g_soundVariationCycle | g_soundPitchCycle | U-0189 | 2 (2) |
| unk_0059b734 | g_exitRequested | U-0151 | 4 (9) |
| g_panelListMode | g_panelMode | U-0601 | 27 (118) |
| g_infoPanelToggle | g_infoPanelStoryPage | U-0170 | 3 (4) |
| g_value587ea0 | g_messageWindowHeight | U-0172 | 10 (21) |
| unk_0056a514 | g_landmarkPick | U-0157 | 8 (53) |
| unk_0059b04c | g_dbgNoFrameWait59b04c | U-0145 | 3 (7) |
| unk_0058dd34 | g_terrainPaletteSlot | U-0120 | 3 (11) |
| f_tab_bytes_4c2d28 | g_terrainPaletteTypes | U-0120 | 2 (2) |
| g_amenityUnlockMask | g_landmarkUnlockMask | U-0130 | 10 (19) |

Names files: 7 labels renamed (model_b 5, model_g3 1, model_f 1; evidence gets `[semantics 2026-12-01: was <old>, U-xxxx]`),
11 rows added to model_b_globals.tsv (the unk_* objects; meaning + the stream evidence). f_tab_bytes_4c2d28 leaves the f_
family the way G1's g_proChallenger did (its descriptor name stays f_tab_bytes_4c2d28).

### 2b. Class 2, model struct members (sections; port qualified uses; model_ctypes)

| struct | old | new | port uses |
|---|---|---|---|
| Golfer | shot_value | shot_danger (proposal shotDanger; the struct is snake_case) | - |
| Golfer | counter20 | swing_step (proposal swingStep) | tick.cpp 2 |
| Golfer | toward_zero36 | form | terrain.cpp 1 (+ negctl comment, test_terrain label) |
| GolferStats | stat_0c | putts | - |
| GolferType | body | face | course.cpp 2, golfers_pro.inc 2 |
| GolferType | look_24 / look_25 / look_27 / look_28 | shirt_color / pants_color / skin_tone / hair_color | golfers_pro.inc 11, loaders.cpp 3, golfers.cpp comment |
| TileTypeAttr | u20 / u21 / u24 | bounce / roll / removal_cost | util.cpp 1, util.h comment, terrain.cpp 1 |
| HoleRecord | u002 / u024 / u1ec / u1f4 | green_octant / full_shots / play_time / fee_income | economy.cpp 1 (+ comment), tick.cpp 3 |
| HolePoints | a_x, a_y, unk_08[8], b_x, b_y | fairway0_x/_y, fairway1_x/_y, fairway2_x/_y | course.cpp 2, economy.cpp 3 |
| PlacedObject | value2 | lot_rating | terrain_course.cpp 1 |
| F_Location | b3f / b40 | setting / relief | course.cpp 2 |

HolePoints: proposed `fairway_point[3]` (int32[3][2]); applied as six scalars with the same layout so the port's
`field(&HolePoints::...)` uses stay plain member accesses (unk_08 was never addressed per the old note; the pass shows it is
point 1). GolfPro's own look_24 / look_25 / look_27 keep their names (only their comments now point at GolferType's names).
tick.cpp's P36B dev dump keeps its printed column headers (u1ec0, counter20, u024) and its local array u1ec0.

### 2c. Class 2, constants renamed in the sections (values and order unchanged; the port uses none of them)

| old | new | U |
|---|---|---|
| SGB_GOLFER_REC_SYNTHETIC (154) | SGB_GOLFER_REC_HOLE_PREVIEW | U-0017 |
| SGB_WALKER_F_LEAVING (0x10) | SGB_WALKER_F_QUITTING | U-0111 |
| SGB_WALKER_ACT_STAFF_A / B / C / D, OBJECT, B_LEAVER, LEAVING | SGB_WALKER_ACT_GREET / HURRY / WEED / SELL_DRINK, FIX_DIVOT, ESCORT_OUT, QUITTING | U-0112 |
| SGB_GTYPE_CUSTOM_BIT3 | SGB_GTYPE_CUSTOM_JUNIOR | U-0116 |
| SGB_TOURNAMENT_PREP_PENDING (-1) | SGB_TOURNAMENT_PREP_ALL | U-0129 |
| SGB_GF_B1 / B8 / B10 / B11 / B18 / B22 / B23 / B26 | SGB_GF_PLACING_BUILDING / PATH_FOR_WALKER / TREES_HIDDEN / CLUBHOUSE_NEEDED / HOLE_PROBES_VALID / TOURNAMENT_READY / AI_SHOT_SEARCH / CHAMPIONSHIP | U-0160..0163 |
| SGB_GF_CUSTOMIZE_ARG, SGB_GF_FREE_MONEY | SGB_GF_PRO_MATCH_OFFERED, SGB_GF_SANDBOX | U-0162, - |
| SGB_PREF_BIT0..BIT5 | SGB_PREF_SHOW_NAMES / SNAPSHOTS / FULL_COMMENTS / NEW_MEMBER_MSG / SHOW_THOUGHTS / ANIMALS | U-0166 |
| TILE_TYPE_3 / TYPE_6 / TYPE_8 / STREAM / FEATURE_12 / TREE_13..16 / TYPE_19 / BUILDING_A / BUILDING_B | TILE_FIRM_FAIRWAY / MOUND / WASTE_BUNKER / RAVINE / ROCKS / TREE / PINE_TREE / PALM_TREE / ELM_TREE / MARSH / HOME_SITE_LOT / BUILDING (enum TileType, values kept) | U-0190 |
| TF_BIT_0100 / 0800 / 2000 | TF_SCENIC / TF_WEEDS / TF_PLACE_LABEL | U-0200 |

SGB_GF_TOURNAMENT_ANY now reads `(SGB_GF_TOURNAMENT | SGB_GF_CHAMPIONSHIP)` (same value).
Comment corrections: SGB_GF_CASH_KEY_USED (tested: the cash label's '*'), TF_FIELD_MASK (bridge art style, not a water phase),
SGB_WALKER_F_MATCH_DONE (write-only), SGB_GTYPE_DEMO_FEMALE, Golfer prefs / state / pair_class, CourseRecord acres,
HoleRecord histogram / stat[3] (putts) / flags, PlacedObject type / value, TILE_WATER / WETLAND.

### 2d. Class 2, port names for the same value under a wrong or placeholder name

| file | old | new | why |
|---|---|---|---|
| shots.cpp | kShotValue (offset 0x1b) | kShotDanger | U-0011 |
| shots.cpp | kMoodByte (offset 0x36) | kForm | U-0013 (+0x36 is form; mood is +0xa4) |
| shots.cpp | kGolferMishit (1u << 22) | kGolferPerfectShot | U-1887: 0x400000 is the perfect-contact bit (the draw site kDrawMishit keeps its name) |
| shots.cpp | prepareShot local flag100 (F+0x48) | scenicType | U-0200 |
| commands_menus.inc | showSystemMenu local `speed` and "the speed word" | `panel`, "the panel mode" | U-0601 correction |

### 2e. Class 1, new constants (sections; each with its meaning)

| family / where | new | count |
|---|---|---|
| golfer flags +0x10 (b.h) | SGB_GOLFER_F_PENALTY_REPLAY .. ROUGH_STEP_PENDING (three bits with a shot and a walk name: SHOT_SLICED / SEEK_RANGE, SHOT_HOOKED / SEEK_PUTTING_GREEN, BACKSPIN_ARMED / SEEK_PRO_SHOP) | 28 |
| golfer +0x19 (b.h) | SGB_GOLFER_TALENT_LENGTH / ACCURACY / IMAGINATION | 3 |
| golfer +0x1d (b.h) | SGB_GA_SWING_0..4, STRIKE, WATCH_FLIGHT, WALK_0..3, STAND, PLEASED, ANNOYED, TALK, ADDRESS, SIT_DOWN, SEATED, WASH_BALL | 19 |
| GolferType +0x23 (b.h) | SGB_GTYPE_BODY_TYPE_SHIFT / _MASK | 2 |
| g_tournamentPrep (b.h) | SGB_TOURNAMENT_PREP_NONE, _TV_TOWERS, _FAST_GREENS, _DEEP_ROUGH, _PAR_CHANGE_SHIFT | 5 |
| g_playerShotStyle (b.h) | SGB_SHOT_STYLE_FADE / STRAIGHT / DRAW / BACKSPIN / PUNCH | 5 |
| g_shotSimMode (b.h) | SGB_SHOT_SIM_REAL / TRIAL / PROBE | 3 |
| g_shotDilemma (b.h) | SGB_SHOT_DILEMMA_MASK / LONG_OR_SAFE / LEFT_OR_RIGHT, SGB_SHOT_USES_SLOPE | 4 |
| g_eventHistory kinds (b.h) | SGB_EVT_HOLE_OPENED .. LANDMARK_DONATED (kind << 5 values) | 11 |
| g_eventFlags567a1c (b.h) | SGB_EVF_LAND_OFFER | 1 |
| enum Difficulty (b.h) | SGB_DIFF_CONTINUE_SAVED = 6 (appended; other values unchanged) | 1 |
| g_panelMode (e1.h) | SGE1_PANEL_COURSE / BUILDINGS / EMPLOYEES / PLAYER_SHOT / GOLFER / NONE | 6 |
| HoleRecord flags (c.h) | HOLE_DOGLEG_A / HOLE_DOGLEG_B / HOLE_UPHILL / HOLE_DOWNHILL | 4 |
| PlacedObject flags (c.h) | OBJ_CONNECTED | 1 |

Prefixes: every b.h constant carries SGB_ (proposals GF_*, TALENT_*, GA_*, WALKER_ACT_*, TPREP_*, SHOT_*, EVT_*, PREF_*, EVF_*,
DIFFICULTY_*); the golfer flags use the existing SGB_GOLFER_F_ (GF_ would collide with g_flags' SGB_GF_); walker actions keep
SGB_WALKER_ACT_; tournament prep keeps SGB_TOURNAMENT_PREP_; difficulty keeps SGB_DIFF_; panel modes take e1.h's SGE1_
(the note proposes PANEL_COURSE .. PANEL_NONE; the four middle names are mine, from its meanings). c.h's bare families (TF_,
TTA_) allowed HOLE_ and OBJ_ as proposed. Macro collisions checked: none of the new macro names occurs in port/, shim/, re/frida/.
A's GF_HOLE_PREVIEW_CACHED and C's SGB_GF_HOLE_PROBES_VALID name the same g_flags bit 18: applied once, as C's.

## 3. Skipped (reason)

| proposal | reason |
|---|---|
| golfer flag 0x800 GF_STEPPED_ASIDE, 0x8000000 GF_ANIM_REPLAY | partial |
| golfer +0x1f frame bases; GolferType +0x23 low nibble / +0x26 colour slots; golfer types 80..82 (U-0113) | partial / no name |
| PAIR_REL_UNUSED4 / 5 | placeholder (only says no writer); pair_class comment says it instead |
| U-0164 g_playerGolfer fact; U-0110 walker kind >= 0; updateGolfers ball-rest branch; g_flags bits 9 / 16 / 31; g_difficulty 5; g_landPurchaseCount bit 7 | no name proposed |
| g_flags SGB_GF_TUTORIAL (15), DBG_DATE_STEP2 (3), DBG_B4, DBG_OVERLAY (5), DBG_B6, DBG_B7, DBG_SLOW_FRAME (17), DBG_B20, DBG_B12, PATH_TURNED (19), DBG_EDIT_QUEUE (25), DBG_B27 | partial (current names kept: SGB_GF_B<n>, SGB_GF_DATE_EVEN_STEP) |
| TileTypeAttr +0x27 terrain_class | partial |
| TileTypeAttr +0x2c TTA_GROUP_ROCK / CONIFER / BROADLEAF | not determined |
| U-0211 Terrain.dll type names | partial |
| HoleRecord score_hist int16[8][11] | `histogram` is accurate (not a placeholder) and the reshape would change the model typing; meaning added to its comment |
| HoleRecord +0x162 putts | an element (stat[3]) of a member, not an object; comment added |
| PlacedObject +0x00 kind | `type` is neither a placeholder nor contradicted; comment says kind |
| PlacedObject +0x08 landmark / resident / level (3 rows) | one member with a meaning per kind: no single name; `value` kept, the three meanings in its comment |
| VipResident unused | placeholder (u00 / u04 already say it) |
| g_awardLots -> g_occupiedHomeSites | current name is the ranking's lots component, not a placeholder nor contradicted |
| g_tournamentPurse -> g_tournamentPurseK | current name correct; only adds the unit |
| g_courseTool (0x4c2848), g_buildingPick (0x4c2854) | elements [0] and [3] of the model object f_w_4c2848 (int32[4], with g_objectOfferCount / g_greensFee as members): naming them means splitting the object (layout, descriptor, corpus symbols), not a rename |
| g_sheetCols[0x20e] (0x53fc20) | an element of g_sheetCols, no object of its own |
| g_dead59b73c, g_dead56a518, g_dead543cf8, g_dead56a520 | placeholder (unk_ names kept) |
| TPREP_PENDING (-2) | kept as the existing SGB_TOURNAMENT_PREP_ASK: the proposal would give the old -1 name PENDING a new value |
| same name already (no change): g_activeObjectLevel, tile_anim_frame, g_panelSelectPending, g_panelListCount, CourseRecord acres, TF_FIELD_MASK, TILE_WATER / GREEN / WETLAND, SGB_WALKER_F_MATCH_DONE, SGB_GTYPE_DEMO_FEMALE, SGB_GF_CASH_KEY_USED | comments only |
| chareditor.cpp negctl comment "look_28 / look_25" | ambiguous between GolferType and GolfPro bytes; left as is |
| anything in shim/ | out of scope by instruction |

## 4. Alias rows added (re/port/corpus_aliases.tsv, kind `global`, module golf_clean.exe)

The 18 rows of 2a (addr, corpus_name = old, port_name = new). No function was renamed, so no `func` rows.

## 5. Gates

All on port/build/SEMN (x64 only), logs in log/semantics/apply/.

1. x64 build (port/test/build.py --arch x64 under test-slot + w8_lock): `x64 errors 0 warnings 0`, rc 0 (build_x64.log, and
   build_x64_final.log after the last comment edit). portsim_c.dll grew 512 bytes (the longer symbol strings of gamestate_meta).
2. `py -3.12 -m pytest -p no:cacheprovider port/test/test_static.py -q` in the tree: `7 passed in 0.53s`.
3. Segments x64 (log/roadmap/P15/P15Z_segs.sh copied to apply/segs.sh, MT=SEMN): `{"backend": "x64", "counts": {"PASS": 205}}`,
   compared with log/roadmap/merges/I25/segs_x64.tsv on status / digest / frames_run: `SEGCMP 205 205 differing 0 []`.
4. `py -3.12 -m pytest -m static -q` at the repo root: `820 passed, 3 skipped, 46 deselected in 310.45s` (static_root.log;
   includes tests/test_model_header.py, test_gamestate_gen.py, test_port_scope.py, test_sve_roundtrip.py).
5. Port test files (scripts/gates.py --tree port/build/SEMN --lock SEMNT, gates_t/summary.tsv): 17 PASS / 1 FAIL.
   test_profiles 21 passed; test_bridge 25; test_commands 83 (+44 opt-in skips); test_course_menu 3 (+28); test_defects_hud 4;
   test_defects_p32b 6; test_dialogs 30 (+8); test_golfers_p36b 6; test_p39a_bridges 18; test_p39c_green_highlight 13;
   test_routing 11 (+3); test_saveload 11 (+52); test_terrain 75 (+62); test_shots 34 (+8); test_golfers 68; test_course 69 (+1);
   test_economy 19. test_gfx_text: 20 passed, 20 skipped, 12 errors, the same 12 errors on the unchanged HEAD build
   (port/build/P19Z at 008f0c30, gates_base/): framegate reports NOT_RUN because
   log/c3/alt/refs/championship/det_b/summary.json does not exist on this machine, so no port.png is written. Not caused by
   this change. test_segments.py changed only in a comment (gate 3 covers it) and was not run as a file.

Other checks: every generator `--check` current; `model_merge.py merge` changes exactly 18 symbol cells of addresses.tsv;
names_validate model_b / model_g3 / model_f bad 0, cross-file duplicates 0; apply_renames.py second run refuses.
