// P42B item 3: the terrain palette's tree buttons from the world art (portsim/sim/gfx_tthumb.h has the contract and the
// measurements; notes log/roadmap/P42/P42B_notes.md). Functions of the original are cited by name.
#if defined(_MSC_VER) && !defined(_CRT_SECURE_NO_WARNINGS)
#define _CRT_SECURE_NO_WARNINGS
#endif
#include "portsim/sim/gfx_tthumb.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>

#include "commands_internal.h"   // cm::call_peer (cellAt)
#include "gfx_body.h"
#include "portsim/ptr.h"
#include "portsim/registry.h"   // SG_NEGCTL
#include "portsim/sim/gfx.h"
#include "portsim/sim/gfx_hud.h"   // gfxh::palette_of

namespace portsim {

extern int g_negctl_uvgame;   // gfx_uvgame.cpp

namespace {

struct TtEntry {
  int8_t t, r;
  int16_t bank;
  int8_t facing;
  int16_t tag;              // the palette object g_images + 0x58 * tag
  int16_t off[6];           // per look k: (x, y) of the bounding box's top left from the look's kept pixel (0, 0)
};
#include "gfx_tthumb_table.inc"

constexpr int32_t kStripX = 0x208, kStripStep = 0x50, kRowStep = 0x96;   // loadWorldAssets' tool-strip cut (gfx_hud.cpp b_world_images)

const TtEntry *entry(int t, int r) {
  for (const TtEntry &e : kTt)
    if (e.t == t && e.r == r) return &e;
  return nullptr;
}

// the grown frame's body pixels over its bounding box (body and shadow-plane pixels), premultiplied RGBA bytes
struct Comp {
  int32_t w = 0, h = 0;
  std::vector<uint8_t> px;
};
std::mutex &mu() {
  static std::mutex m;
  return m;
}
std::map<std::string, std::shared_ptr<const Comp>> &comps() {
  static std::map<std::string, std::shared_ptr<const Comp>> c;
  return c;
}

inline uint8_t c5to8(uint16_t w, int sh) {
  const uint32_t l = (w >> sh) & 31u;
  return static_cast<uint8_t>((l << 3) | (l >> 2));
}

// cellAt(bank, grown frame, facing) from the backend's cells (the cell the course view draws for a grown tree: mainLoop's growth
// counter ends at g_sheetCols[bank] - 1), its payload through the palette object: 0xfe / 0xff transparent, 0xf8..0xfd the shadow plane
// (bounds only: the scene draws the shadow), the rest the palette word
std::shared_ptr<const Comp> compose(Gfx &g, Ctx &ctx, const TtEntry &e) {
  const int32_t cols = ctx.gs().g_sheetCols[e.bank];
  if (cols <= 0) return nullptr;
  const uint32_t key = cm::call_peer(ctx, "cellAt", {static_cast<uint32_t>(e.bank), static_cast<uint32_t>(cols - 1),
                                                     static_cast<uint32_t>(e.facing)}).eax;
  auto it = g.sprites.find(key);
  if (it == g.sprites.end() || it->second.w <= 0 || it->second.h <= 0) return nullptr;
  const Sprite8 &s = it->second;
  int32_t x0 = s.w, y0 = s.h, x1 = -1, y1 = -1;
  for (int32_t j = 0; j < s.h; ++j)
    for (int32_t i = 0; i < s.w; ++i)
      if (s.px[static_cast<size_t>(j) * static_cast<size_t>(s.w) + static_cast<size_t>(i)] < 0xfe) {
        x0 = std::min(x0, i);
        y0 = std::min(y0, j);
        x1 = std::max(x1, i);
        y1 = std::max(y1, j);
      }
  if (x1 < x0) return nullptr;
  const uint32_t pal_obj = state_va(ctx, &GameState::g_images) + 0x58u * static_cast<uint32_t>(e.tag);
  const std::array<uint16_t, 256> *pobj = gfxh::palette_of(g, pal_obj, false);
  const uint16_t *pal = pobj ? pobj->data() : s.pal.data();
  auto c = std::make_shared<Comp>();
  c->w = x1 - x0 + 1;
  c->h = y1 - y0 + 1;
  c->px.assign(static_cast<size_t>(c->w) * static_cast<size_t>(c->h) * 4u, 0);
  for (int32_t j = 0; j < c->h; ++j)
    for (int32_t i = 0; i < c->w; ++i) {
      const uint8_t b = s.px[static_cast<size_t>(j + y0) * static_cast<size_t>(s.w) + static_cast<size_t>(i + x0)];
      if (b >= 0xf8) continue;
      uint8_t *d = &c->px[(static_cast<size_t>(j) * static_cast<size_t>(c->w) + static_cast<size_t>(i)) * 4u];
      const uint16_t w = pal[b];
      d[0] = c5to8(w, 10);
      d[1] = c5to8(w, 5);
      d[2] = c5to8(w, 0);
      d[3] = 255;
    }
  return c;
}

std::string key_of(int t, int r) {
  char b[24];
  std::snprintf(b, sizeof b, "%d.%d", t, r);
  return b;
}

struct TtRun {
  int t = 0, r = 0;
  int32_t x = 0, y = 0;
};
// "uvg:T<t>.<r> <x> <y>"
bool parse(const std::string &text, TtRun &r) {
  if (!tthumb_is_text(text)) return false;
  int t, row, n = 0;
  long x, y;
  if (std::sscanf(text.c_str() + 5, "%d.%d %ld %ld%n", &t, &row, &x, &y, &n) != 4) return false;
  if (static_cast<size_t>(n) + 5 != text.size() || t < 0 || t > 3 || row < 0 || row > 2) return false;
  if (std::labs(x) > 100000 || std::labs(y) > 100000) return false;
  r.t = t;
  r.r = row;
  r.x = static_cast<int32_t>(x);
  r.y = static_cast<int32_t>(y);
  return true;
}

// the sheet names loadWorldAssets loads per course type (Image8::name: lower case, forward slashes), matched on the theme word
const char *const kThemeWord[4] = {"parkland", "desert", "tropical", "links"};

}  // namespace

bool tthumb_is_strip(const Sprite8 &s) {
  if (s.sheet.empty() || s.sx < kStripX || s.sy < 0) return false;
  if (s.sheet.find("terrainbuttons") == std::string::npos) return false;
  return (s.sx - kStripX) % kStripStep == 0 && (s.sx - kStripX) / kStripStep <= 2 && s.sy % kRowStep == 0 && s.sy / kRowStep <= 2;
}

std::string tthumb_text(Gfx &g, Ctx &ctx, const Sprite8 &s, int32_t x, int32_t y) {
  if (SG_NEGCTL(g_negctl_uvgame) == 9 || !tthumb_is_strip(s)) return {};
  const int t = static_cast<int>(static_cast<int8_t>(ctx.mem.load<uint8_t>(state_va(ctx, &GameState::g_courseType))));
  if (t < 0 || t > 3 || s.sheet.find(kThemeWord[t]) == std::string::npos) return {};
  const int k = (s.sx - kStripX) / kStripStep, r = s.sy / kRowStep;
  const TtEntry *e = entry(t, r);
  if (e == nullptr) return {};   // no world frame is this icon's tree: its art
  const std::string key = key_of(t, r);
  bool have;
  {
    std::lock_guard<std::mutex> l(mu());
    have = comps().count(key) != 0;
  }
  if (!have) {
    std::shared_ptr<const Comp> c = compose(g, ctx, *e);
    if (!c) return {};   // no world cell held (the course's sheets not loaded): the art
    std::lock_guard<std::mutex> l(mu());
    comps()[key] = c;
  }
  char b[64];
  std::snprintf(b, sizeof b, "uvg:T%s %d %d", key.c_str(), static_cast<int>(x + e->off[2 * k]), static_cast<int>(y + e->off[2 * k + 1]));
  return b;
}

bool tthumb_bounds(const std::string &text, float &x0, float &y0, float &x1, float &y1) {
  TtRun r;
  if (!parse(text, r)) return false;
  std::shared_ptr<const Comp> c;
  {
    std::lock_guard<std::mutex> l(mu());
    auto it = comps().find(key_of(r.t, r.r));
    if (it != comps().end()) c = it->second;
  }
  const int32_t w = c ? c->w : 0, h = c ? c->h : 0;
  x0 = static_cast<float>(std::max(r.x, 0));
  y0 = static_cast<float>(std::max(r.y, 0));
  x1 = std::max(x0, static_cast<float>(std::min(r.x + w, 800)));
  y1 = std::max(y0, static_cast<float>(std::min(r.y + h, 600)));
  return true;
}

bool tthumb_render(const std::string &text, double sx, double sy, double ox, double oy, int32_t px0, int32_t py0, int32_t w, int32_t h,
                   std::vector<float> &prem) {
  TtRun r;
  if (!parse(text, r)) return false;
  if (prem.size() != static_cast<size_t>(std::max(0, w)) * static_cast<size_t>(std::max(0, h)) * 4u)
    prem.assign(static_cast<size_t>(std::max(0, w)) * static_cast<size_t>(std::max(0, h)) * 4u, 0.f);
  std::shared_ptr<const Comp> c;
  {
    std::lock_guard<std::mutex> l(mu());
    auto it = comps().find(key_of(r.t, r.r));
    if (it != comps().end()) c = it->second;
  }
  if (!c || w <= 0 || h <= 0) return true;
  // exact area coverage (gfx_bthumb.cpp's resampling at scale 1): a target pixel's square maps to a rectangle of the composite, each
  // texel counted by the part of it inside; crisp texels with a one-pixel soft edge when enlarging
  struct Span {
    int32_t j0 = 0;
    std::vector<float> wt;
  };
  auto spans = [&](int32_t a0, int32_t a1, double s, double o, int32_t d) {
    std::vector<Span> v(static_cast<size_t>(std::max(0, a1 - a0)));
    for (int32_t q = a0; q < a1; ++q) {
      const double X0 = (q - o) / s - d, X1 = (q + 1 - o) / s - d;
      Span &sp = v[static_cast<size_t>(q - a0)];
      sp.j0 = static_cast<int32_t>(std::floor(X0));
      const int32_t j1 = static_cast<int32_t>(std::ceil(X1));
      const double inv = 1.0 / (X1 - X0);
      for (int32_t j = sp.j0; j < j1; ++j)
        sp.wt.push_back(static_cast<float>(std::max(0.0, std::min(X1, j + 1.0) - std::max(X0, static_cast<double>(j))) * inv));
    }
    return v;
  };
  const int32_t ci0 = std::max(px0, static_cast<int32_t>(std::floor(r.x * sx + ox)));
  const int32_t ci1 = std::min(px0 + w, static_cast<int32_t>(std::ceil((r.x + c->w) * sx + ox)));
  const int32_t cj0 = std::max(py0, static_cast<int32_t>(std::floor(r.y * sy + oy)));
  const int32_t cj1 = std::min(py0 + h, static_cast<int32_t>(std::ceil((r.y + c->h) * sy + oy)));
  if (ci1 <= ci0 || cj1 <= cj0) return true;
  const std::vector<Span> xs = spans(ci0, ci1, sx, ox, r.x), ys = spans(cj0, cj1, sy, oy, r.y);
  for (int32_t py = cj0; py < cj1; ++py) {
    const Span &SY = ys[static_cast<size_t>(py - cj0)];
    for (int32_t px = ci0; px < ci1; ++px) {
      const Span &SX = xs[static_cast<size_t>(px - ci0)];
      float acc[4] = {0, 0, 0, 0};
      for (size_t b = 0; b < SY.wt.size(); ++b) {
        const int32_t yy = SY.j0 + static_cast<int32_t>(b);
        if (yy < 0 || yy >= c->h) continue;
        for (size_t a = 0; a < SX.wt.size(); ++a) {
          const int32_t xx = SX.j0 + static_cast<int32_t>(a);
          if (xx < 0 || xx >= c->w) continue;
          const float wgt = SY.wt[b] * SX.wt[a];
          const uint8_t *p = &c->px[(static_cast<size_t>(yy) * static_cast<size_t>(c->w) + static_cast<size_t>(xx)) * 4u];
          for (int k = 0; k < 4; ++k) acc[k] += wgt * p[k];
        }
      }
      const float cov = std::min(acc[3] / 255.f, 1.f);
      if (cov <= 0.f) continue;
      float *d = &prem[(static_cast<size_t>(py - py0) * static_cast<size_t>(w) + static_cast<size_t>(px - px0)) * 4u];
      for (int q = 0; q < 3; ++q) d[q] = acc[q] + (1.f - cov) * d[q];   // acc: premultiplied 0..255 (alpha 255 = colour as is)
      d[3] = cov + (1.f - cov) * d[3];
    }
  }
  return true;
}

// ------------------------------------------------------------------------------------------------ test entries
namespace {
// tthumb.entries(): the table's entries (course type x row with a world tree)
void a_entries(Ctx &, const uint32_t *, Ret &r) { r.set_i32(static_cast<int32_t>(sizeof(kTt) / sizeof(kTt[0]))); }
// tthumb.prepared(): the composed trees held (one per course type and row drawn with the theme on)
void a_prepared(Ctx &, const uint32_t *, Ret &r) {
  std::lock_guard<std::mutex> l(mu());
  r.set_i32(static_cast<int32_t>(comps().size()));
}
const FuncDef kFuncs[] = {
    {"tthumb.entries", "default", "int", 0, 0, a_entries, &g_negctl_uvgame},
    {"tthumb.prepared", "default", "int", 0, 0, a_prepared, &g_negctl_uvgame},
};
}  // namespace

extern const ModuleDef kModule_gfx_tthumb = {"gfx_tthumb", kFuncs, sizeof(kFuncs) / sizeof(kFuncs[0])};

}  // namespace portsim
