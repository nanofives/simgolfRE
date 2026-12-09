// P37 hole advisor (re/roadmap/P37_HOLE_ADVISOR.md, re/analysis/course/HOLE_RATING.md): what rateCourseHoles derives for one
// hole, recomputed read-only, and the advisor's lines built from it. Nothing here writes the GameState.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "portsim/sim/commands.h"
#include "portsim/sim/gfx.h"   // P37C: problem_spots_set / _active

namespace portsim {

struct HoleAnalysis {
  bool open = false;          // par byte != 0
  int32_t hole = 0, par = 0, yards = 0, difficulty = 0;
  int32_t plays = 0;          // record +0x20 (tee shots, decays)
  int32_t shots = 0;          // record +0x24
  int32_t n = 0, strokes = 0; // the histogram's counted plays (rows 1..9) and their strokes
  bool judged = false;        // n >= 10: the band test runs
  bool too_hard = false, too_easy = false;  // the band test now (rateCourseHoles' bits 4 / 8)
  // the band as average strokes x100 at this difficulty: too hard above hard_avg100, too easy below easy_avg100
  int32_t avg100 = 0, hard_avg100 = 0, easy_avg100 = 0;
  bool has_delta[3] = {false, false, false};  // length, accuracy, imagination
  int32_t delta[3] = {0, 0, 0};               // hundredths of a stroke
  uint32_t notable_bits = 0;  // flag bits 0x100 / 0x200 / 0x400
  int32_t type = 0;           // notice mask 0..7 (1 FREEWAY .. 7 CLASSIC)
  int32_t notice_threshold = 0;
  int32_t skill = 0;          // the hole's sum of deltas
  int32_t fun = 0;            // the hole's term of g_funRating (0 when plays == 0)
  int32_t fun_sub = 0;        // 6 fun / (2 + (difficulty != 0)), counted at difficulty <= 1
  int32_t magazine_skill = 0; // skill as the award test sees it
  int32_t takings = 0;        // record +0x1f4 (cash / 100)
  int32_t spent = 0;          // record +0x1f0, building cost at the hole (cash / 100)
  int32_t upkeep = 0;         // record +0x1f8, upkeep (cash / 100); showCourseReport's net = takings - spent - upkeep
  uint32_t flags = 0;         // record +0x200 as stored
  bool best100 = false, top18 = false;
  // the sameness counter's terms against the previous hole (holes 2..18): same type, same bend, no downhill comment, same par,
  // same direction; counter = their sum, minus 1 at difficulty < 2 when non-zero (rateCourseHoles' +0x1fc)
  bool same[5] = {false, false, false, false, false};
  int32_t sameness = 0;
  int32_t mood_sum = 0;       // record +0x158
  int32_t comment[64] = {};   // record +0xd8
};

HoleAnalysis analyze_hole(Ctx &ctx, int32_t hole);

struct AdviceLine {
  std::string text;
  uint32_t colour;   // a drawCenteredText colour word (0x8000 | RGB555)
};
std::vector<AdviceLine> hole_advice_lines(Ctx &ctx, int32_t hole);
// P37B: the course overview: totals, then one row per open hole (columns separated by '\t') ordered by progress to the next
// magazine award (blocked holes and holes with both awards last)
std::vector<AdviceLine> course_overview_lines(Ctx &ctx);
constexpr int kCourseOverviewHeaderRows = 3;   // the summary lines before the hole rows

// ---- P37C: problem spots on the course view (re/analysis/course/TILE_MOOD.md; app option --problem-spots) ----
// With a hole selected, the course view marks (a) the hole's tiles where golfers had mood-lowering thoughts (g_tileMoodDown, a
// count per thought at the golfer's own tile), stronger for higher counts, and (b) the hole's rough tiles (types 4 rough, 5 deep
// rough) where balls came to rest (g_ballStopCount; the game keeps no landing points). Drawing only: nothing here writes the
// GameState.
// The app option and the in-play toggle (problem_spots_set / _toggle / _active) are declared in portsim/sim/gfx.h.
// the selected hole: the open hole (par byte != 0) nearest the view's centre (the camera tile pair gCameraTileX / Y; the hole keys
// and the routing map's hole jump put it on a hole's middle, the player's shot puts it at the ball) by problem_spots_tile_hole's
// rule; 0 = no open hole
int32_t problem_spots_hole(Ctx &ctx);
// the open hole tile (x, y) belongs to: the one whose course line (tee, the set fairway target points of g_holePoints from 200 to
// 100 yards, cup) passes nearest the tile's centre; ties to the lower hole; 0 = no open hole
int32_t problem_spots_tile_hole(Ctx &ctx, int32_t x, int32_t y);
struct ProblemSpot {
  int32_t tile = 0;    // x * N + y
  int32_t count = 0;   // g_tileMoodDown (bad) / g_ballStopCount (rough)
  int32_t level = 0;   // bad: 1..4 by count (1, 2..3, 4..7, 8 and more); rough: 1
};
struct ProblemSpots {
  int32_t hole = 0;
  std::vector<ProblemSpot> bad, rough;   // ascending tile order
};
ProblemSpots problem_spots(Ctx &ctx, int32_t hole);
int32_t problem_spots_level(int32_t count);
// the frame's ground quads (8 words each: x1..x4, y1..y4 in 1 / 16 px of the 800 frame, the P39C2 fill's form) for the selected
// hole, per kind: kind 0..3 the bad-thought strengths 1..4 (the whole tile), kind 4 the balls in the rough (the tile's middle
// half); quads wholly off the wide view are skipped. Nothing when !problem_spots_active(). sink(kind, xs16, ys16); returns the
// number of quads.
using ProblemQuadSink = void (*)(void *user, int32_t kind, const int32_t *xs16, const int32_t *ys16);
int32_t problem_spots_quads(Ctx &ctx, ProblemQuadSink sink, void *user);
// the colour word (0x8000 | RGB555) and alpha / 100 of a quad kind (0..4), and the legend's lines (title, then the key)
uint32_t problem_spots_colour(int32_t kind);
int32_t problem_spots_alpha(int32_t kind);
std::vector<AdviceLine> problem_spots_legend(Ctx &ctx, int32_t hole);

}  // namespace portsim
