# Golfer semantics pass (stream A, 2026-12-01)

Static pass over `golf_clean.exe` (anchored, image base 0x00400000) to give meanings to the golfer fields, flag bits,
state values, golfer-type bytes and walker codes that `golfer_record.md`, `model_b.md` and `UNCERTAINTIES.md` left open.
Nothing was booted, attached or built. Addresses are VAs; offsets are from the record start 0x005794b8 (golfer),
0x004d6088 (golfer type, stride 0x230) and 0x00585850 (walker, stride 0x4c). Every claim cites the instruction it
rests on; `updateGolfers+0xNNN` offsets used by `port/src/sim/tick_golfers.inc` were converted (updateGolfers =
0x004289e0) and the cited instruction re-read in the disassembly.

Tools (scratch, `log/semantics/A/`): `sgdis.py` (capstone listing, `ctx` windows aligned on an address, linear-sweep
grep), `thoughts.py` (case targets of buildGolferComment's switch 0x0046c730 and the string immediates of each case),
`dwscan.py` (every dword of the image in a value range, for jump-table / pointer references). Thought kinds are
identified by the strings their case in buildGolferComment 0x00469b00 references (table `thoughts_cases.txt`); the
repo is public, so texts are paraphrased with the string address.

Leads: the define list quoted in U-1887 is the one in `third_party/smsg/SMSG-decomp/golf/golf.exe/include/Golfer.h`
(names only; no code copied). Each lead below is marked confirmed / refuted / consistent against our disassembly.

Verdict counts (15 items): resolved 11, partial 4, not determined 0. Flag bits of +0x10: 22 resolved, 2 partial.

---

## 1. Golfer flag dword +0x10 (U-1887 / U-0009)

STATUS: partial (bits 0x800 and 0x8000000 partial, every other open bit resolved)

Corrections to `golfer_record.md` section 3 found on the way:
- 0x0046c1ae is not a tester of bit 0x1: buildGolferComment loads the dword at 0x0046c19e, `shr ecx, 0x14` at
  0x0046c1a4, `and ecx, 1` at 0x0046c1ae, so it passes bit 0x100000 (story paired) to 0x00466b70.
- Bit 0x40 has a second setter `or al, 0x40` 0x0042a5e9 and a second clearer `and al, 0xbf` 0x0042a5f3; bit 0x100 a
  second setter `or ah, 1` 0x0042a520; bit 0x20 is also set / cleared in the walking code (0x0042a6e0 / 0x0042a6eb,
  already listed, meaning below).
- matchUpdate `and ecx, 0xfbdfbbff` 0x004277a5 clears 0x400, 0x4000, 0x200000 and 0x4000000 at hole end (the table
  lists only 0x200000 / 0x4000000 there, and no clearer for 0x400 / 0x4000).
- Bit 0x1000 is also tested at 0x0042b2a6.

Several bits are reused by two unrelated phases of updateGolfers (shot flight vs walking to a placed object). The two
uses never overlap in time because prepareShot rewrites the shot bits when a shot starts.

| bit | proposed name | meaning | evidence | lead |
|---|---|---|---|---|
| 0x1 | GF_PENALTY_REPLAY | the last shot ended in water or out of bounds and the ball was put back / dropped with a penalty stroke; the next prepareShot plays it with extra hazard weight | set `or edx, 1` 0x0042d9e4 on the penalty path: water thought 0xd (texts 0x4e2f04..0x4e2ebc, splash sound 5 at 0x0042d80f) or out-of-bounds thought 2 with the ball returned to shot start +0xc4 / +0xc8 (0x0042d7da..0x0042d7f4); same block sets state 0xd, wait -99 (0x0042d9d5) and adds a stroke capped at 8 (0x0042d9ed..0x0042d9f9). Cleared at 0x0042da20 when the ball tile is neither water nor blocked (tileBlocked 0x0040bf60 = 0), together with setting 0x400. prepareShot tests it at 0x00424150 and then writes 0x20 instead of the default 8 into tile-type attribute +0x22 of types 0x11 (0x005786a2) and 0x14 (0x00578732) for that shot; its exit restores 8 and clears the bit (0x00426611..0x00426623). chooseShotTarget tests it at 0x004234f0 | SMSG GOLFER_AFTER_PENALTY = 1: confirmed |
| 0x2 | GF_BALL_HIT_TREE | the ball in flight struck a tree on this shot | set `or eax, 2` 0x0042c9f7 after the tree-collision branch of the flight code (random deflection, tree sound 6..8, thought 0xc 'darn that stupid ...' 0x4e2f20 only when the bit was clear, 0x0042c9d4); the collision test itself is skipped while set (0x0042c8ce). Cleared by prepareShot `and` at 0x00425edf (new shot). At ball rest it suppresses the bad-lie annoyed reaction (0x0042d6b7) | none |
| 0x4 / 0x8 / 0x10 | GF_USED_DRIVING_RANGE / GF_USED_PRO_SHOP / GF_USED_PUTTING_GREEN | already named by S10.8 as "placed object of kind 0xa / 8 / 6 used"; the thoughts emitted on arrival name the objects: 0x33 driving range (0x4e2d84..0x4e2d2c), 0x34 pro shop (0x4e2c7c..0x4e2c28), 0x35 putting green (0x4e2d0c..0x4e2cb4). The walk to each is gated by the matching +0x19 talent bit: range by bit 0 (length), pro shop by bit 1 (accuracy, test 0x0042a482), putting green by bit 2 (imagination, test 0x0042a55d) | SMSG PRACTISED_RANGE 4 / VISITED_PRO_SHOP 8 / PRACTISED_GREEN 0x10: confirmed |
| 0x20 | GF_SHOT_SLICED (shot phase); GF_SEEK_RANGE (walk phase) | shot: the shot's spin exceeds +threshold. Walk: the golfer is heading to a driving range (kind 0xa) | prepareShot clears 0x60 (`and ecx, 0xffffff9f` 0x00425b69) then, for shot power > 0x4b, sets 0x20 when spin +0xec > 0x1e << k (0x00425c48..0x00425c52; k = 15 when +0x19 bit 1 (accuracy) is set, else 16, 0x00425c2b..0x00425c46). At ball rest on a non-fairway lie updateGolfers emits thought 0x11 ('sliced that shot', 0x4e2e08) when set (0x0042daee). Draw: in state 6 the ball-watch frame base becomes 0xa0 and frame 0x14 is held at 6 (0x00414d7e..0x00414d97); 0x60 also shortens the watch distance from 5 to 3 tiles (0x00414cdb..0x00414ce8). Walk: set `or edi, 0x20` 0x0042a6e0 when the nearest kind-0xa object (push 0xa 0x0042a67f) is within 9 / 6 tiles (hysteresis on the bit, 0x0042a693..0x0042a6a9), cleared 0x0042a6eb / 0x0042a706 | SMSG GOLFER_LEANS_LEFT 0x20: consistent on the draw side (own frame base); the logic meaning is the slice |
| 0x40 | GF_SHOT_HOOKED (shot phase); GF_SEEK_PUTTING_GREEN (walk phase) | shot: spin below -threshold. Walk: heading to a putting green (kind 6) | set 0x00425c7f when spin +0xec < -0x1e << k (0x00425c5a..0x00425c77); thought 0x10 ('hooked that shot', 0x4e2e2c) at ball rest (0x0042db08); draw base 0x96 with frame hold in state 6 (0x00414da2..0x00414dc0). Walk: set 0x0042a5e9 after nearestPlaced(6) 0x0042a593 within 7 / 5 tiles (0x0042a5a2..0x0042a5bd), cleared 0x0042a456 / 0x0042a5f3 | SMSG GOLFER_LEANS_RIGHT 0x40: consistent on the draw side |
| 0x80 | GF_SHOT_BACKSPIN | the shot carries backspin: first bounce halves the speed and arms 0x100 | set `or al, 0x80` 0x00425478 in prepareShot's lob-style branch; thought 0x39 ('bring this ball in high and soft', 0x4e3570) when set and power > 0x64 (0x00425bde..0x00425bf3). On landing: speed +0xe4 halved, 0x80 cleared, 0x100 set (updateGolfers 0x0042cf63..0x0042cf88; trialShot the same 0x00422dc8..0x00422ded) | none |
| 0x100 | GF_BACKSPIN_ARMED (flight); GF_SEEK_PRO_SHOP (walk) | flight: on the next landing the ball direction is reversed. Walk: heading to a pro shop (kind 8) | landing: `xor 0x80000000` on direction +0xe0 and clear (0x0042cf3d..0x0042cf5d; trialShot 0x00422d4a..0x00422d69). Walk: set `or ah, 1` 0x0042a520 after nearestPlaced(8) 0x0042a4b8 within 7 / 5 tiles (0x0042a4cf..0x0042a4e8), cleared 0x0042a607 / 0x0042a61c | none |
| 0x400 | GF_BALL_IN_PLAY | the golfer has a ball at rest in play on the current hole (first shot of the hole done); cleared at hole end | set with bit 0x1 cleared when a stopped ball is on neither water nor a blocked tile (`and al, 0xfe; or ah, 4` 0x0042da20..0x0042da25), when a water drop moved the ball (0x0042d996), and when a hurried golfer's (0x4000) swing step reaches 0x20 (0x0042c584..0x0042c5a1). Cleared only by matchUpdate 0x004277a5. Readers order the pair on the tee: a golfer whose partner lacks the bit waits for it (0x004292d0..0x004292e5), the odd partner steps up only when it has the bit (`test esi, 0x400` 0x0042ae17), and golfers ahead with the bit and more strokes block a tee shot (`test ch, 4` 0x0042c1cd) | none |
| 0x800 | GF_STEPPED_ASIDE | set when the golfer's walk target is offset half a tile behind its partner on the tee (0x0042a79d, 0x0042a80f) and at swing step 2 when it turns 90 degrees (`or ah, 8` 0x0042c3fd, facing += 2 at 0x0042c3e5); cleared with 0x1000 when its ball lies still and it walks to it (`and 0xffffe7ff` 0x0042bcaf). Only reader: with strokes > 0 it suppresses the walk-through-rough complaint (`test ah, 8` 0x0042b4c7). What the state stands for beyond these two setters is not established | none |
| 0x1000 | GF_HELD_UP | blocked by four or more golfers ahead on the same hole; the second time it happens the golfer complains | crowd branch: when the bit is clear it is set (0x0042b5cf, reached from `je` 0x0042b2a9); when set, thought 0x15 ('tired of waiting', 0x4e3600) and fatigue +0xaa + 1 (0x0042b2b3..0x0042b2c0); then wait -32..-95 (0x0042b5d8..). Also makes the golfer look for a bench (test 0x0042a2d1). Cleared at the bench (0x0042a952) and with 0x800 (0x0042bcaf) | none |
| 0x2000 | GF_SEEK_REFRESHMENT | heading to the snack object (kind 7) because hunger +0xa6 or thirst +0xa8 passed its threshold | set 0x0042a26e after nearestPlaced(7) 0x0042a23a within 10 / 8 tiles (`and 0x2000; or ah, 0x80; shr 0xc` 0x0042a24f..0x0042a261), cleared 0x0042a360 / when both meters are low (updateGolfers+0x1995). It also lowers the hunger threshold by 4 (updateGolfers+0x17f2) and exempts the golfer from the collision scan (mask 0x21002000 at 0x0042b042). Arrival: thought 0x12 (snack text 0x4e2de4), hunger and thirst zeroed, +5 income (updateGolfers+0x203d..0x20bf) | none |
| 0x4000 | GF_HURRIED | told to keep moving: by a marshal (walker kind -3, whose caption is the 'keep it moving' pair 0x4c6564 / 0x4c6548, section 15) or, at difficulty 0, after a long crowd wait | set by updateWalkers `or ah, 0x40` 0x00403312 (action 0xfd) and updateGolfers 0x0042b61b (difficulty 0, wait -100..-127). Effects: one more step unit (updateGolfers+0x2e80), no partner wait (L24 = 0, updateGolfers+0x13ac), skips the crowd test (`test ah, 0x60` 0x0042b29d), steps up to the ball at once (test 0x4200 at 0x0042c145), shortens the swing (0x0042c584..0x0042c5a1), drawQueuedSprite appends '!' (0x004c4e60) to the name label (0x00462d3d..0x00462d6d). Cleared at hole end 0x004277a5 | none |
| 0x8000 | GF_IN_CART | riding in the cart this step (only golfers with 0x10000) | cleared every tick (`and ah, 0x7f` 0x00429158, old value kept in a local), set 0x0042b941 / 0x0042b995 on cart-path tiles or while strokes <= 1, cleared on tile types 0 / 1 or near the target (0x0042b9c2). While set: step speed = cart level * 4 + 8 (updateGolfers+0x2ff0), fatigue capped at 0x28, engine sound 0x31 on the rising edge (updateGolfers+0x301f); draw: walk frame base 0xe6 (`test ch, 0x80` 0x00414e34) | SMSG GOLFER_IN_CART 0x8000: confirmed. The U-1887 disagreement dissolves: 0x10000 is the persistent 'rides' property (set at arrival 0x00421f82, read by the bridge text 0x0046b5fe), 0x8000 the per-step 'in the cart now' state |
| 0x20000 | GF_ALT_REACTION | selects the second animation bank of the pleased / annoyed reactions and of one thought sound | draw: state 0xc base 0x1e or 0xb4 (0x00414f54..0x00414f6a), state 0xd base 0xbe or 0xc8 (0x0041502a..0x00415041); at the end of a reaction cycle it is toggled (`xor` 0x00415008 / 0x004150e2). emitGolferThought adds 0x14 to sound 0xd2 + n (0x00467c58..0x00467c88). Set at 0x00409569, 0x0045a05c (both of a pair), 0x004298a8 (random, leaving golfer) and 0x0042d793 (bad lie); cleared when the golfer steps up (0x0042c3c8). pairGolfersWithStory keeps a story past the happy-endings limit when it is set (0x0045ee0e) | SMSG GOLFER_ALT_REACTION: confirmed |
| 0x40000 | GF_BALL_MOVING | the golfer's ball is in motion | set at the strike, state 5 (`or ecx, ebx` 0x0042c501, ebx = 0x40000 at 0x0042c4c5); cleared when speed +0xe4 is 0 (0x004290f9), when holed (0x0042cd59) and at rest (0x0042d3a5). While set the flight code runs even when the golfer waits (0x00429120) and the story-pair snapshot keeps its slot (updateGolfers+0xd0) | SMSG GOLFER_BALL_MOVING: confirmed |
| 0x80000 | GF_SLOW_STEP | this step moved less than 0x1e world units | set / cleared from the step length (0x0042bac5 / 0x0042bacd); draw: the walking frame advances by 1 instead of 2 (0x00414e62..0x00414e70) | SMSG GOLFER_SLOW_WALK: confirmed |
| 0x200000 | GF_STORY_ADVANCED_HOLE | the pair's story advanced on this hole | set on golfer and partner after advanceStory(g, 0) 0x00428cc8 (0x00428cd6 / 0x00428cf8); the advance gate requires it clear (0x00428b58..); cleared at hole end 0x004277a5 | SMSG GOLFER_STORY_ADVANCED 0x200000: confirmed |
| 0x400000 | GF_PERFECT_SHOT | prepareShot judged the contact perfect: thought 0x28 at the strike and a ball trail is drawn | set 0x004250fd (random above |spin| / 512 + 0x200) and 0x00426178 (skill byte +0xf8 >= random); cleared 0x00424dee. Strike: sound 0xbd, thought 0x28 (exclamations 0x4e3158..0x4e3108), thought timer 3 (0x0042c47a..0x0042c49c). mainLoop draws the trail from g_ballTrailX / Y 0x567b34 / 0x567d94 only when set (`test edx, 0x400000` 0x004157cf..0x00415806). Also prevents the swing replay (0x00414c09) | SMSG GOLFER_BALL_TRAIL: confirmed |
| 0x800000 | GF_STORY_EVER_ADVANCED | set on golfer and partner by every advanceStory (0x00466416 / 0x00466438); no reader and no clearer outside whole-record clears: write-only | none |
| 0x1000000 | GF_UNUSED_THIRST_LOW (dead) | no instruction sets it (every `or ..., 0x1000000` in .text, 0x00420b36 / 0x0042141b, targets g_flags 0x0059e7b8). Its two readers would lower the thirst threshold from 12 to 8 (0x0042a1f9) and exempt the golfer from the collision scan (0x0042b042); with the bit always clear both are inert | none |
| 0x2000000 | GF_SEEK_BENCH | heading to a rest tile because of fatigue | set 0x0042a350 when findNearestTargetTile 0x0040de70 finds a tile within 4 / 2 (hysteresis, test 0x0042a2fd), cleared 0x0042a390. Arrival at such a tile (target -2): state 0x11, thought 0x1b ('this bench is comfortable', 0x4e2da4), clears 0x1000 (0x0042a944..0x0042a955) | none |
| 0x4000000 | GF_BALL_WASHED | the ball was washed on this hole | set 0x0042aae3 at a kind-3 object together with state 0x13 (0x0042aad5) and thought 0x29 ('hit it straight' / 'clean and shiny', 0x4e30c8 / 0x4e30b4); blocks a second visit (updateGolfers+0x19cd); cleared when the ball stops on a tile type other than 2 (0x0042d3ea) and at hole end (0x004277a5). prepareShot divides the spin error by 3 when set, kind 0x20 golfers excepted (0x00424dad..0x00424ddd) | none |
| 0x8000000 | GF_ANIM_REPLAY | animation replay: in the swing states the frame counter runs back to 0 before the bit clears (0x00414b9d..0x00414bc3), set at frame 3 by random for clubs <= 3 when 0x400000 is clear (0x00414be0..0x00414c15); in states 0xc / 0xd it marks the second reaction cycle (0x00414fe1..0x00415008). Cleared on a frame-base change outside 0xc / 0xd (0x00415353). What the replay looks like (a practice waggle) needs a render | none |
| 0x10000000 | GF_EXACT_AIM | target +0xcc / +0xd0 holds an exact world point (stored >> 10) instead of a tile, so readers drop the +0x200 tile-centre offset | prepareShot clears it 0x004242bb and sets it 0x00424434 on the explicit-target branch; mainLoop sets it for the player's aimed shot (`or byte [+0x13], 0x10` 0x0041b331) and converts without the centre offset when set (0x0041b376..0x0041b394); updateGolfers' debug shot line the same (0x004291c6) | SMSG GOLFER_EXACT_AIM: confirmed |
| 0x40000000 | GF_ROUGH_STEP_PENDING | one step was taken across poor walking terrain; the next such step emits the complaint | set 0x0042b528, cleared 0x0042b539; when already set and the last thought is not 0xa, thought 0xa ('must I walk through ...', 0x4e369c) is emitted (0x0042b506..0x0042b51e). Path tiles, attribute <= 1, odd facing and strokes > 0 with 0x800 reset or skip it | none |

Not reopened: 0x200 (player-golfer mark), 0x10000 (rides), 0x100000 (story paired), 0x20000000 (left course),
0x80000000 (membership request). SMSG names 0x100000 GOLFER_STORY_LEAD and 0x200 GOLFER_PRO_MATCH; neither was
checked here.

Single measurement for the two partial bits: a per-tick trace of +0x10 for one pair through a tee wait and a swing
(course_season) to see when 0x800 is set relative to the queue and the shot; a frame capture of a club <= 3 swing with
0x8000000 set for the replay.

---

## 2. +0x19 bits 1 and 2 (U-0010)

Established: bits 0..2 are the three golf talents, in order length, accuracy, imagination.

Proposed: TALENT_LENGTH 0x1, TALENT_ACCURACY 0x2, TALENT_IMAGINATION 0x4 (on `prefs`, which becomes `talents`).

Evidence:
- drawGolferInfoPanel prints bit i with string table 0x004c2858: 0x004c3ed8 'length', 0x004c3ecc 'accuracy',
  0x004c3ec0 'imagination' (loop 0x0045c9dc..0x0045ca7e, `shl edx, cl; test eax, edx` 0x0045c9fb).
- buildGolferComment's hole verdict (thought 0x13): bit 0x1 selects 0x100 -> 'my length skill helps' 0x004e2ae0, bit
  0x2 selects 0x200 -> 'rewards my accuracy' 0x004e2b04, bit 0x4 selects 0x400 -> 'imaginative shots' 0x004e2b24
  (0x0046c37f..0x0046c3e7).
- Effects: bit 0 adds 50 to golferShotReach (S10.8); bit 1 halves the slice / hook spin threshold (0x00425c2b, section
  1); bit 1 gates the pro-shop visit (0x0042a482), bit 2 the putting-green visit (0x0042a55d); bits pick the strike
  sound 0xc1 / 0xbf / 0xc0 when clear (0x0042c454..0x0042c475) and the swing frame base for male types (0x32 / 0x37,
  0x00414b19..0x00414b31).

SMSG TALENT_LENGTH 1 / ACCURACY 2 / IMAGINATION 4: confirmed.

STATUS: resolved

---

## 3. +0x1b (U-0011)

Established: the shot's danger rating as prepareShot judged the landing area: 0 = an easy shot, 6 = neutral, 10 / 20 =
a shot past hazards. The reaction when the ball stops depends on it.

Proposed name: shotDanger (SMSG: shotDifficulty).

Evidence:
- First value: the hazard weight sum over the eight landing cells (tile attribute +0x22 times (k + 1) / 2,
  0x0042498d..0x004249a5) divided by n + 3, + 4 in one case, 0 on a green (tile type 1), capped at 10
  (0x004249ee..0x00424a3b).
- Then rewritten: value <= Random(4) + 2 * difficulty with power > 0x64 on a safe lie: thought 4 ('looks pretty easy',
  0x4e3a60) and 0 (0x00425a71..0x00425aac). Value > Random(5) + difficulty + 6: thought 5 / 0x25 / 0x26 ('watch out for
  the ...', 0x4e3988..) or 0x1f ('a ton of ...' when >= 0x18), then 10 or 20 (0x00425ab8..0x00425b52). Else 6
  (0x00425b5a).
- Ball at rest: on a fairway-class lie, value > 8 and the ball nearer the pin: state 0xc and thought 1 ('I rock'
  family) (updateGolfers+0x4c07..0x4cb7 = 0x0042d5e7..0x0042d697, store 0x0042d673); on a worse lie, value <
  difficulty + 3 and no tree hit: state 0xd and thought 2 (0x0042d6a6..0x0042d6db). scanShotArea uses 200 / value
  (0x00409849).

STATUS: resolved

---

## 4. +0x1d activity state and +0x20 swing step (U-0012)

Established: the state values, by their setters and by mainLoop's frame selection 0x00414969..0x004155e1 (dword table
0x0053f3e8[base + body] holds frame counts; body = ebx from the type's look bytes, 0x00414989..0x00414abe).

| value | proposed enum | meaning | setter / draw evidence |
|---|---|---|---|
| 0..4 | GA_SWING_0..GA_SWING_4 | backswing: state = clamp(+0x20 - 3, 0, 6) (0x0042c40d..0x0042c42d); 4 and 5 hold +0x20 back while the frame is in the first 5/8 or last frame (0x00414c7f / 0x00414c9c); 0 is also the putting-green practice stroke with club 0xd (0x0042ab63) | frame base 0x28; 0x32 / 0x37 for male types without accuracy / imagination (0x00414b19..0x00414b31); 0x50 for clubs above 6 (8 for lob shots, 0x00414b39..0x00414b5a); 0x5a for the putter 0xd (0x00414b7b) |
| 5 | GA_STRIKE | club meets ball: strike sound, 0x40000 set, thought 0x28 when 0x400000 (0x0042c447..0x0042c501) | same bases |
| 6 | GA_WATCH_FLIGHT | follow-through watching the ball until it is 5 (3 when curving) tiles away (0x00414caf..0x00414ced) | base 0xaa; 0xa0 slice, 0x96 hook (section 1) |
| 7..0xa | GA_WALK_0..GA_WALK_3 | walking cycle: each step sets 7, increments, wraps 0xa -> 7 (0x0042bc58..0x0042bc6e) | base 0 (walk), 0xd2 when fatigue +0xaa > 0xa0, 0xe6 in the cart (0x00414e13..0x00414e39); 1 frame per tick under GF_SLOW_STEP |
| 0xb | GA_STAND | standing: arrival at a target (0x0042a890), every wait (0x0042b624, 0x0042b245, ...) | base 0xa (0x64 holding the putter); idle variant base 0x14 with +0x9e = -2 (0x00414ed8..0x00414f18) |
| 0xc | GA_PLEASED | good-result reaction (0x0042d673, 0x00409595, 0x0041e7a7) | base 0x1e / 0xb4 (GF_ALT_REACTION) |
| 0xd | GA_ANNOYED | bad-result reaction: bad lie, penalty, leaving in anger (0x0042d6db, 0x0042d9be, 0x004297df) | base 0xbe / 0xc8 |
| 0xe | GA_TALK | talking: emitGolferThought sets it (0x0046828e); back to 0xb after the sequence (0x00415150) | base 0x6e, counts 0x0053f5a0 |
| 0x10 | GA_ADDRESS | stepping up to the ball: position = ball (0x0042c39c..0x0042c3bc); the sequence end sets +0x20 = 2 (0x00415306) | base 0x78, 0x82 for clubs above 6, 0x8c putter (0x004152a6..0x004152c4) |
| 0x11 | GA_SIT_DOWN | at a rest tile, with thought 0x1b (0x0042a944); becomes 0x12 at sequence end (0x00415259) | base 0x3c |
| 0x12 | GA_SEATED | sitting until the wait passes 12 - k, then the reversed sequence and back to 0xb at the tile centre (0x0041516b..0x0041520d) | base 0x46, then 0x3c |
| 0x13 | GA_WASH_BALL | at a kind-3 object with thought 0x29 (0x0042aad5) | base 0xdc, counts 0x0053f758 |

+0x20, proposed `swingStep`: 1 when a shot is taken (0x0042af93, 0x0042c0b6), + 1 per tick up to 0x78 driving the
swing states (0x0042c40d..0x0042c440), 2 at the end of the address sequence (0x00415306) which turns the golfer 90
degrees and sets 0x800 (0x0042c3d8..0x0042c406), 0 when the ball lies still (updateGolfers+0x49b9) or for a hurried
golfer at 0x20 (0x0042c5a1); 0 means no shot sequence.

SMSG ACTIVITY_* list: swing 0 / strike 5 / follow-through 6 / pleased 0xc / annoyed 0xd / talk 0xe / step up 0x10 /
sit down 0x11 / get up 0x12 / wash ball 0x13 confirmed; ACTIVITY_IDLE 7..10 and ACTIVITY_WALK 11 refuted: the walking
step writes 7..0xa (0x0042bc66 / 0x0042bc6e) and arrival writes 0xb (0x0042a890).

Open: which sprite sheet each frame base 0x00..0xe6 indexes (the path in U-0012). Measurement: dump the frame-count
table 0x0053f3e8 and match each base to the sheets loadWorldAssets loads.

STATUS: partial (values and +0x20 resolved; base-to-sheet mapping open)

---

## 5. +0x36 (U-0013)

Established: a signed form / momentum counter of special golfers (kind byte +0x18 != 0: pros, the player's character,
story persons). It accumulates thought mood deltas of one sign, restarts on a sign change, decays one step toward 0 per
hole; positive form lengthens shots, negative form adds spin error.

Proposed name: form.

Evidence:
- emitGolferThought, only when +0x18 != 0 (0x004684a0..0x004684ac): if sign(-form) == sign(delta) form = 0, else form
  += delta (0x004684b2..0x004684d9); for thought kinds 2 / 3 / 0xc / 0xd (bad lie, water, tree) a form below the delta
  is reset to 1 (0x004684e9..0x00468519).
- matchUpdate: form -= sign(form) at hole end (0x004288fe..0x00428916); leaving in anger stores -3 (0x0042982b,
  0x0042b7f7).
- rateTile: form > 0 adds clamp(form, 0, 3) * v / 24 to the reach value (0x004225f5..0x0042261b).
- prepareShot: form < 2 halves a random spread (0x00424c6b..0x00424c7b); form < 0 adds clamp(-form, 0, 3) * spin to
  the spin term (0x00424d13..0x00424d32); a third branch uses form - 3 (0x00424f86).

SMSG name `attitude`: consistent.

STATUS: resolved

---

## 6. +0xae values 4 and 5 (U-0014)

Established: no instruction writes 4 or 5. All 30 references to displacement 0x579566 were listed (dword scan of
the image finds the same 30 sites, no table entry); the 20 writes store 0 (0x0040f4fb / 0x0040f502 di = 0;
0x0045df12; 0x0045ea0a / 0x0045eba1 / 0x0045ed26 si zeroed at 0x0045e9e8 / 0x0045eb86 / 0x0045ed0b; 0x0045ee37) or 2 /
3 / 1 (0x0045ee6e / 0x0045ee8e / 0x0045eee1). No pointer-relative `word [reg + 0xae]` store exists in .text. The only
other way a record gets a value is a whole-record copy of another record or the .sve load, so arms 4 / 5 of the
switches 0x004095dc / 0x0046c874 and the tests 0x00469f22 / 0x0046b6ab are reached only from a save file holding 4 / 5.

Proposed: PAIR_REL_UNUSED4, PAIR_REL_UNUSED5 (dead arms); field name `rapport` (SMSG) is consistent with the writers
(compatibility and sex tests in pairGolfersWithStory).

STATUS: resolved (dead in v1.03)

---

## 7. Synthetic golfer record 154 (U-0017)

Established: no game action selects it. The block 0x0041353d..0x00413908 is mainLoop phase P3 (port: Ph_0041353d,
called unconditionally each frame in `tick.cpp` run()). It acts when the hole under construction, index
g_holesPlusOne 0x005685f0, is <= 18 and has a tee (+0x08 of the hole record, 0x00413556) and a pin (+0x18,
0x00413564). For esi = 2 and 3 (start 0x00413574, `cmp esi, 4; jl` 0x004138f5..0x004138fc) it clears record 154
(0x00413594..0x004135a6), sets its talents to 3 / 7 (jump table 0x004216d4, cases 2 / 3 at 0x004135d9 / 0x004135ed; the
6 / 5 cases are unreachable from this start value) and a line colour, places it at the tee, then calls prepareShot(154,
0, -1, 0, 0) with 0x005a9cc4 = 2 (0x0041368e..0x004136a5) shot after shot until the target is the pin tile
(0x004138c9..0x004138db), storing each target in 0x00542dfc / 0x00542e24 and drawing a shadow line and a coloured line
per shot with drawMapLine 0x004493d0 (0x004137fe, 0x0041382f). After both passes it sets g_flags bit 0x40000
(0x00413902..0x00413908); while that bit is set the cached targets are replayed instead of simulated (0x00413682).

Meaning: the hole-design preview lines drawn while a hole is being laid out (two simulated golfer profiles).

Proposed: SGB_GOLFER_REC_HOLE_PREVIEW = 154; g_flags 0x40000 = GF_HOLE_PREVIEW_CACHED.

STATUS: resolved

---

## 8. g_playerGolfer store at 0x0042bfac (U-0164)

Established: the golfer stored there always carries flag 0x200. The store block 0x0042bf95..0x0042bfc3 is entered by
fall-through and by the jumps 0x0042be57 / 0x0042bea6 / 0x0042bec0 / 0x0042bece / 0x0042bede, all inside
0x0042be08..0x0042bf94, which is reached only past `test ah, 2; je 0x42bfd7` at 0x0042bdff..0x0042be02 (bit 0x200).
No other jump targets 0x0042be08..0x0042bf95 (linear sweep of .text) and no dword of the image points into it
(dwscan). The store also requires +0xcc == -1 (0x0042bf95).

STATUS: resolved

---

## 9. Golfer type records 80..82 (U-0113)

Established: every writer of golfer +0xb6 was traced. Literals: 0x4c (0x0040f2e1), 0x4d / 0x4e / 0x4f (0x0045eace /
0x0045ec53 / 0x0045e91e), 0 (0x00403b66, 0x00415a9b, 0x00436170, 0x0045f20a). Registers: 0x0040f4bd di = 0 (0x0040f495);
0x00421d04 Random(0x4b) + 1 = 1..75 (0x00421cf6..0x00421d02); 0x0046caa7 cx = 0 or 0x4c (`neg; sbb; and ecx, 0x4c`
0x0046ca89..0x0046ca9a); 0x00403e7f stores si into record 153 (drawFlyingBall; si not traced, zeroed at 0x00403dda before a loop). loadThemeFile's type argument
is 0x4c..0x4f at every literal call (0x004659ac..0x004659d6, 0x004662d0). Not followed to the end: loadGolfPro
0x0046cf02 (cx from the local [esp + 0x10], loop 0x0046cd06..0x0046cd0e), showCharacterEditor's type argument
(0x00438682 / 0x004395f8, callers pass 0 or the type word of an existing golfer, 0x0041d93f), customizeCharacter's
loadThemeFile call 0x0040f32a (register argument). No fixed-address reference into 0x004e0f88..0x004e1617.

Measurement: resolve loadGolfPro's [esp + 0x10] at 0x0046cee0 (decompile 0x0046c970), or a write watch on +0xb6 for
values 0x50..0x52 over the canonical scenarios.

STATUS: partial

---

## 10. Golfer type demographics bit 7 (U-0114)

Established: bit 7 set = female.
- The character editor's Gender button (id 17, tooltip 'Gender' 0x004c8598) toggles it (`xor bl, 0x80` 0x00439d2b).
  Button ids map to tooltips by id - 8 (`add eax, -8` 0x00439624, table 0x0043a368) and to actions by id (table
  0x0043a39c).
- typeBit7Clear 0x0046c940 returns !bit7 (`not eax; shr eax, 7` 0x0046c963). Pronouns: updateGolfers picks 'his'
  0x004c4f94 when it returns non-zero, 'her' 0x004c4f90 otherwise (0x004294a2..0x004294b3; the same at 0x00429524,
  0x00429711, narrateShot 0x0040867a / 0x00408725). Thought 0x24 gets typeBit7Clear(k) as argument (updateGolfers+0x282b)
  and prints the 'that guy' text 0x004e3180 for non-zero, the 'she' text 0x004e3164 for zero (0x0046b324..0x0046b334).
- The editor background is 0x004c86e4 (male file name) when clear (0x00439d43..0x00439d6a).

Proposed: SGB_GTYPE_DEMO_FEMALE 0x80 (already the model's name; now evidenced). SMSG GOLFER_TYPE_FEMALE: confirmed.

STATUS: resolved

---

## 11. Golfer type look bytes (U-0115)

Established through the editor buttons (action table 0x0043a39c, ids 10..16; tooltip table 0x0043a368):

| byte | id / tooltip | editor action | proposed name |
|---|---|---|---|
| +0x22 | 12 'Select face' 0x004c85d0 | cycles 0..0x13 with wrap (0x00439ba1..0x00439bb3) and loads +0x27 / +0x28 defaults from a table (0x00439be9 / 0x00439bef) | face |
| +0x23 high nibble | 10 'Body type' 0x004c85e8 | +-1 mod 4 into bits 4..5 (0x00439b0d..0x00439b57) | body_type |
| +0x24 | 13 'Shirt Color' 0x004c85c4 | mod 10 (0x00439bfe..0x00439c26) | shirt_color |
| +0x25 | 14 'Pants Color' 0x004c85b8 | mod 10 (0x00439c43..0x00439c6b) | pants_color |
| +0x28 | 15 'Hair Color' 0x004c85ac | (0x00439c88..0x00439cb0) | hair_color |
| +0x27 | 16 'Skin Tone' 0x004c85a0 | mod 4 (0x00439ccd..0x00439cfc) | skin_tone |
| custom bit 3 | 11 'Adult/child' 0x004c85dc | toggle (section 12) | |

Every action also sets custom bit 0x80 (edited). composeGolferSprite adds 0x8b to +0x23 low nibble, +0x24, +0x25,
+0x26, +0x27, +0x28 (0x004625a0..0x004625cd), so these are palette-entry offsets; for roster pros (kind 0x20) it takes
them from the pro record +0x21 skin, +0x22 low nibble, +0x23 shirt, +0x24 pants and forces +0x26 = 4
(0x004624f5..0x0046253d). The body index of the sprite tables is (+0x23 >> 4 & 3) + 5 for edited types
(0x004149e7..0x004149f3, 0x00414a39..0x00414a42).

Not established: +0x23 low nibble and +0x26, colour slots no editor button changes. Measurement: render one golfer with
each of those two bytes changed (composeGolferSprite on a fixture).

SMSG GolferType names head / appearance / shirtColor / pantsColor / extraTone / skinTone / hairColor: consistent for
+0x22, +0x24, +0x25, +0x27, +0x28.

STATUS: partial

---

## 12. Golfer type custom dword bit 3 (U-0116)

Established: bit 3 = junior (child). The 'Adult/child' button (id 11) toggles it (`xor edx, 8` 0x00439b7b); the editor
appends ' Jr.' (0x004c86dc) to the name when it is set (0x00438ae8..0x00438b1c). mainLoop draws the golfer with sprite
argument 3 instead of 4 (0x0041554a..0x00415560, call 0x00462a30); drawThoughtBubble draws an extra image and moves the
bubble colour index by 4 (0x0045c30a..0x0045c345).

Proposed: SGB_GTYPE_CUSTOM_JUNIOR 0x08. SMSG TYPE_JUNIOR 8: confirmed.

STATUS: resolved

---

## 13. Walker kind >= 0 (U-0110)

Established: no code path creates one. The only kind writer is spawnWalker `mov [esi + 0x585863], dl` 0x00402a02 from
its argument; its two callers pass -2 - choice / 3 (`mov ecx, 0xfffffffe` 0x0040ab3e, `sub ecx, edx` 0x0040ab64,
choice >= 0) and -6 (`push -6` 0x004720b5). Every pointer base into the walker table (0x0040297f, 0x004036c1,
0x00416e4a, 0x00417892, 0x0041eff5, 0x00427731, 0x00431628, 0x00437153, 0x004421ca, 0x00456c1c) was read: none
stores into +0x13 (0x00431628 / 0x004421ca are block clears to 0). Only a loaded save could carry a kind >= 0, so the
free branch 0x00402a5c and matchUpdate's flag-0x02 store 0x00427744 are dead for game-created walkers.

Remaining check (not done): golf_v100_clean.exe for a v1.00 writer (re/versions).

STATUS: resolved (dead in v1.03)

---

## 14. Walker flags 0x10 and 0x02 (U-0111)

Established: flag 0x10 has no setter: the direct writers of +0x12 are 0x004029f5 (1), 0x00402a6f / 0x0040358d /
0x00436d90 (0) and `or byte [+0x12], 8` 0x0040ac18; the pointer write 0x00427744 ors 2; no other pointer base stores
into +0x12 (section 13). Flag 0x02 is written only at 0x00427744 and no instruction tests it alone, so it is
write-only. Its draw side (section 15) shows what 0x10 was for: a quitting employee.

Proposed: SGB_WALKER_F_QUITTING 0x10 (unreachable), SGB_WALKER_F_MATCH_DONE 0x02 (write-only).

STATUS: resolved

---

## 15. Walker actions and the draw table (U-0112)

Established: mainLoop draws a speech caption over a walker while its timer +0x15 is 1..7 and zoom > 2
(0x00416e4a..0x00416ea6): index = action + 7 (0x00416eac..0x00416eb6), byte table 0x00421740 (43 bytes: 0, 1, 2, 3,
4, 5, then 7 x 36, then 6), jump table 0x00421720.

| action | index -> case | caption (paraphrased, string) | proposed |
|---|---|---|---|
| -7 (0xf9) | 0 -> 0x00416fe0 | 'time to go home' to a male / 'calm down' to a female target (0x4c652c / 0x4c6510), sex from typeBit7Clear of target golfer +0x20 | WALKER_ACT_ESCORT_OUT |
| -6 (0xfa) | 1 -> 0x00417021 | groundskeeper grumbling about divots (0x4c64ec) | WALKER_ACT_FIX_DIVOT |
| -5 (0xfb) | 2 -> 0x00417043 | drink offer (0x4c64d8) | WALKER_ACT_SELL_DRINK |
| -4 (0xfc) | 3 -> 0x0041701a | groundskeeper grumbling about dandelions (0x4c64fc) | WALKER_ACT_WEED |
| -3 (0xfd) | 4 -> 0x00416fa0 | 'keep it moving' / 'don't dawdle' (0x4c6564 / 0x4c6548) | WALKER_ACT_HURRY (sets golfer GF_HURRIED, 0x00403312) |
| -2 (0xfe) | 5 -> 0x00416f60 | friendly greeting to buddy / missy (0x4c6594 / 0x4c657c) | WALKER_ACT_GREET |
| 0x23 | 6 -> 0x00416ecb | one of four job complaints chosen by (date + i) / 100 & 3 (0x4c65f0, 0x4c65d0, 0x4c65bc, 0x4c65a8) | WALKER_ACT_QUITTING |
| other | 7 -> 0x00417068 | no caption | |

So the staff kinds are: -2 greeter, -3 marshal (the 0xf9 escort for a golfer who left in anger is its expert form,
0x004032e7..0x00403307, mood -11), -4 groundskeeper, -5 drinks vendor. Action 0x23 is set only while flag 0x10
(0x0040355a..0x00403561), which nothing sets, so the complaint captions are unreachable in v1.03.

STATUS: resolved

---

## 16. Section 5 of golfer_record.md (open byte ranges)

All rows are covered above: +0x10 (section 1), +0x19 bits 1 / 2 (2), +0x1b (3), +0x1d / +0x20 (4), +0x36 (5), +0xae
4 / 5 (6), record 154 (7).

Extra findings for the field map (not in the list, same evidence standard):
- +0xa6 = hunger (thought 0xf 'getting hungry' 0x4e2e80 at the 0x10 step, updateGolfers+0x689), +0xa8 = thirst
  (thought 0xe 'thirsty' 0x4e2e9c, updateGolfers+0x6d9), +0xaa = fatigue (thought 0x1a 'getting tired' 0x4e2e4c at
  >= 0xa0, updateGolfers+0x3232; tired walk base 0xd2). All three are zeroed by the kind-7 snack object
  (updateGolfers+0x204d / +0x2054) or a bench (fatigue).
- Placed-object kinds named by their arrival thoughts: 3 ball washer (0x29), 6 putting green (0x35), 7 snack bar (0x12),
  8 pro shop (0x34), 0xa driving range (0x33). `port/src/sim/tick_golfers.inc` comments call 6 / 8 / 0xa 'snack bar',
  'drinks stand', 'restrooms' and 7 'clubhouse' (with matching kGw* tags); the thoughts disagree.
