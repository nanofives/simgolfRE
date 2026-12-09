// P37 hole advisor (re/roadmap/P37_HOLE_ADVISOR.md; every rule is cited in re/analysis/course/HOLE_RATING.md): analyze_hole
// recomputes, read-only, what rateCourseHoles (events_news.inc rate_course_holes) derives for one hole: the band test, the
// three skill deltas, the notice mask (the hole type), the fun term, the award test and the sameness counter. The advisor's
// lines are built from it. Oracle: port/test/test_p37_hole_advice.py runs rateCourseHoles on random records and compares.
// Nothing in this file writes the GameState.
#include "holeadvice.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <mutex>

#include "commands_internal.h"
#include "portsim/sim/bridge.h"     // P37C: world_to_screen, world_to_screen_exact, wide_view_margin_w2s
#include "portsim/sim/lang.h"
#include "portsim/sim/terrain.h"   // P37D: eval_placement_area, path_stairs_price, g_defect_path_stairs
#include "portsim/sim/tiles.h"     // P37D: tile_blocked
#include "portsim/sim/util.h"
#include "portsim/sim/world.h"      // P37C: world_n, grid_va

namespace portsim {

namespace {
using cm::G;

constexpr uint32_t kRec = 0x208;
constexpr uint32_t kWhite = 0x80007fffu, kGood = 0x800013e4u, kBad = 0x80007d08u, kHead = 0x80007f00u, kGrey = 0x800056b5u;

int32_t notice_of(Ctx &ctx, int32_t hole, int32_t d, HoleAnalysis *a);

// the per-column sums (a prior of 8 plays at par) and the band test, as rate_course_holes builds them
void columns(Ctx &ctx, uint32_t rec, int32_t par, int32_t col20[8], int32_t col40[8], int32_t &n, int32_t &s) {
  for (int c = 0; c < 8; ++c) {
    col20[c] = par << 3;
    col40[c] = 8;
  }
  n = s = 0;
  for (int row = 1; row < 10; ++row)
    for (int c = 0; c < 8; ++c) {
      const int32_t v = G<int16_t>(ctx, rec + 0x28 + 2u * static_cast<uint32_t>(c * 11 + row));
      n += v;
      col40[c] += v;
      col20[c] += v * row;
      s += v * row;
    }
}

// the hole's notice mask (rateCourseHoles' `notable` before the forced-event branch); fills a's deltas when given
int32_t notice_of(Ctx &ctx, int32_t hole, int32_t d, HoleAnalysis *a) {
  const uint32_t rec = GS(g_holes) + static_cast<uint32_t>(hole) * kRec;
  const int32_t par = G<int8_t>(ctx, rec);
  int32_t col20[8], col40[8], n = 0, s = 0;
  columns(ctx, rec, par, col20, col40, n, s);
  const int32_t thr = d != 0 ? 0x32 : 0x19;
  int32_t notable = 0, min_delta = 100, min_bit = 0;
  static const int kCol[3] = {6, 5, 3};
  for (int k = 0; k < 3; ++k) {
    const int c = kCol[k];
    if (col40[7] == 0 || col40[c] == 0) continue;
    const int32_t delta = (col20[c] * 100) / col40[c] - (col20[7] * 100) / col40[7];
    if (delta >= thr) notable |= 1 << k;
    // the length column starts the minimum search with `< 100`, the other two with `< min_delta` (the same compare while
    // min_delta is 100)
    if (delta < min_delta) {
      min_bit = 1 << k;
      min_delta = delta;
    }
    if (a) {
      a->has_delta[k] = true;
      a->delta[k] = delta;
      if (delta > 0x31) a->notable_bits |= 0x100u << k;
      a->skill += delta;
    }
  }
  if (min_delta < (d != 0 ? 0x64 : 0x32)) notable &= ~min_bit;
  if (a) {
    a->n = n;
    a->strokes = s;
    a->notice_threshold = thr;
  }
  return notable;
}

std::string cents(int32_t v) {   // +1.25 / -0.40 (hundredths)
  char b[24];
  const int32_t m = v < 0 ? -v : v;
  std::snprintf(b, sizeof b, "%s%d.%02d", v < 0 ? "-" : "+", m / 100, m % 100);
  return b;
}
std::string avg(int32_t v100) {
  char b[24];
  std::snprintf(b, sizeof b, "%d.%02d", v100 / 100, (v100 < 0 ? -v100 : v100) % 100);
  return b;
}
std::string money(int32_t units) {   // cash / 100 units as dollars with thousands commas
  int64_t v = static_cast<int64_t>(units) * 100;
  const bool neg = v < 0;
  if (neg) v = -v;
  std::string s = std::to_string(v), out;
  for (size_t i = 0; i < s.size(); ++i) {
    if (i != 0 && (s.size() - i) % 3 == 0) out += ',';
    out += s[i];
  }
  return (neg ? "-" : "") + out;   // no '$': the panel's font (the palette tip's) has no glyph for it
}
std::string fmt(const char *f, const std::string &a = "", const std::string &b = "", const std::string &c = "",
                const std::string &e = "", const std::string &e5 = "") {
  // the English pattern translated as a whole, then {1}..{5} put in
  std::string t = lang::tr(f);
  const std::string *args[5] = {&a, &b, &c, &e, &e5};
  for (int k = 0; k < 5; ++k) {
    const std::string key = "{" + std::to_string(k + 1) + "}";
    const size_t at = t.find(key);
    if (at != std::string::npos) t.replace(at, key.size(), *args[k]);
  }
  return t;
}

// the game's own text of comment `kind` as the Hole Stats screen writes it (buildGolferComment(kind, word, hole * 11, 0x98)),
// and its tone word (g_commentTone: 0x80007d08 a complaint, 0x800023e8 praise). buildGolferComment writes the text buffer, the
// tone, g_thoughtOnPartner and the scratch golfer record 0x98: the whole GameState is copied before and put back after, so the
// advisor stays read-only.
std::string comment_text(Ctx &ctx, int32_t kind, uint32_t word, int32_t hole, uint32_t &tone) {
  const auto keep = std::make_unique<GameState>(ctx.gs());
  const uint32_t buf = GS(g_textBuffer);
  ctx.mem.store<uint8_t>(buf, 0);
  cm::call_peer(ctx, "buildGolferComment", {static_cast<uint32_t>(kind), word & 0x3fffu, static_cast<uint32_t>(hole * 11), 0x98});
  tone = ctx.gs().g_commentTone;
  std::string s;
  for (uint32_t i = 0; i < 0x200; ++i) {
    const uint8_t ch = ctx.mem.load<uint8_t>(buf + i);
    if (ch == 0) break;
    s += static_cast<char>(ch);
  }
  ctx.gs() = *keep;
  return lang::tr(s);   // in the current language, as the Hole Stats screen shows it
}

const char *const kTypeName[8] = {"none", "FREEWAY", "PRECISE", "CHALLENGE", "CREATIVE", "HEROIC", "STRATEGIC", "CLASSIC"};
const char *const kSkillName[3] = {"length", "accuracy", "imagination"};
const char *const kSkillHint[3] = {"a longer carry to the fairway or green",
                                   "narrow landing areas and hazards beside them",
                                   "doglegs, slopes and obstacles that need a shaped shot"};
const char *const kDifficulty[4] = {"Easy", "Moderate", "Difficult", "Impossible"};

// the change a complaint points to, by comment kind (the kinds' texts: log/roadmap/P37/comments.tsv, buildGolferComment with the
// scratch golfer; the terrain or object word comes from the hole's +0x16c)
const char *fix_for(int kind) {
  switch (kind) {
    case 0x02: return "widen the fairway where shots land";
    case 0x03: return "keep hazards out of the landing areas";
    case 0x04: return "add length or a hazard near the landing area";
    case 0x09: return "move this hole away from its neighbours' shots";
    case 0x0a: return "run a path around it";
    case 0x0c: return "move it off the line of play";
    case 0x0d: return "pull the water back from the line of play";
    case 0x0e: return "a refreshment stand or snack bar nearby";
    case 0x0f: return "a snack bar nearby";
    case 0x14: return "these golfers dislike the flowers near here";
    case 0x15: return "speed up play: fewer hazards, a marshal";
    case 0x17: return "see the score band";
    case 0x18: return "clear the brush where shots land";
    case 0x1e: return "change par, direction or bend from the hole before";
    case 0x23: case 0x24: return "the hole frustrates golfers: ease it";
    case 0x2b: return "a path around the slope, or flatten it";
    default: return nullptr;
  }
}
constexpr uint32_t kComplaintTone = 0x80007d08u, kWarn = 0x80007fe0u;
}  // namespace

HoleAnalysis analyze_hole(Ctx &ctx, int32_t hole) {
  HoleAnalysis a;
  a.hole = hole;
  if (hole < 1 || hole > 18) return a;
  const uint32_t base = GS(g_holes), rec = base + static_cast<uint32_t>(hole) * kRec;
  a.par = G<int8_t>(ctx, rec);
  a.open = a.par != 0;
  a.difficulty = G<int32_t>(ctx, GS(g_difficulty));
  if (!a.open) return a;
  const int32_t d = a.difficulty;
  a.yards = G<int16_t>(ctx, rec + 4);
  a.plays = G<int32_t>(ctx, rec + 0x20);
  a.shots = G<int32_t>(ctx, rec + 0x24);
  a.takings = G<int32_t>(ctx, rec + 0x1f4);
  a.spent = G<int32_t>(ctx, rec + 0x1f0);   // showCourseReport: net = +0x1f4 - +0x1f0 - +0x1f8
  a.upkeep = G<int32_t>(ctx, rec + 0x1f8);
  a.flags = G<uint32_t>(ctx, rec + 0x200);
  a.best100 = (a.flags & 1u) != 0;
  a.top18 = (a.flags & 2u) != 0;
  a.mood_sum = G<int16_t>(ctx, rec + 0x158);
  for (uint32_t k = 0; k < 64; ++k) a.comment[k] = G<int16_t>(ctx, rec + 0xd8 + 2 * k);

  a.type = notice_of(ctx, hole, d, &a);
  if (a.n >= 10) {
    a.judged = true;
    a.too_hard = ((6 - d) * a.n) / 3 + a.par * a.n < a.strokes;
    a.too_easy = a.strokes < a.par * a.n - ((3 - d) * a.n) / 6;
  }
  if (a.n > 0) a.avg100 = (a.strokes * 100) / a.n;
  a.hard_avg100 = a.par * 100 + ((6 - d) * 100) / 3;
  a.easy_avg100 = a.par * 100 - ((3 - d) * 100) / 6;
  if (a.plays != 0) a.fun = (a.mood_sum * 100) / (a.shots / 2 + 4 + a.plays);
  a.fun_sub = (a.fun * 6) / ((d != 0 ? 1 : 0) + 2);
  a.magazine_skill = a.skill;
  if (d < 2 && a.magazine_skill < a.fun_sub) a.magazine_skill = a.fun_sub;

  if (hole > 1) {
    // the previous open hole's notice mask (rateCourseHoles' prevNotable, -1 before the first open hole)
    int32_t prev_notable = -1;
    for (int32_t h = hole - 1; h >= 1; --h)
      if (G<int8_t>(ctx, base + static_cast<uint32_t>(h) * kRec) != 0) {
        prev_notable = notice_of(ctx, h, d, nullptr);
        break;
      }
    const uint32_t prev = rec - kRec;   // the record before this one, open or not, as the original reads it
    a.same[0] = a.type == prev_notable && a.plays > 7 && a.type != 7;
    a.same[1] = ((G<uint32_t>(ctx, prev + 0x200) ^ a.flags) & 0x60u) == 0;
    a.same[2] = a.comment[0x2d] == 0 && a.comment[0x2e] == 0;
    a.same[3] = a.par == G<int8_t>(ctx, prev);
    const int32_t a1 = angle_fixed(G<int32_t>(ctx, prev + 0x18) - G<int32_t>(ctx, prev + 8),
                                   G<int32_t>(ctx, prev + 0x1c) - G<int32_t>(ctx, prev + 0xc));
    const int32_t a2 = angle_fixed(G<int32_t>(ctx, rec + 0x18) - G<int32_t>(ctx, rec + 8),
                                   G<int32_t>(ctx, rec + 0x1c) - G<int32_t>(ctx, rec + 0xc));
    const int32_t diff = a2 - a1, sg = diff >> 31;
    a.same[4] = (((diff >> 24) ^ sg) - sg) < 0x28;
    for (bool b : a.same) a.sameness += b ? 1 : 0;
    if (a.sameness != 0 && d < 2) a.sameness -= 1;
  }
  return a;
}

std::vector<AdviceLine> hole_advice_lines(Ctx &ctx, int32_t hole) {
  std::vector<AdviceLine> out;
  const HoleAnalysis a = analyze_hole(ctx, hole);
  if (!a.open) return out;
  const int32_t d = a.difficulty;
  out.push_back({fmt("Hole {1} advisor  ({2})", std::to_string(hole), lang::tr(kDifficulty[d & 3])), kHead});
  // P37D: the tiles the priced fixes name, gathered once on first use
  std::unique_ptr<FixTiles> ft;
  auto tiles = [&]() -> const FixTiles & {
    if (!ft) ft = std::make_unique<FixTiles>(fix_tiles(ctx, hole));
    return *ft;
  };

  // the awards (takings over 200 / 400, skill over 2.00 / 3.00, and neither band flag)
  auto award = [&](const char *name, bool won, int32_t need_take, int32_t need_skill) {
    if (won) {
      out.push_back({fmt("{1}: won", lang::tr(name)), kGood});
      return;
    }
    std::string s = fmt("{1}: takings {2} (over {3}), skill {4} (over {5})", lang::tr(name), money(a.takings), money(need_take),
                        cents(a.magazine_skill), cents(need_skill));
    const bool ok = a.takings > need_take && a.magazine_skill > need_skill && !a.too_hard && !a.too_easy;
    if (a.too_hard) s += lang::tr(", blocked: too hard");
    else if (a.too_easy) s += lang::tr(", blocked: too easy");
    out.push_back({s, ok ? kGood : kWhite});
  };
  award("Best 100", a.best100, 200, 200);
  award("Top 18", a.top18, 400, 300);
  if (d < 2 && a.fun_sub > a.skill)
    out.push_back({fmt("  At {1} the fun counts as skill: {2}", lang::tr(kDifficulty[d & 3]), cents(a.fun_sub)), kGrey});

  // the score band
  if (!a.judged) {
    out.push_back({fmt("Score band: {1} of 10 plays recorded, not judged yet", std::to_string(a.n)), kGrey});
  } else {
    const std::string s = fmt("Average {1} on par {2}: too hard above {3}, too easy below {4}", avg(a.avg100),
                              std::to_string(a.par), avg(a.hard_avg100), avg(a.easy_avg100));
    const bool near = a.hard_avg100 - a.avg100 <= 25 || a.avg100 - a.easy_avg100 <= 25;
    out.push_back({s, a.too_hard || a.too_easy ? kBad : near ? kWarn : kGood});
    if (a.too_hard) out.push_back({lang::tr("  Too hard: golfers lose mood and no award. Ease the landing areas or shorten it."), kBad});
    else if (a.too_easy) out.push_back({lang::tr("  Too easy: golfers lose mood and no award. Add hazards or length."), kBad});
    if ((a.too_hard || a.too_easy) && fix_costs_on()) {   // P37D: the band hint's price
      const FixCost fc = fix_cost(ctx, hole, a.too_hard ? kFixTooHard : kFixTooEasy, 0, tiles());
      if (fc.priced) out.push_back({fc.text, kGrey});
    }
    else if (near)
      out.push_back({lang::tr(a.hard_avg100 - a.avg100 <= 25 ? "  Close to too hard: avoid making it harder"
                                                             : "  Close to too easy: avoid making it easier"),
                     kWarn});
  }

  // the skills and the hole type
  {
    std::string s = lang::tr("Skills:");
    for (int k = 0; k < 3; ++k)
      s += " " + lang::tr(kSkillName[k]) + " " + (a.has_delta[k] ? cents(a.delta[k]) : std::string("-"));
    s += fmt(", type {1}", lang::tr(kTypeName[a.type & 7]));
    out.push_back({s, kWhite});
    // the weakest skill outside the type: what it needs to join the type
    int best = -1;
    for (int k = 0; k < 3; ++k)
      if ((a.type & (1 << k)) == 0 && a.has_delta[k] && (best < 0 || a.delta[k] > a.delta[best])) best = k;
    if (best >= 0) {
      const int32_t need = d != 0 ? 100 : 50;   // a skill clears the notice and is not the dropped minimum
      out.push_back({fmt("  For {1}: {2} to {3} (now {4}) with {5}", lang::tr(kTypeName[(a.type | (1 << best)) & 7]),
                         lang::tr(kSkillName[best]), cents(need), cents(a.delta[best]), lang::tr(kSkillHint[best])),
                     kGrey});
    }
  }

  // the fun and the most frequent complaints
  out.push_back({fmt("Fun: {1} (mood {2} over {3} plays)", std::to_string(a.fun) + "%", std::to_string(a.mood_sum),
                     std::to_string(a.plays)),
                 a.fun < 0 ? kBad : kWhite});
  // the complaints: comment kinds the Hole Stats screen lists (below 0x32) in the complaint tone, most frequent first, in the
  // game's own words with the share the screen shows (count * 100 / plays)
  std::vector<std::pair<int32_t, int32_t>> c;   // (count, kind)
  for (int32_t k = 0; k < 0x32; ++k)
    if (a.comment[k] > 0) c.push_back({a.comment[k], k});
  std::stable_sort(c.begin(), c.end(), [](const auto &x, const auto &y) { return x.first > y.first; });
  const uint32_t rec = GS(g_holes) + static_cast<uint32_t>(hole) * kRec;
  int shown = 0;
  for (const auto &e : c) {
    if (shown == 3 || a.plays == 0) break;
    uint32_t tone = 0;
    const std::string said = comment_text(ctx, e.second, G<uint16_t>(ctx, rec + 0x16c + 2u * static_cast<uint32_t>(e.second)),
                                          hole, tone);
    if (tone != kComplaintTone || said.empty()) continue;
    const char *fix = fix_for(e.second);
    std::string s = "  " + std::to_string((e.first * 100) / a.plays) + "% '" + said + "'";
    if (fix) s += " - " + lang::tr(fix);
    out.push_back({s, kBad});
    if (fix && fix_costs_on()) {   // P37D: the fix's price, on its own line under the complaint
      const FixCost fc = fix_cost(ctx, hole, e.second, G<uint16_t>(ctx, rec + 0x16c + 2u * static_cast<uint32_t>(e.second)), tiles());
      if (fc.priced) out.push_back({fc.text, kGrey});
    }
    ++shown;
  }
  if (shown == 0 && a.plays != 0) out.push_back({lang::tr("  No complaints recorded"), kGood});

  // variety against the previous hole (the sameness counter: 0 lets golfers praise the variety; from 4 up, at Moderate and
  // above, a tee shot can draw the monotony complaint)
  if (hole > 1) {
    static const char *const kSame[5] = {"same type", "same bend", "no downhill shot", "same par", "same direction"};
    std::string s;
    for (int k = 0; k < 5; ++k)
      if (a.same[k]) s += (s.empty() ? "" : ", ") + lang::tr(kSame[k]);
    const std::string prev = std::to_string(hole - 1), sc = std::to_string(a.sameness);
    if (s.empty()) out.push_back({fmt("Variety vs hole {1}: nothing alike (golfers like the variety)", prev), kGood});
    else if (a.sameness == 0)
      out.push_back({fmt("Variety vs hole {1}: {2}, score 0 (golfers like the variety)", prev, s), kGood});
    else if (a.sameness < 4)
      out.push_back({fmt("Variety vs hole {1}: {2}, score {3} (less variety praise)", prev, s, sc), kWhite});
    else
      out.push_back({fmt("Variety vs hole {1}: {2}, score {3} (monotony complaints)", prev, s, sc), kBad});
  }

  // money (the course report's columns: takings, building cost and upkeep at the hole, net)
  const int32_t net = a.takings - a.spent - a.upkeep;
  out.push_back({fmt("Money: taken {1}, built {2}, upkeep {3}, net {4}", money(a.takings), money(a.spent), money(a.upkeep), money(net)),
                 net < 0 ? kBad : kWhite});
  return out;
}

namespace {
// P37B: the takings follow the golfers' mood, so the way to raise them is the hole's most frequent complaint: its fix (or the
// game's own words when the kind has no fix), else a generic line
std::string happier(Ctx &ctx, const HoleAnalysis &a) {
  const uint32_t rec = GS(g_holes) + static_cast<uint32_t>(a.hole) * kRec;
  int32_t best = -1;
  std::vector<std::pair<int32_t, int32_t>> c;
  for (int32_t k = 0; k < 0x32; ++k)
    if (a.comment[k] > 0) c.push_back({a.comment[k], k});
  std::stable_sort(c.begin(), c.end(), [](const auto &x, const auto &y) { return x.first > y.first; });
  std::string said;
  for (const auto &e : c) {
    uint32_t tone = 0;
    said = comment_text(ctx, e.second, G<uint16_t>(ctx, rec + 0x16c + 2u * static_cast<uint32_t>(e.second)), a.hole, tone);
    if (tone == kComplaintTone && !said.empty()) {
      best = e.second;
      break;
    }
  }
  if (best < 0) return lang::tr("happier golfers (fees follow mood)");
  if (const char *fix = fix_for(best)) return lang::tr(fix);
  return "'" + said + "'";
}
}  // namespace

// P37B: one row per open hole, columns separated by '\t' (advice_panel's tab stops), ordered by progress to the next award
std::vector<AdviceLine> course_overview_lines(Ctx &ctx) {
  std::vector<AdviceLine> out;
  struct Row {
    HoleAnalysis a;
    int32_t progress = 0;   // percent of the next award's weaker requirement; 1000 = both awards won
    bool blocked = false;
  };
  std::vector<Row> rows;
  int32_t open = 0, won1 = 0, won2 = 0;
  for (int32_t h = 1; h <= 18; ++h) {
    Row r;
    r.a = analyze_hole(ctx, h);
    if (!r.a.open) continue;
    ++open;
    won1 += r.a.best100 ? 1 : 0;
    won2 += r.a.top18 ? 1 : 0;
    r.blocked = r.a.too_hard || r.a.too_easy;
    if (r.a.best100 && r.a.top18) {
      r.progress = 1000;
    } else {
      const int32_t need_t = r.a.best100 ? 400 : 200, need_s = r.a.best100 ? 300 : 200;
      const int32_t pt = std::max(0, std::min(100, (r.a.takings * 100) / (need_t + 1)));
      const int32_t ps = std::max(0, std::min(100, (r.a.magazine_skill * 100) / (need_s + 1)));
      r.progress = std::min(pt, ps);
    }
    rows.push_back(r);
  }
  if (open == 0) return out;
  const GameState &gs = ctx.gs();
  const int32_t d = G<int32_t>(ctx, GS(g_difficulty));
  out.push_back({fmt("Course advisor  ({1})", lang::tr(kDifficulty[d & 3])), kHead});
  out.push_back({fmt("{1} holes, Best 100 won on {2}, Top 18 on {3}; course fun {4}, skill {5}", std::to_string(open),
                     std::to_string(won1), std::to_string(won2), std::to_string(G<int32_t>(ctx, GS(g_funRating))),
                     cents(G<int32_t>(ctx, GS(g_skillRatingX100)))),
                 kWhite});
  {
    const uint32_t mask = G<uint32_t>(ctx, GS(g_holeNoticeMask));
    std::string found;
    int n = 0;
    for (int k = 1; k <= 7; ++k)
      if (mask & (1u << k)) {
        found += (found.empty() ? "" : ", ") + lang::tr(kTypeName[k]);
        ++n;
      }
    out.push_back({fmt("Hole types announced: {1} of 7 {2}", std::to_string(n), found.empty() ? "" : "(" + found + ")"),
                   n == 7 ? kGood : kWhite});
  }
  (void)gs;
  std::stable_sort(rows.begin(), rows.end(), [](const Row &x, const Row &y) {
    const int kx = x.progress == 1000 ? 2 : x.blocked ? 1 : 0, ky = y.progress == 1000 ? 2 : y.blocked ? 1 : 0;
    if (kx != ky) return kx < ky;
    return x.progress > y.progress;
  });
  for (const Row &r : rows) {
    const HoleAnalysis &a = r.a;
    std::string next, todo;
    uint32_t col = kWhite;
    if (r.progress == 1000) {
      next = lang::tr("both won");
      col = kGood;
    } else {
      next = std::string(lang::tr(a.best100 ? "Top 18" : "Best 100")) + " " + std::to_string(r.progress) + "%";
      const int32_t need_t = a.best100 ? 400 : 200, need_s = a.best100 ? 300 : 200;
      if (a.too_hard) todo = lang::tr("too hard: ease it");
      else if (a.too_easy) todo = lang::tr("too easy: toughen it");
      else if (a.takings <= need_t && (a.takings * 100) / (need_t + 1) <= (a.magazine_skill * 100) / (need_s + 1))
        todo = happier(ctx, a);
      else if (a.magazine_skill <= need_s) {
        int weak = -1;
        for (int k = 0; k < 3; ++k)
          if (a.has_delta[k] && (weak < 0 || a.delta[k] < a.delta[weak])) weak = k;
        todo = weak >= 0 ? fmt("raise {1}", lang::tr(kSkillName[weak])) : lang::tr("more plays recorded");
      } else {
        todo = lang::tr("ready: waits for the next rating");
      }
      if (r.blocked) col = kBad;
      else if (a.judged && (a.hard_avg100 - a.avg100 <= 25 || a.avg100 - a.easy_avg100 <= 25)) col = kWarn;
    }
    if (a.sameness >= 4) todo += lang::tr(todo.empty() ? "vary from the hole before" : ", vary from the hole before");
    out.push_back({fmt("Hole {1}", std::to_string(a.hole)) + "\t" + next + "\t" + todo, col});
  }
  return out;
}

// ---------------------------------------------------------------------------------------------------------------------------
// P37C: problem spots (holeadvice.h; re/analysis/course/TILE_MOOD.md)
namespace {
std::atomic<bool> g_spots_option{false}, g_spots_shown{false};   // round 2 (Mariano 2026-12-09): hidden until M
// the kinds' look: the bad thoughts in the comments' complaint red (the Hole Stats screen's 0x80007d08), four strengths; the balls
// in the rough in the advisor's warning yellow (0x80007fe0)
constexpr uint32_t kSpotsRed = 0x80007d08u, kSpotsYellow = 0x80007fe0u;
constexpr int32_t kSpotsAlpha[5] = {30, 42, 54, 66, 70};

// squared distance (world units) from (px, py) to the segment (ax, ay) - (bx, by), in doubles (drawing only)
double seg_dist2(double px, double py, double ax, double ay, double bx, double by) {
  const double dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
  double t = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0.0;
  t = std::max(0.0, std::min(1.0, t));
  const double ex = ax + t * dx - px, ey = ay + t * dy - py;
  return ex * ex + ey * ey;
}
// hole h's course line in world units (tile centres for the tee and the cup): tee, fairway points 2, 1, 0 when set, cup
int32_t hole_line(Ctx &ctx, int32_t h, double *xs, double *ys) {
  const uint32_t rec = GS(g_holes) + static_cast<uint32_t>(h) * kRec;
  int32_t n = 0;
  xs[n] = (G<int32_t>(ctx, rec + 0x08) << 10) + 0x200;
  ys[n++] = (G<int32_t>(ctx, rec + 0x0c) << 10) + 0x200;
  const uint32_t pts = GS(g_holePoints) + 0x18u * static_cast<uint32_t>(h);
  for (int j = 2; j >= 0; --j) {
    const int32_t px = G<int32_t>(ctx, pts + 8u * static_cast<uint32_t>(j)), py = G<int32_t>(ctx, pts + 8u * static_cast<uint32_t>(j) + 4);
    if (px == -1) continue;
    xs[n] = px;
    ys[n++] = py;
  }
  xs[n] = (G<int32_t>(ctx, rec + 0x18) << 10) + 0x200;
  ys[n++] = (G<int32_t>(ctx, rec + 0x1c) << 10) + 0x200;
  return n;
}
int32_t nearest_open_hole(Ctx &ctx, double wx, double wy) {
  int32_t best_h = 0;
  double best = 0;
  for (int32_t h = 1; h <= 18; ++h) {
    if (G<int8_t>(ctx, GS(g_holes) + static_cast<uint32_t>(h) * kRec) == 0) continue;
    double xs[5], ys[5];
    const int32_t n = hole_line(ctx, h, xs, ys);
    double d = seg_dist2(wx, wy, xs[0], ys[0], xs[0], ys[0]);
    for (int32_t k = 0; k + 1 < n; ++k) d = std::min(d, seg_dist2(wx, wy, xs[k], ys[k], xs[k + 1], ys[k + 1]));
    if (best_h == 0 || d < best) {
      best = d;
      best_h = h;
    }
  }
  return best_h;
}
}  // namespace

void problem_spots_set(bool on) { g_spots_option.store(on); }
bool problem_spots_option() { return g_spots_option.load(); }
void problem_spots_set_shown(bool on) { g_spots_shown.store(on); }
bool problem_spots_shown() { return g_spots_shown.load(); }
bool problem_spots_toggle() {
  const bool now = !g_spots_shown.load();
  g_spots_shown.store(now);
  return now;
}
bool problem_spots_active() { return g_spots_option.load() && g_spots_shown.load(); }

int32_t problem_spots_tile_hole(Ctx &ctx, int32_t x, int32_t y) {
  return nearest_open_hole(ctx, (x << 10) + 0x200, (y << 10) + 0x200);
}

int32_t problem_spots_hole(Ctx &ctx) {
  // the view's centre only: the player's golfer +0x21 hole is not preferred, because a save with the player's golfer out keeps
  // g_panelMode at 3 while the camera looks at other holes (the P37C smoke on jurassic_auto1.sve)
  const GameState &gs = ctx.gs();
  return problem_spots_tile_hole(ctx, gs.gCameraTileX, gs.gCameraTileY);
}

int32_t problem_spots_level(int32_t count) {
  if (count <= 0) return 0;
  if (count == 1) return 1;
  if (count <= 3) return 2;
  if (count <= 7) return 3;
  return 4;
}

ProblemSpots problem_spots(Ctx &ctx, int32_t hole) {
  ProblemSpots s;
  s.hole = hole;
  if (hole < 1 || hole > 18 || G<int8_t>(ctx, GS(g_holes) + static_cast<uint32_t>(hole) * kRec) == 0) return s;
  const int32_t N = world_n(ctx);
  const uint32_t down = grid_va(ctx, &GameState::g_tileMoodDown), stops = grid_va(ctx, &GameState::g_ballStopCount);
  const uint32_t types = grid_va(ctx, &GameState::g_tileType);
  // the result kept per thread while everything it reads is unchanged (the frame asks twice: the fill and the legend): FNV-1a over
  // the three grids, the hole records' first 0x20 bytes and g_holePoints
  uint64_t key = 1469598103934665603ull;
  auto mix = [&](uint32_t va, uint32_t n) {
    for (uint32_t i = 0; i < n; ++i) key = (key ^ ctx.mem.load<uint8_t>(va + i)) * 1099511628211ull;
  };
  const uint32_t tiles = static_cast<uint32_t>(world_tiles(ctx));
  mix(down, tiles);
  mix(stops, tiles);
  mix(types, tiles);
  for (uint32_t h = 1; h <= 18; ++h) mix(GS(g_holes) + h * kRec, 0x20);
  mix(GS(g_holePoints), 0x18u * 19u);
  key = (key ^ static_cast<uint32_t>(N)) * 1099511628211ull;
  key = (key ^ static_cast<uint32_t>(hole)) * 1099511628211ull;
  struct Cache {
    bool ok = false;
    uint64_t key = 0;
    ProblemSpots s;
  };
  thread_local Cache cache;
  if (cache.ok && cache.key == key) return cache.s;
  for (int32_t t = 0; t < world_tiles(ctx); ++t) {
    const int32_t bad = ctx.mem.load<uint8_t>(down + static_cast<uint32_t>(t));
    const int32_t st = ctx.mem.load<uint8_t>(stops + static_cast<uint32_t>(t));
    const int8_t ty = ctx.mem.load<int8_t>(types + static_cast<uint32_t>(t));
    const bool rough = st > 0 && (ty == 4 || ty == 5);
    if (bad == 0 && !rough) continue;
    if (problem_spots_tile_hole(ctx, t / N, t % N) != hole) continue;
    if (bad > 0) s.bad.push_back(ProblemSpot{t, bad, problem_spots_level(bad)});
    if (rough) s.rough.push_back(ProblemSpot{t, st, 1});
  }
  cache.ok = true;
  cache.key = key;
  cache.s = s;
  return s;
}

uint32_t problem_spots_colour(int32_t kind) { return kind >= 4 ? kSpotsYellow : kSpotsRed; }
int32_t problem_spots_alpha(int32_t kind) { return kSpotsAlpha[std::max(0, std::min(4, kind))]; }

int32_t problem_spots_quads(Ctx &ctx, ProblemQuadSink sink, void *user) {
  if (!problem_spots_active()) return 0;
  const int32_t hole = problem_spots_hole(ctx);
  if (hole <= 0) return 0;
  const ProblemSpots s = problem_spots(ctx, hole);
  const GameState &gs = ctx.gs();
  const int32_t N = world_n(ctx), kFar = 1 << 24;
  const int32_t E = wide_view_margin_w2s(ctx), W = gs.g_screenWidth, H = gs.g_screenHeight, pad = 16;
  // the P39C2 fill's projection (greenline.cpp green_fill_quads): worldToScreen with the far margin, then its exact form
  auto proj = [&](int32_t wx, int32_t wy, int32_t &sx16, int32_t &sy16) {
    int32_t a = 0, b = 0;
    world_to_screen(ctx, wx, wy, a, b, kFar);
    double ex = a, ey = b;
    world_to_screen_exact(wx, wy, a, b, ex, ey);
    sx16 = static_cast<int32_t>(std::lround(ex * 16.0));
    sy16 = static_cast<int32_t>(std::lround(ey * 16.0));
  };
  int32_t n = 0;
  auto quad = [&](int32_t kind, int32_t tile, int32_t inset) {
    const int32_t x0 = ((tile / N) << 10) + inset, y0 = ((tile % N) << 10) + inset, x1 = ((tile / N + 1) << 10) - inset,
                  y1 = ((tile % N + 1) << 10) - inset;
    const int32_t wx[4] = {x0, x1, x1, x0}, wy[4] = {y0, y0, y1, y1};
    int32_t xs[4], ys[4];
    for (int k = 0; k < 4; ++k) proj(wx[k], wy[k], xs[k], ys[k]);
    bool left = true, right = true, above = true, below = true;
    for (int k = 0; k < 4; ++k) {
      left = left && xs[k] < (-E - pad) * 16;
      right = right && xs[k] >= (W + E + pad) * 16;
      above = above && ys[k] < -pad * 16;
      below = below && ys[k] >= (H + pad) * 16;
    }
    if (left || right || above || below) return;
    if (sink) sink(user, kind, xs, ys);
    ++n;
  };
  for (const ProblemSpot &p : s.bad) quad(p.level - 1, p.tile, 0);
  for (const ProblemSpot &p : s.rough) quad(4, p.tile, 0x100);
  return n;
}

std::vector<AdviceLine> problem_spots_legend(Ctx &ctx, int32_t hole) {
  std::vector<AdviceLine> v;
  const ProblemSpots s = problem_spots(ctx, hole);
  v.push_back({fmt("Hole {1} problem spots (M: show / hide)", std::to_string(hole)), kWhite});
  v.push_back({fmt("Bad thoughts here ({1} spots, darker = more)", std::to_string(s.bad.size())), kSpotsRed});
  v.push_back({fmt("Balls stopped in the rough ({1} spots)", std::to_string(s.rough.size())), kSpotsYellow});
  return v;
}

// ---------------------------------------------------------------------------------------------------------------------------
// P37D: the price of a suggested fix (holeadvice.h; re/analysis/course/HOLE_RATING.md section 7). Every rule below is the one the
// frame body's build handler applies (tick_frame.inc): paint = H2_Terrain (the price word [F+0x2c] and the refusals that clear
// [F+0x10]), path = H2_TerrainSpecial (tool 0xa0), object = H2_Build. port/test/test_p37d_fix_costs.py runs those handlers.
namespace {
std::atomic<bool> g_fix_costs{false};
constexpr uint32_t kAttrRec = 0x30;
constexpr int32_t kTypeCount = 23, kFairway = 2, kRough = 4, kDeepRough = 5, kSand = 7, kWater = 17;
int32_t attr_s8(Ctx &ctx, int32_t t, uint32_t off) {
  return G<int8_t>(ctx, GS(g_tileTypeAttrs) + static_cast<uint32_t>(t) * kAttrRec + off);
}
std::string vstr(Ctx &ctx, uint32_t va, uint32_t cap) {
  std::string s;
  for (uint32_t i = 0; i < cap; ++i) {
    const uint8_t ch = ctx.mem.load<uint8_t>(va + i);
    if (ch == 0) break;
    s += static_cast<char>(ch);
  }
  return s;
}
// the tile type's display name (TileTypeAttr +0x00, renamed per course theme), in the current language
std::string type_name(Ctx &ctx, int32_t t) {
  if (t < 0 || t >= kTypeCount) return std::string();
  return lang::tr(vstr(ctx, GS(g_tileTypeAttrs) + static_cast<uint32_t>(t) * kAttrRec, 16));
}
// the build item's name (f_tab_buildItems + 20 t) and the staff row's name (f_ptrtab_4c1464[k], the hire screen's rows)
std::string item_name(Ctx &ctx, int32_t t) { return lang::tr(vstr(ctx, GS(f_tab_buildItems_4c26b0) + 20u * static_cast<uint32_t>(t), 16)); }
// (an unreadable row, as in a test state without the table's strings, falls back to the English word)
std::string staff_name(Ctx &ctx, int32_t k) {
  static const char *const kWord[8] = {"Club Pro", "Celebrity", "Ranger", "Marshall", "Groundskeeper", "Technician", "Soda Vendor",
                                       "Refresher"};
  std::string s;
  try {
    s = vstr(ctx, ctx.mem.load<uint32_t>(GS(f_ptrtab_4c1464) + 4u * static_cast<uint32_t>(k)), 32);
  } catch (const Fault &) {
    s.clear();
  }
  return lang::tr(s.empty() ? kWord[k & 7] : s);
}
constexpr int32_t kStaffMarshal = 3, kStaffGroundskeeper = 4, kSnackBar = 7;
}  // namespace

void fix_costs_set(bool on) { g_fix_costs.store(on); }
bool fix_costs_on() { return g_fix_costs.load(); }

int32_t paint_price(Ctx &ctx, int32_t x, int32_t y, int32_t type) {
  const int32_t N = world_n(ctx);
  if (x < 0 || y < 0 || x >= N || y >= N || type < 0 || type >= kTypeCount) return 0;
  const uint32_t i = static_cast<uint32_t>(x * N + y);
  const int32_t old = ctx.mem.load<int8_t>(grid_va(ctx, &GameState::g_tileType) + i);
  const uint16_t w = ctx.mem.load<uint16_t>(grid_va(ctx, &GameState::g_tileFlags) + 2 * i);
  if (old == type) return 0;                                   // H2_Terrain: the tool equal to the old type ends without a charge
  if (tile_blocked(ctx, x, y) != 0) return 0;                  // tileBlocked clears [F+0x10]
  if (w & (1u << 15)) return 0;                                // the tile word's lock bit clears [F+0x10]
  if (w & (1u << 10)) {   // an object on the tile (objectAt, read as the handler reads it: record -1 wraps below the table)
    const int32_t o = object_at(ctx, x, y);
    const uint32_t r = GS(g_placed_objects) + (static_cast<uint32_t>(o) << 4);
    const int32_t ot = G<int16_t>(ctx, r);
    if (ot == 4 && G<int32_t>(ctx, r + 8) <= 0x10) return 0;   // a small landmark: the click is refused
    // an object wider than one tile: the handler asks before it demolishes; the advisor does not count a tile behind that question
    if (o != -1 && G<int8_t>(ctx, GS(f_tab_buildItems_4c26b0) + 16u + 20u * static_cast<uint32_t>(ot)) > 1) return 0;
  }
  if ((G<uint32_t>(ctx, GS(g_flags)) & (1u << 21)) && (old == 0 || (old == 1 && (w & (1u << 7))))) return 0;  // a tee / cup kept
  return attr_s8(ctx, old, 0x24) + attr_s8(ctx, type, 0x23);   // [F+0x2c]: the old type's +0x24 and the new type's +0x23
}

int32_t path_price(Ctx &ctx, int32_t x, int32_t y) {
  const int32_t N = world_n(ctx);
  if (x < 0 || y < 0 || x >= N || y >= N) return 0;
  const int32_t t = ctx.mem.load<int8_t>(grid_va(ctx, &GameState::g_tileType) + static_cast<uint32_t>(x * N + y));
  int32_t p = t != kWater ? 2 : 15;
  if (!SG_DEFECT(g_defect_path_stairs)) p = path_stairs_price(ctx, x, y, p, false);
  return p;
}

int32_t object_price(Ctx &ctx, int32_t type, int32_t x, int32_t y) {
  if (type < 0 || type > 19 || type == 4 || type == 5 || type == 16 || type == 19) return -1;
  const int32_t level = G<int32_t>(ctx, GS(g_objectTypeLevel) + 4u * static_cast<uint32_t>(type));
  const uint32_t item = GS(f_tab_buildItems_4c26b0) + 20u * static_cast<uint32_t>(type);
  int32_t area = 0;
  if (x >= 0) {
    area = eval_placement_area(ctx, x, y, G<int8_t>(ctx, item + 16) + level, type);
    if (area == -1) return -1;
    if (type == 0) area /= 2;
  }
  const int32_t word = G<int16_t>(ctx, item + 18);
  return static_cast<int32_t>(static_cast<uint32_t>(word) * static_cast<uint32_t>(level + 2)) / 2 + area;
}

int32_t staff_wage(Ctx &ctx, int32_t k) {
  if (k < 0 || k > 7) return 0;
  return G<int8_t>(ctx, GS(f_tab_bytes_4c2e2c) + static_cast<uint32_t>(k));
}

FixTiles fix_tiles(Ctx &ctx, int32_t hole) {
  FixTiles f;
  f.hole = hole;
  if (hole < 1 || hole > 18 || G<int8_t>(ctx, GS(g_holes) + static_cast<uint32_t>(hole) * kRec) == 0) return f;
  const int32_t N = world_n(ctx);
  const uint32_t stops = grid_va(ctx, &GameState::g_ballStopCount), types = grid_va(ctx, &GameState::g_tileType);
  const uint32_t flags = grid_va(ctx, &GameState::g_tileFlags);
  for (int32_t t = 0; t < world_tiles(ctx); ++t) {
    const bool rest = ctx.mem.load<uint8_t>(stops + static_cast<uint32_t>(t)) > 0;
    const bool weeds = (ctx.mem.load<uint16_t>(flags + 2u * static_cast<uint32_t>(t)) & (1u << 11)) != 0;
    if (!rest && !weeds) continue;
    if (problem_spots_tile_hole(ctx, t / N, t % N) != hole) continue;
    const int32_t ty = ctx.mem.load<int8_t>(types + static_cast<uint32_t>(t));
    if (rest && ty >= 0 && ty < kTypeCount) f.rest[ty].push_back(t);
    if (weeds) f.weeds.push_back(t);
  }
  return f;
}

FixCost fix_cost(Ctx &ctx, int32_t hole, int32_t kind, uint32_t word, const FixTiles &ft) {
  FixCost c;
  const int32_t N = world_n(ctx);
  (void)hole;
  // paint `to` over the listed tiles (the sum of each tile's price); a tile the click would not charge is left out
  auto paint_tiles = [&](const std::vector<int32_t> &tiles, int32_t to) {
    c.priced = true;
    c.action = 1;
    c.new_type = to;
    for (int32_t t : tiles) {
      const int32_t p = paint_price(ctx, t / N, t % N, to);
      if (p == 0) continue;
      c.total += p;
      ++c.tiles;
      c.tile_list.push_back(t);
    }
  };
  // one tile of `from` painted `to`: the per-tile price (no tile named)
  auto per_tile = [&](int32_t from, int32_t to) {
    if (from < 0 || from >= kTypeCount || from == to) return;
    c.priced = true;
    c.action = 2;
    c.old_type = from;
    c.new_type = to;
    c.total = attr_s8(ctx, from, 0x24) + attr_s8(ctx, to, 0x23);
    c.text = fmt("    Cost: {1} over {2}, {3} a tile", type_name(ctx, to), type_name(ctx, from), money(c.total));
  };
  const int32_t named = static_cast<int32_t>(static_cast<int16_t>(word & 0xffffu));
  switch (kind) {
    case 0x02: case 0x03: {   // "I'm in the <terrain>": the hole's tiles of that terrain where balls came to rest, to fairway
      if (named < 0 || named >= kTypeCount || named == kFairway) break;
      std::vector<int32_t> tiles;
      if (named == kRough || named == kDeepRough) {   // P37C's "balls stopped in the rough": both rough types
        tiles = ft.rest[kRough];
        tiles.insert(tiles.end(), ft.rest[kDeepRough].begin(), ft.rest[kDeepRough].end());
        std::sort(tiles.begin(), tiles.end());
      } else {
        tiles = ft.rest[named];
      }
      paint_tiles(tiles, kFairway);
      c.old_type = named;
      if (c.tiles > 0) {
        c.text = fmt("    Cost: {1} on {2} landing tiles: {3}", type_name(ctx, kFairway), std::to_string(c.tiles), money(c.total));
      } else {
        c = FixCost();
        per_tile(named, kFairway);
      }
      break;
    }
    case 0x0c:   // "Darn that stupid <tree>": the tree off the line of play, as fairway
      per_tile(named, kFairway);
      break;
    case 0x0d:   // "I drowned it": water pulled back, as rough
      per_tile(kWater, kRough);
      break;
    case 0x04: case kFixTooEasy:   // a hazard near the landing area: sand over fairway
      per_tile(kFairway, kSand);
      break;
    case kFixTooHard: {   // the landing areas eased: every tile of a bad lie (walk byte > 0, updateGolfers' rule) where balls stopped
      std::vector<int32_t> tiles;
      for (int32_t t = 0; t < kTypeCount; ++t)
        if (t != kWater && attr_s8(ctx, t, 0x22) > 0) tiles.insert(tiles.end(), ft.rest[t].begin(), ft.rest[t].end());
      std::sort(tiles.begin(), tiles.end());
      paint_tiles(tiles, kFairway);
      if (c.tiles > 0)
        c.text = fmt("    Cost: {1} on the {2} bad-lie landing tiles: {3}", type_name(ctx, kFairway), std::to_string(c.tiles), money(c.total));
      else
        c = FixCost();
      break;
    }
    case 0x0a: case 0x2b:   // a path around the terrain or the slope: the terrain tool's path, per tile
      c.priced = true;
      c.action = 3;
      c.total = 2;
      c.text = fmt("    Cost: path {1} a tile ({2} over water)", money(2), money(15));
      break;
    case 0x0e: case 0x0f: {   // thirsty / hungry: a Snack Bar
      const int32_t p = object_price(ctx, kSnackBar, -1, -1);
      if (p < 0) break;
      c.priced = true;
      c.action = 4;
      c.object = kSnackBar;
      c.total = p;
      c.text = fmt("    Cost: {1} from {2}, plus clearing the spot", item_name(ctx, kSnackBar), money(p));
      break;
    }
    case 0x14: case 0x18: {   // weeds (TF_WEEDS) on the ball's tile: a groundskeeper clears them
      c.priced = true;
      c.action = 5;
      c.staff = kStaffGroundskeeper;
      c.total = staff_wage(ctx, kStaffGroundskeeper);
      c.tiles = static_cast<int32_t>(ft.weeds.size());
      c.text = c.tiles > 0 ? fmt("    Cost: {1} {2} a week (weeds on {3} tiles of this hole)", staff_name(ctx, kStaffGroundskeeper),
                                 money(c.total), std::to_string(c.tiles))
                           : fmt("    Cost: {1} {2} a week", staff_name(ctx, kStaffGroundskeeper), money(c.total));
      break;
    }
    case 0x15:   // waiting: a marshal
      c.priced = true;
      c.action = 5;
      c.staff = kStaffMarshal;
      c.total = staff_wage(ctx, kStaffMarshal);
      c.text = fmt("    Cost: {1} {2} a week", staff_name(ctx, kStaffMarshal), money(c.total));
      break;
    default:
      break;
  }
  return c;
}

// ---------------------------------------------------------------------------------------------------------------------------
// P37E: challenges (holeadvice.h, gfx.h)
namespace {
std::atomic<bool> g_goals_option{false}, g_goals_shown{false};
std::atomic<int> g_goals_cap_steps{0};
std::atomic<bool> g_goals_reset{false};   // P43A round 2: U pressed, applied by the next challenge_lines
std::atomic<bool> g_hud_panel{false};     // P43A round 2: --overlay-panel
std::mutex g_goals_mu;
ChallengeLoad g_goals_load = nullptr;
ChallengeSave g_goals_save = nullptr;
std::string g_goals_key;
bool g_goals_have = false;
ChallengeRecord g_goals_rec;
std::map<std::string, ChallengeRecord> g_goals_mem;   // the library's store (no app store installed)
constexpr int32_t kCapStep = 50, kCapMin = 50, kCapMax = 5000;

// rateCourseHoles' band test at difficulty d on the hole's recorded plays (n >= 10 judged)
bool band_ok(const HoleAnalysis &a, int32_t d) {
  const bool hard = ((6 - d) * a.n) / 3 + a.par * a.n < a.strokes;
  const bool easy = a.strokes < a.par * a.n - ((3 - d) * a.n) / 6;
  return !hard && !easy;
}
std::string hole_list(const std::vector<int32_t> &h) {   // at most 8 holes named, then "..."
  std::string s;
  for (size_t k = 0; k < h.size() && k < 8; ++k) s += (s.empty() ? "" : ", ") + std::to_string(h[k]);
  if (h.size() > 8) s += ", ...";
  return s;
}
}  // namespace

void challenges_set(bool on) { g_goals_option.store(on); }
bool challenges_option() { return g_goals_option.load(); }
void challenges_set_shown(bool on) { g_goals_shown.store(on); }
bool challenges_shown() { return g_goals_shown.load(); }
bool challenges_toggle() {
  const bool now = !g_goals_shown.load();
  g_goals_shown.store(now);
  return now;
}
bool challenges_active() { return g_goals_option.load() && g_goals_shown.load(); }
void challenges_set_store(ChallengeLoad load, ChallengeSave save) {
  std::lock_guard<std::mutex> g(g_goals_mu);
  g_goals_load = load;
  g_goals_save = save;
  g_goals_have = false;
  g_goals_key.clear();
}
void challenges_cap_step(int dir) { g_goals_cap_steps.fetch_add(dir < 0 ? -1 : 1); }
void challenges_reset_spend() { g_goals_reset.store(true); }
void hud_panel_set(bool on) { g_hud_panel.store(on); }
bool hud_panel_on() { return g_hud_panel.load(); }

// the course's own name (name pool slot 0, the name appendCourseTitle shows first); a course without one is keyed as
// appendCourseTitle names it, by its location's text, plus the course slot g_courseIndex
std::string challenge_course_key(Ctx &ctx) {
  const int16_t off = G<int16_t>(ctx, GS(g_namePoolOffset));
  if (off >= 0 && off < 0x1002) {
    std::string s = vstr(ctx, GS(g_namePool) + static_cast<uint32_t>(off), static_cast<uint32_t>(0x1002 - off));
    if (!s.empty()) return s;
  }
  const int32_t index = ctx.gs().g_courseIndex;
  const int8_t site = (state_arr(ctx, &GameState::g_courseTable) + index).field(&CourseRecord::location_id).get();
  const std::string place = vstr(ctx, (state_arr(ctx, &GameState::f_tab_locations_4c1e90) + int32_t(site)).field(&F_Location::text).va(), 32);
  return place + "#" + std::to_string(index);
}

ChallengeStatus challenge_status(Ctx &ctx, const ChallengeRecord &rec) {
  ChallengeStatus st;
  ChallengeGoal &best = st.goal[0], &top = st.goal[1], &types = st.goal[2], &band = st.goal[3], &same = st.goal[4],
                &budget = st.goal[5];
  for (int32_t h = 1; h <= 18; ++h) {
    const HoleAnalysis a = analyze_hole(ctx, h);
    if (!a.open) continue;
    ++st.open;
    if (a.best100) ++best.have; else best.holes.push_back(h);
    if (a.top18) ++top.have; else top.holes.push_back(h);
    if (a.judged && band_ok(a, 2) && band_ok(a, 3)) ++band.have;
    else if (a.judged) band.holes.push_back(h);
    else ++st.judged_missing;
    if (a.sameness == 0) ++same.have; else same.holes.push_back(h);
    const int32_t spent = a.spent - (rec.has_base ? rec.base[h] : a.spent);
    if (spent > 0) {
      ++budget.need;
      if (spent <= rec.cap) ++budget.have; else budget.holes.push_back(h);
    }
  }
  best.need = top.need = band.need = same.need = st.open;
  best.met = st.open > 0 && best.have == st.open;
  top.met = st.open > 0 && top.have == st.open;
  band.met = st.open > 0 && band.have == st.open;
  same.met = st.open > 0 && same.have == st.open;
  budget.met = budget.need > 0 && budget.have == budget.need;
  st.types_mask = G<uint32_t>(ctx, GS(g_holeNoticeMask));
  types.need = 7;
  for (int32_t k = 1; k <= 7; ++k)
    if (st.types_mask & (1u << k)) ++types.have; else types.holes.push_back(k);
  types.met = types.have == 7;
  return st;
}

std::vector<AdviceLine> challenge_lines(Ctx &ctx) {
  std::vector<AdviceLine> v;
  std::lock_guard<std::mutex> g(g_goals_mu);
  std::string key = challenge_course_key(ctx);
  if (key.empty()) key = "-";
  bool dirty = false;
  if (!g_goals_have || key != g_goals_key) {
    g_goals_key = key;
    g_goals_have = true;
    g_goals_rec = ChallengeRecord();
    bool found = false;
    if (g_goals_load) {
      found = g_goals_load(key, g_goals_rec);
    } else {
      const auto it = g_goals_mem.find(key);
      if (it != g_goals_mem.end()) {
        g_goals_rec = it->second;
        found = true;
      }
    }
    dirty = !found;
  }
  ChallengeRecord &rec = g_goals_rec;
  if (g_goals_reset.exchange(false)) rec.has_base = false;   // P43A round 2: U restarts the count from the spending now
  if (!rec.has_base) {   // the spend baseline: each hole's building spend now
    for (int32_t h = 1; h <= 18; ++h) rec.base[h] = G<int32_t>(ctx, GS(g_holes) + static_cast<uint32_t>(h) * kRec + 0x1f0);
    rec.has_base = true;
    dirty = true;
  }
  if (const int steps = g_goals_cap_steps.exchange(0)) {
    rec.cap = std::max(kCapMin, std::min(kCapMax, rec.cap + steps * kCapStep));
    dirty = true;
  }
  const ChallengeStatus st = challenge_status(ctx, rec);
  for (int k = 0; k < kChallengeGoals; ++k)
    if (st.goal[k].met && !(rec.reached & (1u << k))) {
      rec.reached |= 1u << k;
      dirty = true;
    }
  if (dirty) {
    if (g_goals_save) g_goals_save(key, rec);
    else g_goals_mem[key] = rec;
  }

  v.push_back({lang::tr("Course goals (O: show / hide)"), kHead});
  auto line = [&](int k, std::string s, const std::string &open_list, const char *open_word) {
    const ChallengeGoal &goal = st.goal[k];
    if (!goal.met && !open_list.empty()) s += fmt(open_word, open_list);
    uint32_t col = kWhite;
    if (goal.met) {
      s += lang::tr(" - done");
      col = kGood;
    } else if (rec.reached & (1u << k)) {
      s += lang::tr(" - reached before");
      col = kWarn;
    }
    v.push_back({s, col});
  };
  const std::string open = std::to_string(st.open);
  line(0, fmt("Best 100 on every hole: {1} of {2}", std::to_string(st.goal[0].have), open), hole_list(st.goal[0].holes), ", open: {1}");
  line(1, fmt("Top 18 on every hole: {1} of {2}", std::to_string(st.goal[1].have), open), hole_list(st.goal[1].holes), ", open: {1}");
  {
    std::string miss;
    for (int32_t k : st.goal[2].holes) miss += (miss.empty() ? "" : ", ") + lang::tr(kTypeName[k & 7]);
    line(2, fmt("All seven hole types: {1} of 7", std::to_string(st.goal[2].have)), miss, ", missing: {1}");
  }
  {
    std::string s = fmt("No hole too hard or too easy at Difficult and Impossible: {1} of {2}", std::to_string(st.goal[3].have), open);
    std::string extra = hole_list(st.goal[3].holes);
    if (!st.goal[3].met && st.judged_missing > 0)
      s += fmt(" ({1} not judged yet)", std::to_string(st.judged_missing));
    line(3, s, extra, ", off the band: {1}");
  }
  line(4, fmt("No sameness: {1} of {2} holes", std::to_string(st.goal[4].have), open), hole_list(st.goal[4].holes), ", alike: {1}");
  if (st.goal[5].need == 0)
    line(5, fmt("Budget cap {1} per rebuilt hole: no hole rebuilt yet", money(rec.cap)), "", "");
  else
    line(5, fmt("Budget cap {1} per rebuilt hole: {2} of {3} within", money(rec.cap), std::to_string(st.goal[5].have),
                std::to_string(st.goal[5].need)),
         hole_list(st.goal[5].holes), ", over: {1}");
  int reached = 0;
  for (int k = 0; k < kChallengeGoals; ++k) reached += (rec.reached >> k) & 1u;
  v.push_back({fmt("Reached: {1} of 6   Page Up / Page Down: budget cap   U: restart the spending count", std::to_string(reached)), kGrey});
  return v;
}

namespace {
// ---- test entries (port/test/test_p37_hole_advice.py) ----
// holeAdvice.analyze(hole, out): 32 dwords at out: open, par, n, strokes, judged, too_hard, too_easy, has_delta x3, delta x3,
// notable_bits, type, skill, fun, fun_sub, magazine_skill, takings, same x5, sameness, avg100, hard_avg100, easy_avg100
void a_analyze(Ctx &c, const uint32_t *a, Ret &) {
  const HoleAnalysis h = analyze_hole(c, static_cast<int32_t>(a[0]));
  const int32_t w[32] = {h.open,        h.par,      h.n,        h.strokes,     h.judged,      h.too_hard,  h.too_easy,
                         h.has_delta[0], h.has_delta[1], h.has_delta[2], h.delta[0], h.delta[1], h.delta[2],
                         static_cast<int32_t>(h.notable_bits), h.type, h.skill, h.fun, h.fun_sub, h.magazine_skill,
                         h.takings,     h.same[0],  h.same[1],  h.same[2],     h.same[3],     h.same[4],   h.sameness,
                         h.avg100,      h.hard_avg100, h.easy_avg100, 0, 0, 0};
  for (uint32_t k = 0; k < 32; ++k) c.mem.store<int32_t>(a[1] + 4 * k, w[k]);
}
// holeAdvice.lines(hole, out, cap): the lines joined by '\n', NUL-terminated, at most cap bytes; returns the length
void a_lines(Ctx &c, const uint32_t *a, Ret &r) {
  std::string s;
  for (const AdviceLine &l : hole_advice_lines(c, static_cast<int32_t>(a[0]))) s += l.text + "\n";
  if (a[2] == 0) return;
  const size_t n = std::min<size_t>(s.size(), a[2] - 1);
  for (size_t i = 0; i < n; ++i) c.mem.store<uint8_t>(a[1] + static_cast<uint32_t>(i), static_cast<uint8_t>(s[i]));
  c.mem.store<uint8_t>(a[1] + static_cast<uint32_t>(n), 0);
  r.set_u32(static_cast<uint32_t>(n));
}
// holeAdvice.comment(kind, hole, out, cap): the game's text of comment `kind` at out (NUL-terminated); returns the tone word
void a_comment(Ctx &c, const uint32_t *a, Ret &r) {
  uint32_t tone = 0;
  const std::string s = comment_text(c, static_cast<int32_t>(a[0]), 0, static_cast<int32_t>(a[1]), tone);
  if (a[3] != 0) {
    const size_t n = std::min<size_t>(s.size(), a[3] - 1);
    for (size_t i = 0; i < n; ++i) c.mem.store<uint8_t>(a[2] + static_cast<uint32_t>(i), static_cast<uint8_t>(s[i]));
    c.mem.store<uint8_t>(a[2] + static_cast<uint32_t>(n), 0);
  }
  r.set_u32(tone);
}
// holeAdvice.course(out, cap): the overview's lines joined by '\n' (cells by '\t'); returns the length
void a_course(Ctx &c, const uint32_t *a, Ret &r) {
  std::string s;
  for (const AdviceLine &l : course_overview_lines(c)) s += l.text + "\n";
  if (a[1] == 0) return;
  const size_t n = std::min<size_t>(s.size(), a[1] - 1);
  for (size_t i = 0; i < n; ++i) c.mem.store<uint8_t>(a[0] + static_cast<uint32_t>(i), static_cast<uint8_t>(s[i]));
  c.mem.store<uint8_t>(a[0] + static_cast<uint32_t>(n), 0);
  r.set_u32(static_cast<uint32_t>(n));
}
// ---- P37C test entries (port/test/test_p37c_problem_spots.py) ----
// problemSpots.select(hole, out, cap): the hole's spots as 3 dwords each (kind 0 bad / 1 rough, tile, count), at most cap;
// returns the number of spots
void a_spots_select(Ctx &c, const uint32_t *a, Ret &r) {
  const ProblemSpots s = problem_spots(c, static_cast<int32_t>(a[0]));
  uint32_t k = 0;
  auto put = [&](int32_t kind, const ProblemSpot &p) {
    if (k < a[2]) {
      c.mem.store<int32_t>(a[1] + 12 * k, kind);
      c.mem.store<int32_t>(a[1] + 12 * k + 4, p.tile);
      c.mem.store<int32_t>(a[1] + 12 * k + 8, p.count);
    }
    ++k;
  };
  for (const ProblemSpot &p : s.bad) put(0, p);
  for (const ProblemSpot &p : s.rough) put(1, p);
  r.set_u32(k);
}
// problemSpots.hole(): the selected hole; problemSpots.tileHole(x, y): the hole tile (x, y) belongs to
void a_spots_hole(Ctx &c, const uint32_t *, Ret &r) { r.set_i32(problem_spots_hole(c)); }
void a_spots_tile_hole(Ctx &c, const uint32_t *a, Ret &r) {
  r.set_i32(problem_spots_tile_hole(c, static_cast<int32_t>(a[0]), static_cast<int32_t>(a[1])));
}
// problemSpots.option(on, shown): sets the app option and the toggle; returns the previous option | shown << 1
void a_spots_option(Ctx &, const uint32_t *a, Ret &r) {
  r.set_i32((problem_spots_option() ? 1 : 0) | (problem_spots_shown() ? 2 : 0));
  problem_spots_set(a[0] != 0);
  problem_spots_set_shown(a[1] != 0);
}
// problemSpots.quads(out, cap): the frame's quads as the frame code hands them to the fill: 9 dwords each (kind, x1..x4, y1..y4),
// at most cap; returns the number of quads (0 when the option or the toggle is off)
struct QuadOut {
  Ctx *c;
  uint32_t out, cap, k;
};
void quad_out(void *u, int32_t kind, const int32_t *xs, const int32_t *ys) {
  QuadOut &q = *static_cast<QuadOut *>(u);
  if (q.k < q.cap) {
    const uint32_t b = q.out + 36 * q.k;
    q.c->mem.store<int32_t>(b, kind);
    for (uint32_t j = 0; j < 4; ++j) {
      q.c->mem.store<int32_t>(b + 4 + 4 * j, xs[j]);
      q.c->mem.store<int32_t>(b + 20 + 4 * j, ys[j]);
    }
  }
  ++q.k;
}
void a_spots_quads(Ctx &c, const uint32_t *a, Ret &r) {
  QuadOut q{&c, a[0], a[1], 0};
  r.set_i32(problem_spots_quads(c, quad_out, &q));
}
// problemSpots.legend(hole, out, cap): the legend's lines joined by '\n'; returns the length
void a_spots_legend(Ctx &c, const uint32_t *a, Ret &r) {
  std::string s;
  for (const AdviceLine &l : problem_spots_legend(c, static_cast<int32_t>(a[0]))) s += l.text + "\n";
  if (a[2] == 0) return;
  const size_t n = std::min<size_t>(s.size(), a[2] - 1);
  for (size_t i = 0; i < n; ++i) c.mem.store<uint8_t>(a[1] + static_cast<uint32_t>(i), static_cast<uint8_t>(s[i]));
  c.mem.store<uint8_t>(a[1] + static_cast<uint32_t>(n), 0);
  r.set_u32(static_cast<uint32_t>(n));
}
// ---- P37D test entries (port/test/test_p37d_fix_costs.py) ----
// fixCost.paint(x, y, type) / fixCost.path(x, y) / fixCost.object(type, x, y) / fixCost.wage(k): the prices (cash / 100 units)
void a_fc_paint(Ctx &c, const uint32_t *a, Ret &r) {
  r.set_i32(paint_price(c, static_cast<int32_t>(a[0]), static_cast<int32_t>(a[1]), static_cast<int32_t>(a[2])));
}
void a_fc_path(Ctx &c, const uint32_t *a, Ret &r) { r.set_i32(path_price(c, static_cast<int32_t>(a[0]), static_cast<int32_t>(a[1]))); }
void a_fc_object(Ctx &c, const uint32_t *a, Ret &r) {
  r.set_i32(object_price(c, static_cast<int32_t>(a[0]), static_cast<int32_t>(a[1]), static_cast<int32_t>(a[2])));
}
void a_fc_wage(Ctx &c, const uint32_t *a, Ret &r) { r.set_i32(staff_wage(c, static_cast<int32_t>(a[0]))); }
// fixCost.fix(hole, kind, word, out, cap): priced, action, tiles, total, new_type, old_type, object, staff, then the summed tiles
// (at most cap - 8 dwords); returns the number of summed tiles
void a_fc_fix(Ctx &c, const uint32_t *a, Ret &r) {
  const int32_t hole = static_cast<int32_t>(a[0]);
  const FixCost f = fix_cost(c, hole, static_cast<int32_t>(a[1]), a[2], fix_tiles(c, hole));
  const int32_t w[8] = {f.priced, f.action, f.tiles, f.total, f.new_type, f.old_type, f.object, f.staff};
  for (uint32_t k = 0; k < 8 && k < a[4]; ++k) c.mem.store<int32_t>(a[3] + 4 * k, w[k]);
  for (uint32_t k = 0; k < f.tile_list.size() && k + 8 < a[4]; ++k) c.mem.store<int32_t>(a[3] + 32 + 4 * k, f.tile_list[k]);
  r.set_i32(static_cast<int32_t>(f.tile_list.size()));
}
// fixCost.option(on): sets the option; returns the previous value
void a_fc_option(Ctx &, const uint32_t *a, Ret &r) {
  r.set_i32(fix_costs_on() ? 1 : 0);
  fix_costs_set(a[0] != 0);
}
// ---- P37E test entries (port/test/test_p37e_challenges.py) ----
// challenges.status(out): per goal met, have, need (18 dwords), then open, judged_missing, types_mask; the record in use is the
// course's current one (as challenge_lines keeps it) or, before any page, a fresh one
void a_ch_status(Ctx &c, const uint32_t *a, Ret &) {
  ChallengeRecord rec;
  {
    std::lock_guard<std::mutex> g(g_goals_mu);
    if (g_goals_have) rec = g_goals_rec;
  }
  const ChallengeStatus st = challenge_status(c, rec);
  uint32_t k = 0;
  for (int i = 0; i < kChallengeGoals; ++i) {
    c.mem.store<int32_t>(a[0] + 4 * k++, st.goal[i].met ? 1 : 0);
    c.mem.store<int32_t>(a[0] + 4 * k++, st.goal[i].have);
    c.mem.store<int32_t>(a[0] + 4 * k++, st.goal[i].need);
  }
  c.mem.store<int32_t>(a[0] + 4 * k++, st.open);
  c.mem.store<int32_t>(a[0] + 4 * k++, st.judged_missing);
  c.mem.store<uint32_t>(a[0] + 4 * k++, st.types_mask);
}
// challenges.lines(out, cap): the page's lines joined by '\n'; returns the length
void a_ch_lines(Ctx &c, const uint32_t *a, Ret &r) {
  std::string s;
  for (const AdviceLine &l : challenge_lines(c)) s += l.text + "\n";
  if (a[1] == 0) return;
  const size_t n = std::min<size_t>(s.size(), a[1] - 1);
  for (size_t i = 0; i < n; ++i) c.mem.store<uint8_t>(a[0] + static_cast<uint32_t>(i), static_cast<uint8_t>(s[i]));
  c.mem.store<uint8_t>(a[0] + static_cast<uint32_t>(n), 0);
  r.set_u32(static_cast<uint32_t>(n));
}
// challenges.option(on, shown): sets the option and the toggle; returns the previous option | shown << 1
void a_ch_option(Ctx &, const uint32_t *a, Ret &r) {
  r.set_i32((challenges_option() ? 1 : 0) | (challenges_shown() ? 2 : 0));
  challenges_set(a[0] != 0);
  challenges_set_shown(a[1] != 0);
}
// challenges.reset(): forgets the in-memory records and the course in use (test isolation); challenges.capStep(dir)
void a_ch_reset(Ctx &, const uint32_t *, Ret &) {
  std::lock_guard<std::mutex> g(g_goals_mu);
  g_goals_mem.clear();
  g_goals_have = false;
  g_goals_key.clear();
  g_goals_cap_steps.store(0);
  g_goals_reset.store(false);
}
void a_ch_cap(Ctx &, const uint32_t *a, Ret &) { challenges_cap_step(static_cast<int32_t>(a[0])); }
// challenges.resetSpend(): U on the goals page (applied by the next challenges.lines)
void a_ch_reset_spend(Ctx &, const uint32_t *, Ret &) { challenges_reset_spend(); }
// challenges.panel(on): sets the overlay panel option (gfx.h hud_panel_set); returns the previous value
void a_ch_panel(Ctx &, const uint32_t *a, Ret &r) {
  r.set_i32(hud_panel_on() ? 1 : 0);
  hud_panel_set(a[0] != 0);
}
// challenges.record(out): the course's record in use: has, cap, reached, has_base, base[1..18] (22 dwords)
void a_ch_record(Ctx &c, const uint32_t *a, Ret &) {
  std::lock_guard<std::mutex> g(g_goals_mu);
  c.mem.store<int32_t>(a[0], g_goals_have ? 1 : 0);
  c.mem.store<int32_t>(a[0] + 4, g_goals_rec.cap);
  c.mem.store<uint32_t>(a[0] + 8, g_goals_rec.reached);
  c.mem.store<int32_t>(a[0] + 12, g_goals_rec.has_base ? 1 : 0);
  for (uint32_t h = 1; h <= 18; ++h) c.mem.store<int32_t>(a[0] + 12 + 4 * h, g_goals_rec.base[h]);
}
int g_negctl_holeadvice = 0;
const FuncDef kFuncs[] = {
    {"fixCost.paint", "default", "int", 3, 0, a_fc_paint, &g_negctl_holeadvice},
    {"fixCost.path", "default", "int", 2, 0, a_fc_path, &g_negctl_holeadvice},
    {"fixCost.object", "default", "int", 3, 0, a_fc_object, &g_negctl_holeadvice},
    {"fixCost.wage", "default", "int", 1, 0, a_fc_wage, &g_negctl_holeadvice},
    {"fixCost.fix", "default", "int", 5, 0, a_fc_fix, &g_negctl_holeadvice},
    {"fixCost.option", "default", "int", 1, 0, a_fc_option, &g_negctl_holeadvice},
    {"challenges.status", "default", "void", 1, 0, a_ch_status, &g_negctl_holeadvice},
    {"challenges.lines", "default", "int", 2, 0, a_ch_lines, &g_negctl_holeadvice},
    {"challenges.option", "default", "int", 2, 0, a_ch_option, &g_negctl_holeadvice},
    {"challenges.reset", "default", "void", 0, 0, a_ch_reset, &g_negctl_holeadvice},
    {"challenges.capStep", "default", "void", 1, 0, a_ch_cap, &g_negctl_holeadvice},
    {"challenges.resetSpend", "default", "void", 0, 0, a_ch_reset_spend, &g_negctl_holeadvice},
    {"challenges.panel", "default", "int", 1, 0, a_ch_panel, &g_negctl_holeadvice},
    {"challenges.record", "default", "void", 1, 0, a_ch_record, &g_negctl_holeadvice},
    {"problemSpots.select", "default", "int", 3, 0, a_spots_select, &g_negctl_holeadvice},
    {"problemSpots.hole", "default", "int", 0, 0, a_spots_hole, &g_negctl_holeadvice},
    {"problemSpots.tileHole", "default", "int", 2, 0, a_spots_tile_hole, &g_negctl_holeadvice},
    {"problemSpots.option", "default", "int", 2, 0, a_spots_option, &g_negctl_holeadvice},
    {"problemSpots.quads", "default", "int", 2, 0, a_spots_quads, &g_negctl_holeadvice},
    {"problemSpots.legend", "default", "int", 3, 0, a_spots_legend, &g_negctl_holeadvice},
    {"holeAdvice.course", "default", "int", 2, 0, a_course, &g_negctl_holeadvice},
    {"holeAdvice.analyze", "default", "void", 2, 0, a_analyze, &g_negctl_holeadvice},
    {"holeAdvice.lines", "default", "int", 3, 0, a_lines, &g_negctl_holeadvice},
    {"holeAdvice.comment", "default", "int", 4, 0, a_comment, &g_negctl_holeadvice},
};
}  // namespace

extern const ModuleDef kModule_holeadvice = {"holeadvice", kFuncs, sizeof(kFuncs) / sizeof(kFuncs[0])};

}  // namespace portsim
