# Roadmap wrap-up report (G29)

Written 2026-12-09 for decision G29 (2026-11-02), which G36 item 6 (2026-12-09) confirmed. It covers the roadmap sections S0..S11
(re/roadmap/sections.tsv), the play rounds P3..P42 that followed (re/history/ROADMAP.md) and every postponed decision
(re/roadmap/DECISIONS_PENDING.md). Every number names its source. "U rows" are rows of UNCERTAINTIES.md counted by their status
column on 2026-12-09.

## 1. Summary

- The project took Sid Meier's SimGolf (2002) apart and rebuilt it as a new Windows program, `simgolf_port.exe`.
- The rebuilt game runs from the player's own install. It draws, sounds and plays like the original, and it was checked against the
  original frame by frame and number by number.
- Mariano played it with sound on 2026-11-01 (S7 gate (d), sections.tsv row S7).
- Reverse engineering: 2,930 functions at the top confidence level C4, 3 held at C3 (`re_classify.py status --summary`).
- Regression gates at the last full merge: 205 / 205 segments, boot 67 PASS / 2 KNOWN / 2 NO_FRAMES, census split 697 PASS /
  1 FAIL of 698 checkpoints (log/roadmap/merges/I24.md).
- After the roadmap, 40 play rounds (P3..P42) changed the game from Mariano's play tests. 196 builds went to the LAN
  (log/roadmap/lan_releases.tsv), and 183 GitHub releases were made (log/roadmap/github_releases.tsv).
- All 12 sections are `done` (sections.tsv). No decision waits on Mariano.
- Work left with no decision needed: the hole advisor steps P37C, P37D and P37E, the P40 interface leftovers, the 3 held C3 rows
  and 1,661 open C2 rows.

## 2. Sections at a glance

| Section | Title | Status | Gate's final numbers | Open U rows |
|---|---|---|---|---|
| S0 | Baseline and frame census | done | census 609 checkpoints: PASS 45 / UNSUPPORTED 525 / NOT_RUN 39 at the start | 10 |
| S1 | Phase 4 and phase 3 loose ends | done | 6 of 6 U items handled; boot 63 / 2 / 1; segments 205 / 205 | 17 |
| S2 | 2D screens | done | census 83 PASS after wave 5; cov_r_s2_screens boot 1,268 / 1,268 | 50 |
| S3 | In-game frame | done | census split 697 / 1; terrain 527 PASS; census raw 127 / 571 | 102 (+3 partial) |
| S4 | Audio engine model | done | 1,087 keys / 16,859 vectors equal to the emulated original; 4,964 AudioSink requests | 71 (+3 partial) |
| S5 | Text without GDI | done | widths 11,459 / 11,459 equal; 8,736,593 label pixels differ | 21 |
| S6 | Defect decisions | done | 74 rows: 12 fix / 62 keep; profile `fixed` 8 switches | 32 |
| S7 | Playable host (Windows) | done | app replay hole 340 / report 205 / saveload 266; play session passed | 65 |
| S8 | Video (skip path) | done | 2 Bink movies listed; cov_r_s8_play 216 / 216; oracle 23 / 23 | 14 |
| S9 | Network play | done | original has no network play (G14); test_net 29 passed, 13 / 13 controls RED | 11 |
| S10 | SMSG import and verification | done | 1,104 new 100% MATCH lines; C4 2,765 -> 2,928 | 53 (+2 partial) |
| S11 | RE upkeep | done | C4 2,930; C3 3 held; 1,661 open C2 rows triaged | 10 |

Open U rows count the status column `open` inside each section's U range in sections.tsv. S3 also used U-1950..U-1969 (S3.26,
S3.28, S3.29 in re/history/ROADMAP.md), which is outside its listed range: 13 rows there, 8 open, not in the table.

## 3. Per section

### S0, baseline and frame census

- Gate: re/roadmap/BASELINE.md holds the numbers of every regression gate, and port/test/framegate.py writes
  re/roadmap/frame_census.tsv (sections.tsv row S0).
- Start numbers on HEAD 4bfefc2a (log/roadmap/S0/STATUS.md): repo static 600 passed / 2 skipped, x64 suite 41 / 41 files,
  segments 205 / 205 on x64 and Win32, boot 58 PASS / 2 KNOWN / 1 NO_FRAMES of 61, Win32 suite 20 known failures.
- Census (S0 STATUS): 609 checkpoints of 64 scenarios, PASS 45, UNSUPPORTED 525, NOT_RUN 39. Causes (frame_causes.tsv via S0
  STATUS): terrain not drawn 520, Widget_writePixel 316, Surface_blit3 168, Image_draw 39, Surface_drawScaled2 2.
- Steps: 3 of 3 accepted (re/roadmap/S0_steps.tsv). Merged by I2 (log/roadmap/merges/S0-2.md).
- Open: U-1100 / U-1101 (the Win32 suite's 20 failures), U-1102, U-1110..U-1115, U-1120, U-1121 (S0 STATUS). 10 of 11 rows
  in U-1100..U-1149 are open.
- Decision: G2 (the terrain criterion, 1.5 % one-level pixels, 70 px beyond one level).
- Note: BASELINE.md was last rewritten at I22 (2026-11-01, its first line). The later full merge I24 is recorded only in
  log/roadmap/merges/I24.md.

### S1, phase 4 and phase 3 loose ends

- Gate: U-1066, U-1067, U-1051, U-1032, U-1012 and U-1060 resolved or kept open with a measured reason (sections.tsv row S1).
- Result (log/roadmap/S1/STATUS.md): U-1060, U-1067, U-1012, U-1032 and U-1051 resolved. U-1066 parts 1 and 2 resolved.
  Part 3 (palette groups 21 / 22) stays open with the measured reason U-1170.
- Mirror run with every patch (S1 STATUS): boot 63 PASS / 2 KNOWN / 1 NO_FRAMES, segments 205 / 205 on x64 and Win32,
  digests equal to S0.
- Merged by I4 together with S8 (log/roadmap/merges/S1S8-4.md).
- Open: U-1170..U-1172, U-1180..U-1183, U-1190..U-1195, U-1151, U-1160..U-1162 (re/history/ROADMAP.md, S1 paragraph). 17 of 18
  rows in U-1150..U-1199 are open.
- Sources disagree: re/roadmap/S1_steps.tsv still lists all 6 steps as `open`, while S1 STATUS says 6 of 6 accepted and
  sections.tsv says done.

### S2, 2D screens

- Gate: every census checkpoint with no terrain on screen PASS (0 px in every region), one negative control RED per new body,
  segment and boot gates unchanged (sections.tsv row S2).
- Final numbers (sections.tsv row S2): census 83 PASS after wave 5, none lost; cov_r_s2_screens boot PASS 1,268 / 1,268 after
  waves 6 + 7 (merged by I7, 2026-10-26). Waves 1-4 merged by I5 (log/roadmap/merges/S2S3-5.md).
- Partial steps kept with a measured reason (re/roadmap/S2_steps.tsv): S2.6 and S2.10 (scroll text has no checkpoint, U-1250 /
  U-1295), S2.8 (hire icons held for S3, U-1272), S2.12 (stale cursor after the end-of-year screen, U-1254, later fixed by S2.13).
- The routing-map checkpoint k_dlg_R was held at S2.4 (370 px in the view, U-1231). It ended as S3's single FAIL row (see S3).
- Open: 50 of 56 rows in U-1200..U-1299.
- Decisions: G7 (children moved to claude3 when claude2 hit its limit).
- Sources disagree: sections.tsv says "DONE 14/14"; S2_steps.tsv has 13 step rows (S2.1..S2.13).

### S3, in-game frame

- Gate: every census checkpoint with terrain on screen has 2D layers at 0 px and the terrain region within G2; sprites, golfers,
  HUD, ticker, cursor, tooltip and overlay lines drawn (sections.tsv row S3).
- Final numbers (log/roadmap/merges/I24.md, wave 10, 2026-11-03): census raw 127 PASS / 571 FAIL, census split 697 PASS / 1 FAIL
  of 698 rows, terrain verdict 527 PASS / 75 NOT_MEASURED, boot 67 / 2 / 2 on x64, Win32 and FreeType, live equivalence 69 PASS
  + 2 NO_FRAMES, chains 342 / 342, segments 205 / 205.
- The one FAIL is cov_a_keys k_dlg_R: 1 px one level off on the routing map's hole line. The anti-aliased line arithmetic was not
  determined (U-1978, U-1829). G27 closed S3 with it held.
- Steps: 38 rows, all accepted, one of them partial (S3.10, rasteriser speed, finished by S3.10b) (re/roadmap/S3_steps.tsv).
- Open: 102 of 135 rows in U-1300..U-1399, U-1800..U-1849 and U-1970..U-1989, plus 3 partial.
- Decisions: G2, G9 (S3 merged before S4), G10 (app priority in tests), G13 (GlRaster stays the default, host GL opt-in), G18
  (census split verdict), G24 (golfer_events re-recorded with a new trace kind), G27, and D5 for the tropical tree names (U-1331).

### S4, audio engine model (no recordings)

- Gate: the port's audio module equal to its C3 / C4 path-1 rows, x64 and Win32, and the segments producing an AudioSink stream
  with every digest unchanged (sections.tsv row S4).
- Final numbers (re/history/ROADMAP.md, S4 wave 2; log/roadmap/S4/STATUS.md): 1,087 keys / 16,859 vectors equal to the emulated
  original with 0 fallbacks; segments 205 / 205 write 4,964 AudioSink requests with every digest unchanged; controls 667 / 669
  RED (2 blind, accepted).
- Scope (re/history/ROADMAP.md): re/roadmap/S4_functions.tsv has 744 sound.dll rows: 573 C3 / C4 and 31 C2 ported, 71 CRT and 69
  dead not ported.
- Merged by I14 as ee6efc1d on 2026-10-29 (S4 STATUS), after refusals at I3, I8 and I11.
- Held: S4.10g (S4_steps.tsv). Three live games never entered the LPC-10 codec. All 319 install sounds are PCM, and the codec is
  the network voice path (U-1421 open).
- Open: 71 of 89 rows in U-1400..U-1499 and U-1540..U-1549, plus 3 partial.
- Decisions: D3 (no recordings of the audio output), G1 (the emulated original is the oracle), G11 (suite results reused when trees
  are byte-identical), D6 (network voice later).

### S5, text without GDI

- Gate: a FreeType rasteriser compared with GDI on the 11,459 recorded widths and every recorded label pixel; equal, or the
  difference reported (sections.tsv row S5).
- Final numbers (log/roadmap/S5/STATUS.md; re/history/ROADMAP.md, S5): widths 11,459 / 11,459, Text_put 9,079 / 9,079,
  drawMarkupRun 10,776 / 10,776, metric words 15 / 15, equal on x64 and Win32.
- Not equal: label pixels. 8,736,593 corpus pixels differ (about 70 % of GDI's ink), and six checkpoints differ by 1,735 to 15,347
  px, all inside label boxes. The cause is GDI's ClearType hinting (U-1520).
- With FreeType selected, segments stay 205 / 205 and boot 58 / 2 / 1 (S5 STATUS).
- Steps 4 of 4 accepted (S5_steps.tsv). Merged by I7 (sections.tsv).
- Open: 21 of 22 rows in U-1500..U-1539.
- Decisions: D4 (FreeType allowed), G4 (vcpkg install route), G5 (GDI stays the default, FreeType optional).

### S6, defect decisions

- Gate: re/port/defect_decisions.tsv with every defect's effect, a recommendation and its switch; a `fixed` profile with only the
  hang and fault fixes; the `original` profile leaving every gate unchanged (sections.tsv row S6).
- Final numbers at the section's close (log/roadmap/S6/STATUS.md): 74 rows, 12 fix / 62 keep; profile `fixed` = 8 switches.
- Steps: 8 rows, 6 accepted and 2 accepted-first-pass (S6_steps.tsv). Wave 1 merged by I1, wave 2 by I6 (sections.tsv).
- Today's file differs: re/port/defect_decisions.tsv has 79 rows, 14 fix / 65 keep, and re/port/defect_profiles.tsv lists 10
  switches. The two extra `fixed` switches are flic.treeAliasNames (D5) and sound.golfSfxAlias (G15), added by S3 and S7 later.
- Open: 32 of 33 rows in U-1550..U-1599.
- Decisions: D5 (fix hangs and faults only), G3 (24 asked rows kept, the two hangs D42c and D52b3 fixed). G30 later added the
  `play` profile (see P4).

### S7, playable host (Windows)

- Gate: a Windows program that plays from the user's install, an app recording that replays to equal sim hashes, and Mariano
  playing title menu, sandbox and one hole (sections.tsv row S7).
- Final numbers: app replay hole 340, report 205, saveload 266 records on x64 and Win32 (log/roadmap/merges/I24.md); title menu
  0 px against the original at 96, 144 and 240 dpi; frames 87..100 ms, median 93 (re/history/ROADMAP.md, S7 wave 1).
- The hole recording replayed into the original matched 340 / 340 records in every sim object except g_frameMs, which stores a
  clock value (U-1637) (re/history/ROADMAP.md, S7.4).
- Audio out (S7.10 / S7.11) merged by I20; gate (d) passed on 2026-11-01 when Mariano played the published build with sound
  (sections.tsv row S7).
- Steps: 12 accepted, 2 withdrawn (S7.14 / S7.15, the picker, G19), 1 marked "accepted (play session pending)" (S7_steps.tsv).
- Open: 65 of 80 rows in U-1600..U-1699.
- Decisions: D1, D2, G8, G9, G10, G15, G16, G17, G19, G21.
- Sources disagree: S7_steps.tsv still marks S7.5 "play session pending"; sections.tsv records the play session as passed.

### S8, video (skip path)

- Gate: every Bink movie listed with its call site and a documented skip path, tested from boot with the intro on (sections.tsv
  row S8).
- Final numbers (log/roadmap/S8/STATUS.md): two Bink movies (intro and closing) in re/port/movies.tsv; intro-ON boot scenario
  cov_r_s8_play PASS 216 / 216; boot rows 61 / 61 unchanged; segments 205 / 205 on x64 and Win32; oracle 23 / 23; 5 / 5 controls
  RED.
- No FLIC file is a cutscene: all 1,893 .flc files are sprite animations (re/history/ROADMAP.md, S8).
- Merged by I4 with S1.
- Open: U-1720 (sound argument passed as 0), U-1721, U-1722 (input during a movie modelled, not measured), U-1723 (drawing around a
  movie not ported) (S8 STATUS). 14 of 15 rows in U-1700..U-1749.
- Decision: D2 (skip path, no decoder). G36 item 2 made it final: no decoder.
- Sources disagree: S8_steps.tsv lists S8.3 as `pending`; S8 STATUS says S8.3 accepted.

### S9, network play

- Gate as rewritten by G14: the survey merged, the dormant network layer ported as specification judged by its C3 rows, no
  recording or interop gate (sections.tsv row S9).
- Measured reason (re/history/ROADMAP.md, S9.1): the network layer is linked but never active in v1.00 or v1.03. No DirectPlay
  import, no session store, no connect dialogs in the program.
- Final numbers (re/history/ROADMAP.md, S9.3): module `net` with 12 bodies and 13 registered names; port/test/test_net.py 29
  passed, 13 / 13 controls RED. Only 2 of 13 functions are exact CSV replays; the rest are judged by instruction-level assertions
  (S9_steps.tsv).
- Steps: 2 accepted, 1 held, 3 dropped by G14 (S9_steps.tsv). Merged by I18 on 2026-10-30.
- Open: 11 of 13 rows in U-1750..U-1799.
- Decisions: D6 (later), G12 (start now), G14 (close: the original has no network play).

### S10, SMSG import and verification

- Gate: every imported source a re/match file verified at 100 % by our match.py against our anchors; names only with our
  citations; static and match tiers pass (sections.tsv row S10).
- Final numbers (log/roadmap/S10/STATUS.md): 1,104 new MATCH lines, all 100 % (exe 609, sound 489, jgld 6); match tier 484
  passed; static 770 passed / 2 skipped; 1,578 name rows.
- C4 rose from 2,765 to 2,928 at I16 (re/history/ROADMAP.md, S10; sections.tsv). Waves merged as 613976b3 (I16) and 32aeab6b
  (I17) (sections.tsv).
- Steps: 13 of 13 accepted (S10_steps.tsv).
- Open: 53 of 59 rows in U-1850..U-1949, plus 2 partial. Two exe misses reach 100 % only with a compiler the exe was not built
  with, so they are not evidence (U-1910).
- Decisions: Mariano's instruction of 2026-10-29 to copy SMSG and verify with our tools (sections.tsv). The section also had
  orchestrator rulings numbered D1..D4 of its own (S10 STATUS); they are not the roadmap's D1..D6.

### S11, RE upkeep

- Gate: the S10 renames applied with segments and boot unchanged; the Ghidra master carrying every names row; every C3 row at C4 or
  held with a reason; every open C2 row triaged (sections.tsv row S11).
- Final numbers (`re_classify.py status --summary`, 2026-12-09; log/roadmap/merges/I23.md): C4 2,930 (exe 1,639, Terrain 149,
  jgld 535, sound 607), C3 3, C1 11, C2 2,277 of which 503 have an end state (dead or trivial), 113 are held and 1,661 are open.
- re/roadmap/S11_c2_triage.tsv has 1,661 rows: 584 hold a 100 % match (492 from SMSG, 92 ours), 1,077 none.
- Renames (re/history/ROADMAP.md, S11.4): 936 edits in 190 files, merged by I25 with fast gates: static 820 passed, segments
  205 / 205, boot 67 / 2 / 2. sections.tsv names the merge commit 7f7860c5.
- Steps: 5 of 5 accepted (S11_steps.tsv).
- Open: 10 of 12 rows in U-2000..U-2049.
- Decisions: G23 (open S11), G26 (fillSpanDown / fillSpanUp stay C3: an all-asm body is not match evidence), G30 (fast gates
  for I25).

## 4. Play rounds after the roadmap

lan_releases.tsv has a date and a commit per release but no round column, so the counts below are by date. A day shared by two
groups is counted in the earlier group. The six releases of 2026-10-29..2026-11-01 belong to the roadmap sections themselves.

- **P3..P9 (2026-11-02..2026-11-04), 13 releases.** P3 fixed the long session's memory test (three leaks in the audio device
  model). P4 (G30) added the `play` profile, the port's own gameplay fixes, as the app default. P5..P9 answered the first play tests:
  Esc and close behaviour, camera kept on the grid, the loading banner in the game's own style, widescreen on by default (G32),
  layered HUD panels and text drawn at the window's resolution.
- **P10..P18 (2026-11-05..2026-11-08), 56 releases.** Speed and smoothness: an FPS overlay, motion at the monitor's refresh rate
  while the simulation keeps the original's 10.7 frames per second, GPU composition of the window (D3D11), and the world picture on
  the GPU at 4K. P11 and P13 answered the fifth and sixth play tests.
- **P19..P26 (2026-11-09..2026-11-13), 42 releases.** Play tests seven to thirteen: stuck golfers (P20), lag on Mariano's PC
  (P22), a wide-view audit (P23), the game in Spanish (P24), and further fixes in P25 and P26.
- **P27..P31 (2026-11-14..2026-11-15), 12 releases.** P27 and P29 audited the whole interface so every button answers where it is
  drawn. P28 handled the off-grid reads (D5 / D6) site by site. P30 cleared leftovers. P31 built Mariano's eight keep-or-change
  answers (G33).
- **P32..P36 (2026-11-16..2026-11-18), 33 releases.** Play tests fourteen to eighteen. On 2026-11-18 a tool run deleted untracked
  files under log/; 3,063 were placed back from transcripts (re/history/ROADMAP.md, P36 incident).
- **P37..P40 (2026-11-19..2026-11-22), 16 releases.** P37A / P37B: the hole advisor panels. P38: worlds larger than 50 x 50, with
  saving, map, camera, generation and land prices. P39: paths, bridges, stairs, the green outline and free aiming. P40: an interface
  survey and a first procedural UI theme.
- **P41 (2026-11-24..2026-11-27), 7 releases.** The interface redrawn as authored shapes. Mariano judged 392 elements and approved
  333; 277 in-game elements are drawn from their approved scenes (re/history/ROADMAP.md, P41 and P41G).
- **RE semantics pass and P42 (2026-12-01), 11 releases.** Golfer, tile and shot meanings named in three notes (64 U rows updated,
  55 resolved). P42 shipped every G34 / G35 answer: camera margin, photo files, the speed button and redrawn palette buttons. The
  last release is c9f33e7e (lan_releases.tsv).

Total: 6 + 13 + 56 + 42 + 12 + 33 + 16 + 7 + 11 = 196 releases (lan_releases.tsv, 196 lines, 195 distinct commits).

## 5. Decisions postponed or dropped, final state

Final states come from G36 (2026-12-09, DECISIONS_PENDING.md) unless another id is named.

- D2, Bink movie decoder: not built. Movies stay skipped (G36 item 2).
- D1, a non-Windows host: not planned. Windows only (G36 item 3).
- D3, recordings of the original's audio output: dropped. The audio engine stays judged by the emulated original (G1) (G36 item 4).
- G28, the kernel token-holder search: closed without a run, because LIVING-PC changed board on 2026-11-30. It reopens only if the
  Memory watch task flags a leak (G36 item 7).
- G33 item 8, the Deco router port forward 8088: not needed. Players update on the LAN or from the GitHub releases (G36 item 8).
- D6, network play: superseded by G12 and closed by G14 (the original has no network play).
- G5, FreeType as the text default: GDI stays the default; FreeType stays optional.
- G13, host OpenGL: GlRaster stays the default; host GL is opt-in only.
- G19, the picker tool: withdrawn (the request was for another project).
- G29, this report: written (G36 item 6). Its slow suite ran on 2026-11-15 with 22 passed (log/roadmap/ORCH_LOG.md). That log file
  (log/roadmap/G29/slow_tests.log) was lost on 2026-11-18; the folder is empty.
- The folders under port/build (G36 item 5): measured on 2026-12-09 at 35.0 GB in 353 folders. Mariano chose "delete all closed
  rounds" the same day. 346 folders were removed (2,115 junctions unlinked first, 1,569,848 files deleted, 0 failures); the file
  counts of the shared folders the junctions pointed to were identical before and after. Kept: lan_build, lan_release, x64, Win32,
  P19Z, P37C, I25, 38f_run. Nothing waits on Mariano.

## 6. Open work that needs no decision

- Hole advisor: G36 item 1 makes P37C (problem spots on the map) the next round after housekeeping. It started on 2026-12-09
  (brief log/roadmap/P37/P37C_BRIEF.md, base 9151aab4). P37D (the price of each fix) and P37E
  (challenges) are not started (re/roadmap/P37_HOLE_ADVISOR.md; log/roadmap/HANDOFF_orchestrator.md).
- P40 interface leftovers (log/roadmap/HANDOFF_orchestrator.md): the crown icon on the yellow palette button looks rougher since
  P40E; at 1080 p, 27 of 45 elements meet the 97 %-within-8 target; the message window not seen live; a 1-2 px palette edge
  difference between GPU and CPU not attributed; the paint rate not re-measured since the 2026-11-21 reboot; the Spanish
  "Comprar tierra (2)" label wraps and the buy-land lot lines stay English. The same file lists the Win32 build and the full 4K
  check as not run; Win32 is skipped by Mariano's rule of 2026-11-27 (CLAUDE.md).
- The 3 held C3 rows (re/c3_hold.tsv): drawAmenitiesPanel (99.9 % under the exe's compiler, 100 % only under another one, U-1910 /
  U-2001) and fillSpanDown / fillSpanUp (all-asm bodies, need scenario evidence, G26).
- The 1,661 open C2 rows (S11_c2_triage.tsv): 1,077 have no match, 584 hold a 100 % match without C3 evidence. The 2026-12-01
  semantics pass concluded that finishing them would not speed up game work (re/history/ROADMAP.md).
- re/c3_hold.tsv also holds 113 C2 rows with a measured reason (`re_classify.py status --summary`).
- Lost references: the pinned references of the original game (log/c3/alt/refs) were lost on 2026-11-18, so framegate and the census
  cannot run on LIVING-PC. Mariano (2026-12-01): re-record only if original-fidelity work resumes (re/history/ROADMAP.md).
