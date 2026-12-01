// Golfers, walkers, animals and habitats (see portsim/sim/golfers.h). Phase 3.3 + 3.6, written from the specification
// (analysis notes, hook sources as reading reference, vector corpus); no original address or code.
#include "portsim/sim/golfers.h"

#include <algorithm>
#include <cstdlib>
#include <initializer_list>
#include <utility>

#include "portsim/arith.h"
#include "portsim/ptr.h"
#include "portsim/registry_list.h"
#include "portsim/sim/bridge.h"
#include "portsim/sim/gfx.h"
#include "portsim/sim/tiles.h"
#include "portsim/sim/util.h"

namespace portsim {

// initGolferState.phantomStory (P32F, play-test 14 item 12): the golfers initGolferState seeds on every hole (after each tournament,
// through resetGolferState) and the two stepCourseEditQueue places on a new hole come from updateMembership, which zeroes the whole
// record, and never pass through pairGolfersWithStory: their story id is 0 (a real story) with no story-owner flag, so the info panel
// offers that story and a Next Chapter button that mainLoop never acts on. Fixed (0): those golfers get story id -1, as
// pairGolfersWithStory's first writes give every pair. Outside the unnamed namespace: terrain_course.cpp reads it too.
int g_defect_phantom_story = 1;

namespace {
// Negative controls: mode 0 is the correct body.
//   appendPairTrackPoint 1 = point 0 also takes the ball position, 2 = count stops at 32
//   addGolferPair        1 = partner snapshot of the golfer itself, 2 = count left unchanged
//   resetGolfer          1 = hole byte kept, 2 = dedication tile_y freed instead of tile_x
//   golferAge            1 = bit 2 adds 40
//   typeBit7Clear        1 = tests bit 6
//   appendEndearment     1 = phrases 1 and 2 swapped
//   appendWalkerName     1 = the two table strings in the other order, 2 = flag bit 2 instead of bit 3
//   spawnVipResident     1 = row and column swapped, 2 = sprite base 0x14d, 3 = (cellSearchBound off) gives up with one free cell
//   spawnWalker          1 = direction without the -2, 2 = start offset 0x400
//   addHabitatSlot       1 = state -10, 2 = link 0
//   updateVipResident    1 = on screen the frame never wraps, 2 = the wait is not counted down,
//                        3 = (zeroFrameCount off) returns for a frame count of 1 too
//   updateVipResidents   1 = the last record skipped
//   placeHabitat         1 = only flag bit 0x20 cleared (mask 0xdf), 2 = (clusterLoopBound off) skips the loop for slot 126 too
//   updateWalkers        1 = a sale adds 3 to the cash, 2 = a leaving walker moves at speed 4,
//                        3 = the walking sequence wraps after 9
//   initGolferState      1 = one golfer per open hole
//   addGolferToTable     1 = speed / 4, 2 = the forced event bit 0 is not cleared
//   loadGolfPro          1 = sets flag 0x100000 instead of 0x200000, 2 = (divideAndRejectGuard off) gives up when 4 - difficulty is 1, 3 = (negativeWindowBound off) gives up when the bound is 0
//   resetGolferState     1 = par 6 from length 0x271 (>= instead of >)
//   composeGolferSprite  1 = shirt_color / pants_color written swapped
int g_negctl_append_pair_track_point = 0;
int g_negctl_add_golfer_pair = 0;
int g_negctl_reset_golfer = 0;
int g_negctl_golfer_age = 0;
int g_negctl_type_bit7_clear = 0;
int g_negctl_append_endearment = 0;
int g_negctl_append_walker_name = 0;
int g_negctl_spawn_vip_resident = 0;
int g_negctl_spawn_walker = 0;
int g_negctl_add_habitat_slot = 0;
int g_negctl_update_vip_resident = 0;
int g_negctl_update_vip_residents = 0;
int g_negctl_place_habitat = 0;
int g_negctl_update_walkers = 0;
int g_negctl_init_golfer_state = 0;
int g_negctl_add_golfer_to_table = 0;
int g_negctl_load_golf_pro = 0;
int g_negctl_reset_golfer_state = 0;
int g_negctl_compose_golfer_sprite = 0;

// Compatibility switches (S6.4, profile `fixed`): 1 = the original (NoReturn / DivideError), 0 = a clean return.
int g_defect_cluster_loop_bound = 1;  // placeHabitat.clusterLoopBound (D8, D40a, D40b)
int g_defect_cell_search_bound = 1;   // spawnObject.cellSearchBound (D41)
int g_defect_pro_window_bound = 1;    // loadGolfPro.negativeWindowBound (D42c)
int g_defect_pro_divide_guard = 1;    // loadGolfPro.divideAndRejectGuard (D42a, D42b)
int g_defect_zero_frame_count = 1;    // placeAnimal.zeroFrameCount (D43)
// resetGolferState.singleHoleRecord (D44): the 18-iteration par loop indexes ONE hole record,
// g_holesPlusOne's, every time and applies its four thresholds twice. Fixed (0): hole records 1..18 once each, thresholds once.
int g_defect_reset_single_hole = 1;
int g_defect_walker_table_full = 1;   // spawnWalker.fullTable (D11)
// updateWalkers.cursorTargetOffGrid (P6A, 2026-11-03, Mariano's play-test): Gary Golf's walker (kind 0xfa) walks to the cursor
// tile while hole 1 has no par (updateWalkers+0x6db..updateWalkers+0x727), and screenToTile returns tiles past the 50 x 50 grid when the cursor
// is over the black void; pathStep then returns its unclamped direction (pathStep+0x2f, pathStep+0xdd..pathStep+0xf2) and he walks off
// the land. 0 = the cursor tile is clamped to 0..0x31 for that target, and every walker's position stays inside the grid.
int g_defect_walker_cursor_offgrid = 1;
// addGolferPair.departedHoldsTrack (P31D fix 4, G30 class b, log/roadmap/P31/P31D_notes.md): addGolferPair takes the first of the 16
// shot tracks whose golfer word is -1 and takes none when all 16 hold a golfer. updateGolfers frees a track only while it loops over
// that track's golfer, and the loop skips a golfer whose hole byte is 0 (left the course) or 0xff (a record reused for a golfer
// not yet arrived) before the free, so a golfer that leaves holding tracks keeps them for good (and a save carries them). Once all 16
// are held that way no shot is scanned: no narration, no narrated skill reward, no SimFoto. 0 = when no track is free, the first one
// held by a golfer record 0..0x97 whose hole byte is 0 or 0xff counts as free. With a free track, or every track's golfer on the
// course, nothing changes; no RNG draw, no saved state added.
int g_defect_departed_track = 1;
// loadGolfPro.fieldWalksOnly (P32D fix 10, play-test 14 item 10, class b, log/roadmap/P32/P32D_notes.md): a member who arrives
// while a Cart Garage is connected (g_activeObjectLevel[11] != 0) gets golfer flag bit 16 "may ride" (updateMembership), and so do
// both golfers of a story pair (pairGolfersWithStory); updateGolfers then puts a golfer with that bit in a cart (flag bit 15) on
// paths and for the way to the tee, at speed 4 * level + 8. loadGolfPro zeroes every record of the tournament field and both setters
// are skipped while a tournament runs, so the pros and the player's golfer always walk. 0 = loadGolfPro gives the field (pros and
// the player's golfer) bit 16 when a Cart Garage is connected, as members get it. No RNG draw, no saved state added.
int g_defect_field_walks = 1;

Ptr<Golfer> golfer(Ctx &c, int32_t g) { return state_arr(c, &GameState::g_golfers) + g; }
Ptr<ShotTrack> track(Ctx &c, int32_t p) { return state_arr(c, &GameState::g_storyPairs) + p; }
uint32_t &rng(Ctx &c) { return state_obj(c, &GameState::g_rng).field(&Random::state).ref(); }
uint32_t text_va(Ctx &c) { return state_va(c, &GameState::g_textBuffer); }

constexpr int32_t kTracks = static_cast<int32_t>(sizeof(GameState::g_storyPairs) / sizeof(ShotTrack));
constexpr int32_t kAnimals = static_cast<int32_t>(sizeof(GameState::g_vipResidents) / sizeof(VipResident));
constexpr int32_t kHabitats = static_cast<int32_t>(sizeof(GameState::g_habitatSlots) / sizeof(HabitatSlot));
constexpr int32_t kDedications =
    static_cast<int32_t>(sizeof(GameState::g_scenicDedications) / sizeof(ScenicDedication));

#include "golfers_glue.inc"
}  // namespace

// ------------------------------------------------------------------------------------------------ shot tracks
void append_pair_track_point(Ctx &ctx, int32_t p) {
  const Ptr<ShotTrack> t = track(ctx, p);
  const int32_t cnt = t.field(&ShotTrack::point_count).get();
  const Ptr<Golfer> g = golfer(ctx, t.field(&ShotTrack::golfer).get());
  const bool ball = cnt != 0 || SG_NEGCTL(g_negctl_append_pair_track_point) == 1;
  (t.field(&ShotTrack::point_x) + cnt).set(ball ? g.field(&Golfer::ball_x).get() : g.field(&Golfer::shot_start_x).get());
  (t.field(&ShotTrack::point_y) + cnt).set(ball ? g.field(&Golfer::ball_y).get() : g.field(&Golfer::shot_start_y).get());
  (t.field(&ShotTrack::point_z) + cnt).set(ball ? g.field(&Golfer::ball_z).get() : 0);
  const int32_t lim = SG_NEGCTL(g_negctl_append_pair_track_point) == 2 ? 0x20 : 0x1f;
  if (cnt < lim) t.field(&ShotTrack::point_count).set(static_cast<int16_t>(cnt + 1));
}

// P31D pictures only: SG_P31D_STAGE bit 11 runs the original track search whatever addGolferPair.departedHoldsTrack holds
static bool p31d_stage_original_tracks() {
  static const bool v = [] {
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4996)
#endif
    const char *e = std::getenv("SG_P31D_STAGE");
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
    return e != nullptr && (std::atoi(e) & 2048) != 0;
  }();
  return v;
}
void add_golfer_pair(Ctx &ctx, int32_t g) {
  int32_t slot = 0;
  while (slot < kTracks && track(ctx, slot).field(&ShotTrack::golfer).get() != -1) ++slot;
  if (slot >= kTracks) {   // every track holds a golfer: the original takes none
    if (SG_DEFECT(g_defect_departed_track) || p31d_stage_original_tracks()) return;
    // P31D fix 4 (addGolferPair.departedHoldsTrack at 0): the first track whose golfer is no longer on the course
    for (slot = 0; slot < kTracks; ++slot) {
      const int32_t h = track(ctx, slot).field(&ShotTrack::golfer).get();
      if (h < 0 || h >= 0x98) continue;
      const uint8_t hole = static_cast<uint8_t>(golfer(ctx, h).field(&Golfer::hole).get());
      if (hole == 0 || hole == 0xff) break;
    }
    if (slot >= kTracks) return;
  }
  const Ptr<ShotTrack> t = track(ctx, slot);
  const Ptr<Golfer> gr = golfer(ctx, g);
  t.field(&ShotTrack::golfer).set(static_cast<int16_t>(g));
  t.field(&ShotTrack::partner).set(gr.field(&Golfer::partner).get());
  if (SG_NEGCTL(g_negctl_add_golfer_pair) != 2) t.field(&ShotTrack::point_count).set(0);
  append_pair_track_point(ctx, slot);
  rep_movs(ctx.mem, t.field(&ShotTrack::golfer_snapshot).va(), gr.va(), sizeof(Golfer));
  const int32_t partner = SG_NEGCTL(g_negctl_add_golfer_pair) == 1 ? g : gr.field(&Golfer::partner).get();
  rep_movs(ctx.mem, t.field(&ShotTrack::partner_snapshot).va(), golfer(ctx, partner).va(), sizeof(Golfer));
}

// ------------------------------------------------------------------------------------------------ golfer leaves
void reset_golfer(Ctx &ctx, int32_t g) {
  const Ptr<Golfer> r = golfer(ctx, g);
  r.field(&Golfer::strokes).set(0);
  r.field(&Golfer::state).set(0);
  if (SG_NEGCTL(g_negctl_reset_golfer) != 1) r.field(&Golfer::hole).set(0);
  const int16_t type = r.field(&Golfer::type).get();
  const Ptr<ScenicDedication> d = state_arr(ctx, &GameState::g_scenicDedications);
  for (int32_t i = 0; i < kDedications; ++i) {
    if ((d + i).field(&ScenicDedication::golfer_type).get() != type) continue;
    if (SG_NEGCTL(g_negctl_reset_golfer) == 2)
      (d + i).field(&ScenicDedication::tile_y).set(-1);
    else
      (d + i).field(&ScenicDedication::tile_x).set(-1);
  }
}

int32_t golfer_age(Ctx &ctx, int32_t g) {
  const Ptr<Golfer> r = golfer(ctx, g);
  int32_t v = r.field(&Golfer::type).get() % 10;
  const uint16_t f = r.field(&Golfer::traits).get();
  if (f & 1) v += 20;
  if (f & 2) v += 30;
  if (f & 4) v += SG_NEGCTL(g_negctl_golfer_age) == 1 ? 40 : 45;
  return v;
}

int32_t type_bit7_clear(Ctx &ctx, int32_t g) {
  const int16_t type = golfer(ctx, g).field(&Golfer::type).get();
  const uint8_t b = (state_arr(ctx, &GameState::g_golferTypes) + type).field(&GolferType::demographics).get();
  return (b & (SG_NEGCTL(g_negctl_type_bit7_clear) == 1 ? 0x40 : 0x80)) ? 0 : 1;
}

// ------------------------------------------------------------------------------------------------ names
void append_endearment(Ctx &ctx, int32_t n) {
  // byte offsets of the four phrases in f_strpool_4e1b5c, selected by n & 3
  static constexpr uint32_t kPhrase[4] = {0x1c, 0x14, 0x0c, 0x00};
  uint32_t k = u32(n) & 3u;
  if (SG_NEGCTL(g_negctl_append_endearment) == 1 && (k == 1 || k == 2)) k = 3 - k;
  vstrcat(ctx.mem, text_va(ctx), state_va(ctx, &GameState::f_strpool_4e1b5c) + kPhrase[k]);
}

void append_walker_name(Ctx &ctx, int32_t index) {
  const Ptr<Walker> w = state_arr(ctx, &GameState::g_walkers) + index;
  const Ptr<char> name = w.field(&Walker::name);
  if (name.get() != 0) {
    vstrcat(ctx.mem, text_va(ctx), name.va());
    return;
  }
  const int8_t kind = w.field(&Walker::kind).get();
  const uint8_t flags = w.field(&Walker::flags).get();
  const uint8_t bit = SG_NEGCTL(g_negctl_append_walker_name) == 2 ? 4 : 8;
  const int32_t slot = sub32((flags & bit) ? 1 : 0, add32(mul32(2, kind), 4));
  if (static_cast<uint8_t>(kind) == 0xfa) {
    vstrcat(ctx.mem, text_va(ctx), state_arr(ctx, &GameState::g_golferTypes).field(&GolferType::name).va());
    return;
  }
  // two pointer tables of 10 entries each in f_ptrtab_4c1464: the second table first, then the first
  const Ptr<uint32_t> tab = state_arr(ctx, &GameState::f_ptrtab_4c1464);
  uint32_t first = (tab + 10 + slot).get(), second = (tab + slot).get();
  if (SG_NEGCTL(g_negctl_append_walker_name) == 1) std::swap(first, second);
  vstrcat(ctx.mem, text_va(ctx), first);
  vstrcat(ctx.mem, text_va(ctx), second);
}

// ------------------------------------------------------------------------------------------------ spawning
void spawn_vip_resident(Ctx &ctx, int32_t lot, int32_t kind, int32_t a, int32_t b) {
  const Ptr<VipResident> animals = state_arr(ctx, &GameState::g_vipResidents);
  int32_t idx = 0;
  while ((animals + idx).field(&VipResident::type).get() != -1)
    if (++idx >= kAnimals) return;
  const Ptr<VipResident> r = animals + idx;
  if (!SG_DEFECT(g_defect_cell_search_bound)) {  // D41: no free cell in the 4 x 4 corner, give up before claiming the record
    const Ptr<int8_t> m0 = (state_arr(ctx, &GameState::g_homeLayouts) + lot).field(&SgHomeLayout::occupancy);
    int32_t free_cells = 0;
    for (int32_t i = 0; i < 4; ++i)
      for (int32_t j = 0; j < 4; ++j) free_cells += static_cast<uint8_t>(m0[i * 6 + j]) == 0xff;
    if (free_cells < (SG_NEGCTL(g_negctl_spawn_vip_resident) == 3 ? 2 : 1)) return;
  }
  const int8_t cat = (state_arr(ctx, &GameState::g_celebrities) + kind).field(&CelebrityRecord::category).get();
  r.field(&VipResident::u00).set(0);
  r.field(&VipResident::kind).set(static_cast<int16_t>(lot));
  r.field(&VipResident::type).set(static_cast<int16_t>(cat));
  r.field(&VipResident::x).set(static_cast<int16_t>(a));
  r.field(&VipResident::y).set(static_cast<int16_t>(b));
  r.field(&VipResident::sprite_base).set(SG_NEGCTL(g_negctl_spawn_vip_resident) == 2 ? 0x14d : 0x140);
  const Ptr<int8_t> map = (state_arr(ctx, &GameState::g_homeLayouts) + lot).field(&SgHomeLayout::occupancy);
  bool any = false;
  for (int32_t i = 0; i < 4 && !any; ++i)
    for (int32_t j = 0; j < 4 && !any; ++j) any = static_cast<uint8_t>(map[i * 6 + j]) == 0xff;
  if (!any) throw NoReturn{"spawnVipResident"};
  int32_t row, col;
  do {
    row = i32(random_range(rng(ctx), 4) & 0xffffu);
    col = i32(random_range(rng(ctx), 4) & 0xffffu);
  } while (static_cast<uint8_t>(map[row * 6 + col]) != 0xff);
  if (SG_NEGCTL(g_negctl_spawn_vip_resident) == 1) std::swap(row, col);
  r.field(&VipResident::sub_x).set(((row << 10) + 0x200) / 2);
  r.field(&VipResident::sub_y).set(((col << 10) + 0x200) / 2);
}

int32_t spawn_walker(Ctx &ctx, int32_t kind) {
  const Ptr<Walker> walkers = state_arr(ctx, &GameState::g_walkers);
  int32_t idx = 0;
  constexpr int32_t kWalkerRecords = static_cast<int32_t>(sizeof(GameState::g_walkers) / sizeof(Walker));
  while ((walkers + idx).field(&Walker::flags).get() != 0) {  // no bound in the original (model_defects#11)
    ++idx;
    if (idx >= kWalkerRecords && !SG_DEFECT(g_defect_walker_table_full)) return -1;  // D11 fix: table full, spawn nothing
  }
  const Ptr<Walker> w = walkers + idx;
  for (uint32_t i = 0; i < sizeof(Walker); i += 4) ctx.mem.store<uint32_t>(w.va() + i, 0);
  const int32_t r1 = i32(random_range(rng(ctx), 5));
  const Ptr<PlacedObject> o = state_arr(ctx, &GameState::g_placed_objects);
  const int32_t off = SG_NEGCTL(g_negctl_spawn_walker) == 2 ? 0x400 : 0x600;
  w.field(&Walker::x).set(add32(shl32(o.field(&PlacedObject::x).get(), 10), off));
  w.field(&Walker::y).set(add32(shl32(o.field(&PlacedObject::y).get(), 10), off));
  const uint8_t base = static_cast<uint8_t>((state_arr(ctx, &GameState::g_holes) + 1).field(&HoleRecord::direction).get());
  const int32_t d = SG_NEGCTL(g_negctl_spawn_walker) == 1 ? base + r1 : base + r1 - 2;
  w.field(&Walker::flags).set(1);
  w.field(&Walker::facing).set(static_cast<int8_t>(d & 7));
  w.field(&Walker::kind).set(static_cast<int8_t>(kind));
  w.field(&Walker::anim_seq).set(0xb);
  w.field(&Walker::wait).set(static_cast<int16_t>(random_range(rng(ctx), 0x20)));
  if (ctx.world_n > 127) set_walker_post(ctx, idx, 1, 0);  // P38B: the side table follows the record's zero fill
  set_walker_post(ctx, idx, 0, -1);
  return idx;
}

int32_t add_habitat_slot(Ctx &ctx, int32_t x, int32_t y, int32_t kind) {
  const Ptr<HabitatSlot> slots = state_arr(ctx, &GameState::g_habitatSlots);
  int32_t i = 0;
  for (; i < kHabitats; ++i)
    if ((slots + i).field(&HabitatSlot::kind).get() == 0xff) break;
  if (i == kHabitats) return -1;
  const Ptr<HabitatSlot> s = slots + i;
  s.field(&HabitatSlot::x).set(add32(shl32(x, 10), 0x200));
  s.field(&HabitatSlot::y).set(add32(shl32(y, 10), 0x200));
  s.field(&HabitatSlot::direction).set(static_cast<int8_t>(random_range(rng(ctx), 4)));
  s.field(&HabitatSlot::anim).set(0x10c);
  s.field(&HabitatSlot::state).set(SG_NEGCTL(g_negctl_add_habitat_slot) == 1 ? -10 : -20);
  s.field(&HabitatSlot::kind).set(static_cast<uint8_t>(kind));
  s.field(&HabitatSlot::link).set(SG_NEGCTL(g_negctl_add_habitat_slot) == 2 ? 0 : -1);
  return i;
}

// ------------------------------------------------------------------------------------------------ animals, habitats
#include "golfers_world.inc"
#include "golfers_walkers.inc"
#include "golfers_pro.inc"

// ------------------------------------------------------------------------------------------------ adapters
namespace {
inline int32_t S(const uint32_t *a, int i) { return static_cast<int32_t>(a[i]); }
void a_append_pair_track_point(Ctx &c, const uint32_t *a, Ret &) { append_pair_track_point(c, S(a, 0)); }
void a_add_golfer_pair(Ctx &c, const uint32_t *a, Ret &) { add_golfer_pair(c, S(a, 0)); }
void a_reset_golfer(Ctx &c, const uint32_t *a, Ret &) { reset_golfer(c, S(a, 0)); }
void a_golfer_age(Ctx &c, const uint32_t *a, Ret &r) { r.set_i32(golfer_age(c, S(a, 0))); }
void a_type_bit7_clear(Ctx &c, const uint32_t *a, Ret &r) { r.set_i32(type_bit7_clear(c, S(a, 0))); }
void a_append_endearment(Ctx &c, const uint32_t *a, Ret &) { append_endearment(c, S(a, 0)); }
void a_append_walker_name(Ctx &c, const uint32_t *a, Ret &) { append_walker_name(c, S(a, 0)); }
void a_spawn_vip_resident(Ctx &c, const uint32_t *a, Ret &) { spawn_vip_resident(c, S(a, 0), S(a, 1), S(a, 2), S(a, 3)); }
void a_spawn_walker(Ctx &c, const uint32_t *a, Ret &r) { r.set_i32(spawn_walker(c, S(a, 0))); }
void a_add_habitat_slot(Ctx &c, const uint32_t *a, Ret &r) { r.set_i32(add_habitat_slot(c, S(a, 0), S(a, 1), S(a, 2))); }
void a_update_vip_resident(Ctx &c, const uint32_t *a, Ret &) { update_vip_resident(c, S(a, 0)); }
void a_update_vip_residents(Ctx &c, const uint32_t *, Ret &) { update_vip_residents(c); }
void a_place_habitat(Ctx &c, const uint32_t *a, Ret &r) { r.set_u32(place_habitat(c, S(a, 0), S(a, 1), S(a, 2))); }
// updateWalkers and initGolferState take no argument; their corpus keys declare one int slot (ignored)
void a_update_walkers(Ctx &c, const uint32_t *, Ret &r) { r.set_i32(update_walkers(c)); }
void a_init_golfer_state(Ctx &c, const uint32_t *, Ret &) { init_golfer_state(c); }
void a_add_golfer_to_table(Ctx &c, const uint32_t *a, Ret &r) { r.set_i32(add_golfer_to_table(c, S(a, 0))); }
void a_load_golf_pro(Ctx &c, const uint32_t *, Ret &r) { r.set_i32(load_golf_pro(c)); }
void a_reset_golfer_state(Ctx &c, const uint32_t *, Ret &) { reset_golfer_state(c); }
void a_compose_golfer_sprite(Ctx &c, const uint32_t *a, Ret &r) { r.set_i32(compose_golfer_sprite(c, S(a, 0))); }

const FuncDef kFuncs[] = {
    {"appendPairTrackPoint", "default", "void", 1, 0, a_append_pair_track_point, &g_negctl_append_pair_track_point},
    {"addGolferPair", "default", "void", 1, 0, a_add_golfer_pair, &g_negctl_add_golfer_pair},
    {"resetGolfer", "default", "void", 1, 0, a_reset_golfer, &g_negctl_reset_golfer},
    {"golferAge", "default", "int", 1, 0, a_golfer_age, &g_negctl_golfer_age},
    {"typeBit7Clear", "default", "int", 1, 0, a_type_bit7_clear, &g_negctl_type_bit7_clear},
    {"appendEndearment", "default", "void", 1, 0, a_append_endearment, &g_negctl_append_endearment},
    {"appendWalkerName", "default", "void", 1, 0, a_append_walker_name, &g_negctl_append_walker_name},
    {"spawnVipResident", "default", "void", 4, 0x027F, a_spawn_vip_resident, &g_negctl_spawn_vip_resident},
    {"spawnWalker", "default", "int", 1, 0x027F, a_spawn_walker, &g_negctl_spawn_walker},
    {"addHabitatSlot", "default", "int", 3, 0x027F, a_add_habitat_slot, &g_negctl_add_habitat_slot},
    {"updateVipResident", "default", "void", 1, 0x027F, a_update_vip_resident, &g_negctl_update_vip_resident},
    {"updateVipResidents", "default", "void", 0, 0x027F, a_update_vip_residents, &g_negctl_update_vip_residents},
    {"placeHabitat", "default", "uint32", 3, 0x027F, a_place_habitat, &g_negctl_place_habitat},
    {"updateWalkers", "default", "int", 1, 0x027F, a_update_walkers, &g_negctl_update_walkers},
    {"initGolferState", "default", "void", 1, 0x027F, a_init_golfer_state, &g_negctl_init_golfer_state},
    {"addGolferToTable", "default", "int", 1, 0x027F, a_add_golfer_to_table, &g_negctl_add_golfer_to_table},
    {"loadGolfPro", "default", "int", 1, 0x027F, a_load_golf_pro, &g_negctl_load_golf_pro},
    {"resetGolferState", "default", "void", 0, 0x027F, a_reset_golfer_state, &g_negctl_reset_golfer_state},
    {"composeGolferSprite", "default", "int", 1, 0, a_compose_golfer_sprite, &g_negctl_compose_golfer_sprite},
};
}  // namespace

const DefectDef kDefects[] = {
    {"placeHabitat.clusterLoopBound", "model_defects#40",
     "a table-full cluster loop (slot 127, the byte after the table 0xff) never ends and its second addHabitatSlot writes the link word before the table",
     &g_defect_cluster_loop_bound},
    {"spawnObject.cellSearchBound", "model_defects#41",
     "the cell search never ends when all 16 cells of the bank's 4 x 4 corner are occupied", &g_defect_cell_search_bound},
    {"loadGolfPro.divideAndRejectGuard", "model_defects#42",
     "idiv by a zero divisor (difficulty -4 or 4) and a rejection loop over an empty pro roster", &g_defect_pro_divide_guard},
    {"loadGolfPro.negativeWindowBound", "model_defects#42",
     "difficulty 5 or 6: the acceptance bound tries / (4 - difficulty) falls without end, so the pro draw never accepts", &g_defect_pro_window_bound},
    {"spawnWalker.fullTable", "model_defects#11",
     "all 64 walker records live: the original initialises a record past the table (over g_editQueueX); 0 spawns nothing and returns -1",
     &g_defect_walker_table_full},
    {"updateWalkers.cursorTargetOffGrid", "P6A",
     "Gary Golf's walker follows the cursor tile (updateWalkers+0x6db..updateWalkers+0x727) with no grid bound, and pathStep returns the unclamped direction when the clamped tiles meet (pathStep+0xdd), so he walks off the land; 0 clamps that target to the grid and keeps every walker's position inside it",
     &g_defect_walker_cursor_offgrid},
    {"placeAnimal.zeroFrameCount", "model_defects#43", "idiv by a sprite frame count of 0", &g_defect_zero_frame_count},
    {"resetGolferState.singleHoleRecord", "model_defects#44",
     "the 18-iteration par loop re-derives the par of one hole record (g_holesPlusOne's) 18 times, thresholds applied twice",
     &g_defect_reset_single_hole},
    {"initGolferState.phantomStory", "P32F",
     "the golfers initGolferState seeds on every hole (resetGolferState, after each tournament) and the pair stepCourseEditQueue places "
     "on a new hole are updateMembership records zeroed whole and never paired by pairGolfersWithStory: story id 0 with no story-owner "
     "flag, so the info panel shows story 0 and a Next Chapter button that mainLoop ignores (it needs the owner flag on the golfer or "
     "its partner) and no chapter ever advances; fixed: those golfers get story id -1",
     &g_defect_phantom_story},
    {"addGolferPair.departedHoldsTrack", "P31D,G30",
     "a shot track stays held by a golfer that left the course (updateGolfers frees a track only while looping over its golfer, "
     "which it skips once its hole byte is 0 or 0xff), so a course can end with all 16 tracks held and no shot is ever scanned or "
     "narrated; fixed: when no track is free, the first one held by a golfer record whose hole byte is 0 or 0xff is taken",
     &g_defect_departed_track},
    {"loadGolfPro.fieldWalksOnly", "P32D,play-test 14",
     "the tournament field never gets the may-ride flag, so pros walk while members ride with a Cart Garage; fixed: the field gets "
     "it when a Cart Garage is connected",
     &g_defect_field_walks},
};

extern const ModuleDef kModule_golfers = {"golfers", kFuncs, sizeof(kFuncs) / sizeof(kFuncs[0]), kDefects,
                                          sizeof(kDefects) / sizeof(kDefects[0])};

}  // namespace portsim
