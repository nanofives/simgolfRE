// Terrain::drawLine through the port's model of Windows' generic GL antialiased lines, and the exe's line drawers over it
// (roadmap S3.8). What the original does and what was measured: portsim/sim/terrain_overlay.h and log/roadmap/S3/8_notes.md.
//
// Module `terrain_overlay`: one test entry, overlay.rasterLine(buf, w, h, x1, y1, x2, y2, colour, width, alpha, flags, prev_width),
// draws one drawLine into a w x h RGB555 buffer of the address space at buf (flags bit 0 = the flip byte, bit 1 = no GL context;
// prev_width = the line width before the call as float bits, 0 = GL's default 1.0) and returns the pixels written. The gfx bodies
// (drawMapLine, drawMinimapSegment, setLinePoint, lineTo, drawCircle) are listed in gfx_terrain.cpp's family table.
#define _CRT_SECURE_NO_WARNINGS   // the development dump (SG_OVERLAY_DUMP) uses fopen / getenv
#include "portsim/sim/terrain_overlay.h"

#include <algorithm>
#include <atomic>  // P22C fix 3
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "gfx_body.h"
#include "portsim/arith.h"
#include "portsim/sim/perf.h"  // P15A: detail counters
#include "portsim/sim/gfx.h"   // P15A fix 3: gfx_world_op
#include "portsim/sim/gfx_scene.h"   // P23D fix 4: gfxs::bubble_bar
#include "portsim/ptr.h"
#include "portsim/sim/bridge.h"
#include "portsim/sim/gl_raster.h"
#include "portsim/sim/terrain_api.h"
#include "portsim/sim/terrain_live.h"
#include "portsim/sim/terrain_state.h"
#include "portsim/sim/util.h"

namespace portsim {

int g_negctl_terrain_overlay = 0;

// P39C2 (gfx.h): the frame's green highlight quads, one list per thread (the frame's thread fills it, the body reads it)
std::vector<int32_t> &gfx_green_fill_quads() {
  thread_local std::vector<int32_t> q;
  return q;
}
// P37C (gfx.h): per-quad colour and alpha for the same drop (2 words a quad); empty = the drop's own (P39C2)
std::vector<uint32_t> &gfx_fill_quad_styles() {
  thread_local std::vector<uint32_t> s;
  return s;
}

namespace overlay {
namespace {

int mode() { return SG_NEGCTL(g_negctl_terrain_overlay); }

// the line rule (roadmap S3.24; log/roadmap/S3/24_notes.md). Default 2: per column of the major axis the generic GL draws
// N = floor(w * L / |major|) + 2 pixels, the pixel centres whose minor offset o from the line centre, times the tie sign, lies in
// [-N/2, N/2); the tie sign is sign(dx) * sign(dy) for an x-major line and sign(dx) for a y-major one. 0 = S3.8's model (no span);
// development variants: 1 = the sign of the minor delta, 3 = sign(dx) * sign(dy) on both axes, 4 = +1, 5 = -1, 6 = no tie decision
// (|o| <= N/2 + kSpanSlack), 7 = x-major sign(dx) * sign(dy), y-major -sign(dx) * sign(dy). Set by overlay.setRule or,
// before that, by SG_OVERLAY_RULE; negative control 11 = rule 0.
// Roadmap S3.31 (log/roadmap/S3/31_notes.md): 8 = rule 2's footprint with the ends through the generic GL's float32 vertex
// stage (float_ends below) instead of the double snap; 9 (the default) = rule 8 plus the second-vertex holes (second_vertex_hole
// below). Negative control 12 = the double snap of the ends under rules 8 / 9, 13 = no holes under rule 9.
constexpr double kSpanSlack = 0.002;
int g_line_rule = -1;
int line_rule() {
  if (g_line_rule < 0) {
    const char *e = std::getenv("SG_OVERLAY_RULE");
    g_line_rule = (e && *e) ? std::atoi(e) : 9;
  }
  return g_line_rule;
}

// THE FLOAT32 VERTEX STAGE (roadmap S3.31): drawLine's glVertex2i ends through glOrtho's matrix as the generic GL keeps it (each
// element computed in double, stored as float; the modelview is the identity, so the MVP is the projection), clip = m12 + v * m0
// per axis with every operation in float (GlRaster's vertex rule, roadmap S3.21); the segment is clipped in clip space against
// x >= -1, x <= 1, y >= -1, y <= 1 in that order (w = 1), t = d_in / (d_in - d_out) and the new end = in + t (out - in) per
// coordinate in float, from the inside end; window = float(ndc * float(h - 2^-8)) + h, rounded half to even to 2^-8 (h the
// viewport's half-size). Measured against the real GL (log/roadmap/S3/31_score.py): on S3.24's probe sets and the 9,534 dumped
// game calls it changes no pixel the double snap had right and fixes 170; the double snap differs from it at the integer
// coordinates x 200 and 599 and at ends the clip moved. Returns false when the segment lies outside the viewport.
// THE SECOND-VERTEX HOLES (roadmap S3.31, U-1826): at the second end b of a segment the generic GL generates no fragment for
// some pixels inside the end cap. In the segment's canonical frame (u along the major axis and v along the minor one, both
// increasing from the first end a to b, origin b; s = |minor / major|), with o = v - u s the pixel centre's minor offset from the
// line centre, N the span count and q = u' + v' s, a pixel is left out when 0 < frac(o + N/2) < 1 - s (its row held the same span
// cell in the previous column) and q > 1 - sqrt(1 + s^2) / 2 (it lies beyond the end cap q = sqrt(1 + s^2) / 2 mirrored about the
// perpendicular through b + (0.5, 0)). q is measured from b' = a + round(b - a) per axis (the first end plus the rounded delta:
// where the 2^-8 snap moved b but not a, the real GL keeps the pixels a q from b would leave out), o from b; a, b are the ends
// before the clip (a clipped second end leaves no hole on screen). A segment whose first end the clip moved gets no holes: on such
// lines the real GL kept pixels this rule leaves out (two of the unit scenes' lines, U-1982). Exact ties are kept
// (kHoleEps). Measured with glreplay on dense sub-pixel samples of the canonical plane (log/roadmap/S3/31_shape.py) and checked on
// every probe set and the dumped game calls (31_holes.py); the first end has no holes.
constexpr double kHoleEps = 1e-9;
bool second_vertex_hole(double px, double py, double ax, double ay, double bx, double by, double wd) {
  const double dx = bx - ax, dy = by - ay;
  const bool xmaj = std::fabs(dx) >= std::fabs(dy);
  const double maj = xmaj ? dx : dy, mnr = xmaj ? dy : dx;
  if (maj == 0.0) return false;
  // only the pixels within 2 px of the second end along the line can be holes (q > 1 - sqrt(1 + s^2) / 2 and inside the cap)
  const double len = std::sqrt(dx * dx + dy * dy);
  if (((px - bx) * dx + (py - by) * dy) / len < -2.0) return false;
  const double span_n = std::floor(wd * len / std::fabs(maj)) + 2.0;
  const double sM = maj < 0.0 ? -1.0 : 1.0, sm = mnr < 0.0 ? -1.0 : 1.0;
  const double sl = std::fabs(mnr / maj);
  const double u = ((xmaj ? px : py) - (xmaj ? bx : by)) * sM;
  const double v = ((xmaj ? py : px) - (xmaj ? by : bx)) * sm;
  const double o = v - u * sl;
  const double c = o + span_n / 2.0;
  const double f = c - std::floor(c);
  const double bpx = ax + std::nearbyint(dx), bpy = ay + std::nearbyint(dy);
  const double uq = ((xmaj ? px : py) - (xmaj ? bpx : bpy)) * sM;
  const double vq = ((xmaj ? py : px) - (xmaj ? bpy : bpx)) * sm;
  const double q = uq + vq * sl;
  return f > kHoleEps && f < 1.0 - sl - kHoleEps && q > 1.0 - 0.5 * std::sqrt(1.0 + sl * sl);
}

bool float_ends(const LineGl &gl, int32_t fb_w, int32_t fb_h, int32_t x1, int32_t y1, int32_t x2, int32_t y2, bool clip_on, bool snap_on,
                double &ax, double &ay, double &bx, double &by, double *unclipped = nullptr) {
  const float mx0 = static_cast<float>(2.0 / gl.screen_w), mx12 = -1.0f;
  const double ybot = gl.flip_y ? 0.0 : gl.screen_h, ytop = gl.flip_y ? gl.screen_h : 0.0;
  const float my0 = static_cast<float>(2.0 / (ytop - ybot)), my12 = static_cast<float>(-(ytop + ybot) / (ytop - ybot));
  auto clipc = [](float m12, float m0, int32_t v) {
    volatile float p = static_cast<float>(v) * m0;
    volatile float c = m12 + p;
    return static_cast<float>(c);
  };
  float a[2] = {clipc(mx12, mx0, x1), clipc(my12, my0, y1)};
  float b[2] = {clipc(mx12, mx0, x2), clipc(my12, my0, y2)};
  const float a_in[2] = {a[0], a[1]}, b_in[2] = {b[0], b[1]};
  if (clip_on) {
    const int axis[4] = {0, 0, 1, 1};
    const float sg[4] = {1.0f, -1.0f, 1.0f, -1.0f};
    for (int k = 0; k < 4; ++k) {
      const int i = axis[k];
      volatile float da = 1.0f + sg[k] * a[i], db = 1.0f + sg[k] * b[i];
      const float fa = da, fb = db;
      if (fa < 0.0f && fb < 0.0f) return false;
      if (fa < 0.0f || fb < 0.0f) {
        float *in = fa < 0.0f ? b : a, *out = fa < 0.0f ? a : b;
        const float din = fa < 0.0f ? fb : fa, dout = fa < 0.0f ? fa : fb;
        volatile float den = din - dout;
        volatile float t = din / den;
        float nw[2];
        for (int j = 0; j < 2; ++j) {
          volatile float diff = out[j] - in[j];
          volatile float step = t * diff;
          volatile float val = in[j] + step;
          nw[j] = val;
        }
        out[0] = nw[0];
        out[1] = nw[1];
      }
    }
  }
  auto win = [snap_on](float c, double h) {
    volatile float p = c * static_cast<float>(h - 1.0 / 256.0);
    const double w = static_cast<double>(p) + h;
    return snap_on ? std::nearbyint(256.0 * w) / 256.0 : w;
  };
  const double hx = fb_w / 2.0, hy = fb_h / 2.0;
  ax = win(a[0], hx);
  ay = win(a[1], hy);
  bx = win(b[0], hx);
  by = win(b[1], hy);
  if (unclipped) {
    unclipped[0] = win(a_in[0], hx);
    unclipped[1] = win(a_in[1], hy);
    unclipped[2] = win(b_in[0], hx);
    unclipped[3] = win(b_in[1], hy);
  }
  return true;
}

// the 4x4 ordered dither of the generic GL's 16-bit write (gl_raster.cpp quantize, fitted on the terrain frames)
constexpr int kDither[4][4] = {{15, 7, 13, 5}, {3, 11, 1, 9}, {12, 4, 14, 6}, {0, 8, 2, 10}};
int quantize(double c, int32_t x, int32_t y) {
  const double v = c * 31.0 / 255.0 + (kDither[y & 3][x & 3] + 0.5) / 16.0;
  const int o = static_cast<int>(std::floor(v));
  return o < 0 ? 0 : (o > 31 ? 31 : o);
}

double clamp01(double v) { return v < 0.0 ? 0.0 : (v > 1.0 ? 1.0 : v); }

// development switch SG_OVERLAY_DUMP=<file> (roadmap S3.24): every drawn call appends its arguments, the GL state and the pixels of
// its box before and after, so the same calls can be replayed through the real software GL (log/roadmap/S3/24_probe.py)
struct LineDump {
  const char *path;
  uint16_t *fb;
  int32_t w, x0, y0, x1, y1;
  std::vector<uint8_t> rec;
  LineDump(uint16_t *f, int32_t fw, int32_t fh, int32_t a, int32_t b, int32_t c, int32_t d)
      : path(std::getenv("SG_OVERLAY_DUMP")), fb(f), w(fw), x0(std::max(0, a - 2)), y0(std::max(0, b - 2)),
        x1(std::min(fw - 1, c + 2)), y1(std::min(fh - 1, d + 2)) {}
  bool on() const { return path && *path && x1 >= x0 && y1 >= y0; }
  void put(int32_t v) {
    const uint8_t *p = reinterpret_cast<const uint8_t *>(&v);
    rec.insert(rec.end(), p, p + 4);
  }
  void box() {
    for (int32_t y = y0; y <= y1; ++y) {
      const uint8_t *p = reinterpret_cast<const uint8_t *>(fb + static_cast<size_t>(y) * static_cast<size_t>(w) + x0);
      rec.insert(rec.end(), p, p + 2 * static_cast<size_t>(x1 - x0 + 1));
    }
  }
  void head(int32_t ax, int32_t ay, int32_t bx, int32_t by, uint32_t colour, int32_t width, int32_t alpha, const LineGl &gl) {
    uint32_t wb;
    std::memcpy(&wb, &gl.line_width, 4);
    for (int32_t v : {0x314c564f, ax, ay, bx, by, static_cast<int32_t>(colour), width, alpha, static_cast<int32_t>(wb),
                      gl.flip_y ? 1 : 0, gl.screen_w, gl.screen_h, w, x0, y0, x1, y1})
      put(v);
    box();
  }
  void tail() {
    box();
    if (FILE *f = std::fopen(path, "ab")) {
      std::fwrite(rec.data(), 1, rec.size(), f);
      std::fclose(f);
    }
  }
};

// U-1076's fixed-point window-coordinate setup: c + (v - c) * (1 - 2^-8 / h), rounded to 8 fractional bits
double snap(double v, double c, double h) {
  if (mode() == 5) return v;
  return std::floor(256.0 * (c + (v - c) * (1.0 - 1.0 / 256.0 / h)) + 0.5) / 256.0;
}

// Liang-Barsky clip of the segment to [0, w] x [0, h]; false when nothing is left
bool clip(double &x1, double &y1, double &x2, double &y2, double w, double h) {
  double t0 = 0.0, t1 = 1.0;
  const double dx = x2 - x1, dy = y2 - y1;
  const double p[4] = {-dx, dx, -dy, dy}, q[4] = {x1, w - x1, y1, h - y1};
  for (int i = 0; i < 4; ++i) {
    if (p[i] == 0.0) {
      if (q[i] < 0.0) return false;
      continue;
    }
    const double r = q[i] / p[i];
    if (p[i] < 0.0)
      t0 = std::max(t0, r);
    else
      t1 = std::min(t1, r);
  }
  if (t0 > t1) return false;
  const double ax = x1 + t0 * dx, ay = y1 + t0 * dy, bx = x1 + t1 * dx, by = y1 + t1 * dy;
  x1 = ax;
  y1 = ay;
  x2 = bx;
  y2 = by;
  return true;
}

// drawLine's channel floats: ((c >> 7) & 0xf8) / 255.0f and so on, computed in single precision as the original's fstp stores them
float channel(uint32_t bits8) { return static_cast<float>(bits8) / 255.0f; }

struct OverlayState {
  bool seeded = false;
  int32_t px = 0, py = 0;   // the line point (g_linePoint5a412c), seeded from the GameState at first use
};

// the harness's log of the drawLine calls that reach a GL context (overlay.logStart / overlay.logWrite)
struct CallLog {
  bool on = false;
  std::string text;
};

OverlayState &state(Gfx &g, Ctx &ctx) {
  OverlayState &s = g.state_of<OverlayState>("terrain_overlay");
  if (!s.seeded) {
    const auto p = state_arr(ctx, &GameState::g_linePoint5a412c);
    s.px = p[0];
    s.py = p[1];
    s.seeded = true;
  }
  return s;
}

LiveTerrain *live(Gfx &g, Ctx &ctx, const char *who) {
  LiveTerrain *lt = has_terrain_api(ctx) ? dynamic_cast<LiveTerrain *>(&terrain_api(ctx)) : nullptr;
  if (!lt) g.unsup(std::string(who) + ": the TerrainApi is not a LiveTerrain");
  return lt;
}

// the per-context GL line width (the terrain rasteriser's context keeps it between calls)
struct WidthState {
  float width = 1.0f;
};

// the harness's call log: the GL arguments the original passes, glLineWidth((float)width) and glColor4f(r, g, b, alpha / 10.0f) as
// float bits, the two glVertex2i ends, and whether a GL context existed
void log_call(Gfx &g, const char *who, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t colour, int32_t width, int32_t alpha,
              bool context) {
  CallLog &cl = g.state_of<CallLog>("terrain_overlay.log");
  if (!cl.on) return;
  const float f[5] = {static_cast<float>(width), channel((colour >> 7) & 0xf8u), channel((colour >> 2) & 0xf8u),
                      channel((colour << 3) & 0xf8u), static_cast<float>(alpha) / 10.0f};
  uint32_t b[5];
  std::memcpy(b, f, sizeof(b));
  char line[160];
  std::snprintf(line, sizeof(line), "%s %d %d %d %d w=0x%x c=0x%x,0x%x,0x%x,0x%x ctx=%d\n", who, x1, y1, x2, y2, b[0], b[1], b[2], b[3],
                b[4], context ? 1 : 0);
  cl.text += line;
}

// P13D item 7 (log/roadmap/P13/P13D_notes.md): the same line on the world layer (terrain_live.h LiveTerrainWorld), drawn while
// lines_open (after the frame's terrain picture, before renderSpriteQueue: the hole's shot lines, mainLoop's drawMapLine pair after
// worldToScreen and tileToScreen). The world layer is the window-sized course picture the app shows beside the 800 frame's columns
// and, where the frame's pixel is terrain (back == T), inside them; before, these lines were drawn only into the 800 x 600 root, so in
// a wide window they stopped at the frame's left and right edges. Here the 800-space ends map to world pixels as the terrain does
// (x -> ox + x * fw / 800, y -> y * ph / 600, the root's row order), the width scales by ph / 600, and the line is the same
// antialiased footprint as draw_line's (coverage * alpha / 10 over the pixel, the same dither). The 800 root's pixels the line
// changed are then put into T, so inside the frame's columns the window shows the world's line too (one line, one resolution).
// Drawing only: the root, the GameState and the address space are unchanged.
// P15A fix 3: the line's pixels on a world surface px of pw x ph (frame width fw, left edge ox); the body of mirror_line_world, also
// run on the world thread's raster (gfx.h kGwLines)
// P22C item 3 fix 3: the body with double 800-space ends (an int end gives the same value: x1 * kx with x1 promoted), drawn only
// inside [cx0, cx1) x [cy0, cy1) (every pixel's value depends on its own x, y only), cover (optional) set where it wrote
// P23D fix 2: the walk of line_px_body (every pixel the line covers inside [cx0, cx1) x [cy0, cy1), with its alpha al = alpha / 10 *
// coverage), shared by the direct blend and the patch builder so both see the same pixels and the same al. false: length 0.
template <class F>
bool line_walk(int32_t pw, int32_t ph, int32_t fw, int32_t ox, const LineGl &gl, double x1, double y1, double x2, double y2,
               int32_t alpha, int32_t cx0, int32_t cy0, int32_t cx1, int32_t cy1, F &&f) {
  const double s = static_cast<double>(ph) / 600.0, kx = static_cast<double>(fw) / 800.0;
  auto wy = [&](double y) { return (gl.flip_y ? y : static_cast<double>(gl.screen_h) - y) * s; };
  const double ax = ox + x1 * kx, ay = wy(y1), bx = ox + x2 * kx, by = wy(y2);
  const double dx = bx - ax, dy = by - ay, len = std::sqrt(dx * dx + dy * dy);
  if (len == 0.0) return false;
  const double wd = std::min(static_cast<double>(gl.line_width), 10.0) * s;
  const double ux = dx / len, uy = dy / len, half = wd / 2.0, reach = half + 1.5;
  const double ca = clamp01(static_cast<float>(alpha) / 10.0f);
  const int32_t x0 = std::max(std::max(0, cx0), static_cast<int32_t>(std::floor(std::min(ax, bx) - reach)));
  const int32_t xe = std::min(std::min(pw, cx1) - 1, static_cast<int32_t>(std::ceil(std::max(ax, bx) + reach)));
  const int32_t y0 = std::max(std::max(0, cy0), static_cast<int32_t>(std::floor(std::min(ay, by) - reach)));
  const int32_t ye = std::min(std::min(ph, cy1) - 1, static_cast<int32_t>(std::ceil(std::max(ay, by) + reach)));
  // P19B item 5: per row only the columns the line's band can cover (|n| < half + 0.5, the coverage's first factor), widened by 2
  // pixels for rounding, so a long line (a hole's shot line reaching past the view) does not walk its whole bounding box; the
  // pixels skipped are those whose coverage is 0. A near-horizontal line (|uy| below 1e-9) keeps the box's columns.
  const double band = half + 0.5;
  for (int32_t y = y0; y <= ye; ++y) {
    int32_t xa = x0, xb = xe;
    if (std::fabs(uy) > 1e-9) {
      const double ry = y + 0.5 - ay;
      const double l0 = (ry * ux - band) / uy, l1 = (ry * ux + band) / uy;
      const double lo = ax - 0.5 + std::min(l0, l1), hi = ax - 0.5 + std::max(l0, l1);
      if (hi < static_cast<double>(x0) - 2.0 || lo > static_cast<double>(xe) + 2.0) continue;
      xa = std::max(x0, static_cast<int32_t>(std::floor(std::max(lo, static_cast<double>(x0) - 2.0))) - 2);
      xb = std::min(xe, static_cast<int32_t>(std::ceil(std::min(hi, static_cast<double>(xe) + 2.0))) + 2);
    }
    const double qy = y + 0.5 - ay;
    for (int32_t x = xa; x <= xb; ++x) {
      const double qx = x + 0.5 - ax;
      const double t = qx * ux + qy * uy, n = -qx * uy + qy * ux;
      const double cov = clamp01(half + 0.5 - std::fabs(n)) * clamp01(t + 0.5) * clamp01(len - t + 0.5);
      if (cov <= 0.0) continue;
      const double al = ca * cov;
      f(x, y, static_cast<size_t>(y) * static_cast<size_t>(pw) + static_cast<size_t>(x), al);
    }
  }
  return true;
}
// one channel's 5-bit result over a destination channel dc (0..31): the blend and the dither of line_px_body
int line_blend(double c, double al, int dc, int32_t x, int32_t y) {
  const double v = c * 255.0 * al + dc * 255.0 / 31.0 * (1.0 - al);
  return quantize(v, x, y);
}
bool line_px_body(uint16_t *pxd, int32_t pw, int32_t ph, int32_t fw, int32_t ox, const LineGl &gl, double x1, double y1, double x2,
                  double y2, uint32_t colour, int32_t alpha, int32_t cx0, int32_t cy0, int32_t cx1, int32_t cy1, uint8_t *cover) {
  const double cr = clamp01(channel((colour >> 7) & 0xf8u)), cg = clamp01(channel((colour >> 2) & 0xf8u)),
               cb = clamp01(channel((colour << 3) & 0xf8u));
  return line_walk(pw, ph, fw, ox, gl, x1, y1, x2, y2, alpha, cx0, cy0, cx1, cy1, [&](int32_t x, int32_t y, size_t at, double al) {
    if (cover) cover[at] = 1;
    uint16_t &d = pxd[at];
    const int dr = (d >> 10) & 31, dg = (d >> 5) & 31, db = d & 31;
    d = static_cast<uint16_t>((line_blend(cr, al, dr, x, y) << 10) | (line_blend(cg, al, dg, x, y) << 5) | line_blend(cb, al, db, x, y));
  });
}
bool mirror_line_px(std::vector<uint16_t> &px, int32_t pw, int32_t ph, int32_t fw, int32_t ox, const LineGl &gl, int32_t x1, int32_t y1,
                    int32_t x2, int32_t y2, uint32_t colour, int32_t alpha) {
  if (px.size() != static_cast<size_t>(pw) * static_cast<size_t>(ph)) return false;
  return line_px_body(px.data(), pw, ph, fw, ox, gl, x1, y1, x2, y2, colour, alpha, 0, 0, pw, ph, nullptr);
}
// P22C fix 3: the length test of mirror_line_px (a line of length 0 draws nothing and changes nothing)
bool line_world_len(int32_t ph, int32_t fw, int32_t ox, const LineGl &gl, int32_t x1, int32_t y1, int32_t x2, int32_t y2) {
  const double s = static_cast<double>(ph) / 600.0, kx = static_cast<double>(fw) / 800.0;
  auto wy = [&](double y) { return (gl.flip_y ? y : static_cast<double>(gl.screen_h) - y) * s; };
  const double dx = (ox + x2 * kx) - (ox + x1 * kx), dy = wy(y2) - wy(y1);
  return std::sqrt(dx * dx + dy * dy) != 0.0;
}
// P22A item 9 (Mariano: "moving camera while picking a groundskeeper lags everything"): the 800 root's pixels the line changed are
// found inside the rectangle draw_line wrote (LineTouch), not by a copy and a compare of the whole 800 x 600 root per line: a
// carried employee's two circles are 50 lines a frame, which cost 20-22 ms of the sim thread's frame. Same result: draw_line writes
// nothing outside that rectangle. SG_P22_LINES_FULL=1 (development, the before arm) keeps the whole-root copy and compare;
// SG_P22_LINES_CHECK=1 runs both and counts the terrain800 words where they differ (stderr `P22 lines`).
bool lines_full() {
  static const bool on = std::getenv("SG_P22_LINES_FULL") && std::atoi(std::getenv("SG_P22_LINES_FULL")) == 1;
  return on;
}
// P26B item 7: SG_P26B_TIPBAR_OFF=1 (dev only, the before picture) keeps the tip bar's pixels opaque in the HUD layer as before
bool tipbar_off() {
  static const bool on = std::getenv("SG_P26B_TIPBAR_OFF") && std::atoi(std::getenv("SG_P26B_TIPBAR_OFF")) == 1;
  return on;
}
bool lines_check() {
  static const bool on = std::getenv("SG_P22_LINES_CHECK") && std::atoi(std::getenv("SG_P22_LINES_CHECK")) == 1;
  return on;
}
// terrain800 takes the root's new word where the line changed a pixel that showed the terrain (before == terrain800)
void lines_into_terrain800(const std::vector<uint16_t> &root, std::vector<uint16_t> &t800, int32_t rw, const LineTouch &touch) {
  if (touch.xe < touch.x0 || touch.ye < touch.y0) return;
  const size_t bw = static_cast<size_t>(touch.xe - touch.x0 + 1);
  for (int32_t y = touch.y0; y <= touch.ye; ++y)
    for (int32_t x = touch.x0; x <= touch.xe; ++x) {
      const size_t i = static_cast<size_t>(y) * static_cast<size_t>(rw) + static_cast<size_t>(x);
      const uint16_t b = touch.before[static_cast<size_t>(y - touch.y0) * bw + static_cast<size_t>(x - touch.x0)];
      if (b != root[i] && b == t800[i]) t800[i] = root[i];
    }
}
// P22C item 3 fix 3 (gfx.h gfx_set_trail_glide): the golfer whose trail segment the golfer loop is drawing (thread of the frame), the
// lines kept off the world layer since the frame's terrain picture began, and the app's switch
thread_local int32_t g_trail_golfer = -1;
// P23E: open drawCircle bodies (their lineTo steps are the circle's, not P7's swing arc)
thread_local int32_t g_circle_depth = 0;
thread_local std::vector<GfxTrailLine> g_trails;
std::atomic<bool> g_trail_glide_on{false};
void mirror_line_world(Gfx &g, LiveTerrainWorld &w, const LineGl &gl, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t colour,
                       int32_t alpha, const std::vector<uint16_t> &before, const LineTouch &touch) {
  std::vector<uint16_t> &px = w.raster->pixels();
  if (w.pw <= 0 || w.ph <= 0 || w.fw <= 0 || px.size() != static_cast<size_t>(w.pw) * static_cast<size_t>(w.ph)) return;
  ++w.gen;  // P15A
  if (!mirror_line_px(px, w.pw, w.ph, w.fw, w.ox, gl, x1, y1, x2, y2, colour, alpha)) return;   // a line of length 0
  if (w.rec) {  // P15A fix 3: on the check's sample and on the world thread's raster too
    if (w.sample) mirror_line_px(w.sample->pixels(), w.pw, w.ph, w.fw, w.ox, gl, x1, y1, x2, y2, colour, alpha);
    GfxWorldLine l;  // P23D fix 2: with the job's other lines, as one patch (world_lines_run)
    l.x1 = x1;
    l.y1 = y1;
    l.x2 = x2;
    l.y2 = y2;
    l.colour = colour;
    l.alpha = alpha;
    l.line_width = gl.line_width;
    l.flip_y = gl.flip_y;
    l.screen_h = gl.screen_h;
    l.pw = w.pw;
    l.ph = w.ph;
    l.fw = w.fw;
    l.ox = w.ox;
    gfx_world_lines_chunk()->push_back(l);
  }
  if (w.terrain800.size() != g.root.px.size()) return;
  auto full = [&](std::vector<uint16_t> &t800) {
    if (before.size() == g.root.px.size())
      for (size_t i = 0; i < before.size(); ++i)
        if (before[i] != g.root.px[i] && before[i] == t800[i]) t800[i] = g.root.px[i];
  };
  if (lines_check()) {  // P22A (development): both ways, the words where they differ counted
    static uint64_t checked = 0, differ = 0;
    std::vector<uint16_t> ref = w.terrain800;
    full(ref);
    lines_into_terrain800(g.root.px, w.terrain800, g.root.w, touch);
    for (size_t i = 0; i < ref.size(); ++i) differ += ref[i] != w.terrain800[i] ? 1u : 0u;
    if (++checked % 200 == 0) {  // the portsim DLL's stderr does not reach the app's: SG_P22_LINES_CHECK_LOG=<file> appends there
      static std::FILE *log = std::getenv("SG_P22_LINES_CHECK_LOG") ? std::fopen(std::getenv("SG_P22_LINES_CHECK_LOG"), "a") : nullptr;
      std::FILE *out = log ? log : stderr;
      std::fprintf(out, "P22 lines checked %llu differ %llu\n", static_cast<unsigned long long>(checked),
                   static_cast<unsigned long long>(differ));
      std::fflush(out);
    }
    return;
  }
  if (lines_full()) full(w.terrain800);
  else lines_into_terrain800(g.root.px, w.terrain800, g.root.w, touch);
}

// P39C2 (log/roadmap/P39/P39C2_notes.md; the app option --green-highlight): a filled quad on the course ground, drawn while the
// overlay lines' window is open (after the frame's terrain picture, before renderSpriteQueue), so every sprite is drawn over it. The
// four 800-space corners (xs, ys, in order around the quad) map to a surface as line_walk's ends do; a pixel is covered when its
// centre lies inside (edge functions; a shared edge goes to exactly one of the two quads that meet on it: e > 0, or e == 0 on an
// edge going down or left), alpha a100 / 100, no antialiasing (neighbouring tiles' quads meet without a seam).
template <class F>
bool quad_walk(int32_t pw, int32_t ph, int32_t fw, int32_t ox, const LineGl &gl, const double *xs, const double *ys, int32_t a100,
               int32_t cx0, int32_t cy0, int32_t cx1, int32_t cy1, F &&f) {
  const double s = static_cast<double>(ph) / 600.0, kx = static_cast<double>(fw) / 800.0;
  auto wy = [&](double y) { return (gl.flip_y ? y : static_cast<double>(gl.screen_h) - y) * s; };
  double px[4], py[4];
  for (int k = 0; k < 4; ++k) {
    px[k] = ox + xs[k] * kx;
    py[k] = wy(ys[k]);
  }
  double area = 0;
  for (int k = 0; k < 4; ++k) area += px[k] * py[(k + 1) & 3] - px[(k + 1) & 3] * py[k];
  if (area == 0.0) return false;
  const double sg = area > 0 ? 1.0 : -1.0;
  const double al = clamp01(static_cast<double>(a100) / 100.0);
  double mnx = px[0], mxx = px[0], mny = py[0], mxy = py[0];
  for (int k = 1; k < 4; ++k) {
    mnx = std::min(mnx, px[k]);
    mxx = std::max(mxx, px[k]);
    mny = std::min(mny, py[k]);
    mxy = std::max(mxy, py[k]);
  }
  const int32_t x0 = std::max(std::max(0, cx0), static_cast<int32_t>(std::floor(mnx)));
  const int32_t xe = std::min(std::min(pw, cx1) - 1, static_cast<int32_t>(std::ceil(mxx)));
  const int32_t y0 = std::max(std::max(0, cy0), static_cast<int32_t>(std::floor(mny)));
  const int32_t ye = std::min(std::min(ph, cy1) - 1, static_cast<int32_t>(std::ceil(mxy)));
  auto inside = [&](int32_t x, double qy) {
    const double qx = x + 0.5;
    for (int k = 0; k < 4; ++k) {
      const double ax = px[k], ay = py[k], bx = px[(k + 1) & 3], by = py[(k + 1) & 3];
      const double dx = bx - ax, dy = by - ay;
      const double e = sg * (dx * (qy - ay) - dy * (qx - ax));
      if (e < 0.0 || (e == 0.0 && !(sg * dy > 0.0 || (dy == 0.0 && sg * dx < 0.0)))) return false;
    }
    return true;
  };
  // the covered pixels of a row are one run (the quad's inside is an intersection of half-planes): its ends are found from the
  // edges' crossings and then settled with the same per-pixel test, so the set is the per-pixel test's set
  for (int32_t y = y0; y <= ye; ++y) {
    const double qy = y + 0.5;
    double lo = x0 - 1.0, hi = xe + 1.0;
    for (int k = 0; k < 4; ++k) {
      const double ax = px[k], ay = py[k], dx = px[(k + 1) & 3] - ax, dy = py[(k + 1) & 3] - ay;
      // e(qx) = sg * (dx * (qy - ay) - dy * (qx - ax)) >= 0
      const double c = sg * dx * (qy - ay), m = -sg * dy;   // e = c + m * (qx - ax)
      if (m == 0.0) {
        if (c < 0.0) lo = hi + 1.0;
        continue;
      }
      const double t = ax - c / m - 0.5;   // the x where e changes sign (qx = x + 0.5)
      if (m > 0.0) lo = std::max(lo, t);
      else hi = std::min(hi, t);
    }
    if (lo > hi + 1.0) continue;
    int32_t a = std::max(x0, static_cast<int32_t>(std::floor(lo)));
    int32_t b = std::min(xe, static_cast<int32_t>(std::ceil(hi)));
    while (a <= b && !inside(a, qy)) ++a;
    if (a > b) continue;
    while (a > x0 && inside(a - 1, qy)) --a;
    while (b >= a && !inside(b, qy)) --b;
    while (b < xe && inside(b + 1, qy)) ++b;
    const size_t row = static_cast<size_t>(y) * static_cast<size_t>(pw);
    for (int32_t x = a; x <= b; ++x) f(x, y, row + static_cast<size_t>(x), al);
  }
  return true;
}
bool quad_px_body(uint16_t *pxd, int32_t pw, int32_t ph, int32_t fw, int32_t ox, const LineGl &gl, const double *xs, const double *ys,
                  uint32_t colour, int32_t a100, int32_t cx0, int32_t cy0, int32_t cx1, int32_t cy1, LineTouch *touch) {
  const double cr = clamp01(channel((colour >> 7) & 0xf8u)), cg = clamp01(channel((colour >> 2) & 0xf8u)),
               cb = clamp01(channel((colour << 3) & 0xf8u));
  if (touch) {   // the rectangle and its pixels before the call (lines_into_terrain800)
    const double s = static_cast<double>(ph) / 600.0, kx = static_cast<double>(fw) / 800.0;
    double mnx = 1e18, mxx = -1e18, mny = 1e18, mxy = -1e18;
    for (int k = 0; k < 4; ++k) {
      const double X = ox + xs[k] * kx, Y = (gl.flip_y ? ys[k] : static_cast<double>(gl.screen_h) - ys[k]) * s;
      mnx = std::min(mnx, X);
      mxx = std::max(mxx, X);
      mny = std::min(mny, Y);
      mxy = std::max(mxy, Y);
    }
    touch->x0 = std::max(std::max(0, cx0), static_cast<int32_t>(std::floor(mnx)));
    touch->xe = std::min(std::min(pw, cx1) - 1, static_cast<int32_t>(std::ceil(mxx)));
    touch->y0 = std::max(std::max(0, cy0), static_cast<int32_t>(std::floor(mny)));
    touch->ye = std::min(std::min(ph, cy1) - 1, static_cast<int32_t>(std::ceil(mxy)));
    touch->before.clear();
    if (touch->xe >= touch->x0 && touch->ye >= touch->y0)
      for (int32_t y = touch->y0; y <= touch->ye; ++y)
        for (int32_t x = touch->x0; x <= touch->xe; ++x)
          touch->before.push_back(pxd[static_cast<size_t>(y) * static_cast<size_t>(pw) + static_cast<size_t>(x)]);
  }
  // one colour and one alpha over the whole quad: line_blend's value depends only on the channel under it and the dither cell, so
  // it is tabled once per call (the same values, no floating point per pixel)
  const double al = clamp01(static_cast<double>(a100) / 100.0);
  // kept per thread for the last colour and alpha (P39C2_2: a green's fill is hundreds of strips in one colour)
  struct Lut {
    bool ok = false;
    uint32_t colour = 0;
    int32_t a100 = 0;
    uint16_t v[16][3][32];
  };
  // P43C (log/roadmap/P43/P43C_notes.md section 3): P37C's styled fills alternate up to five colour / alpha pairs from quad to quad,
  // and the single table was rebuilt at every change (16 x 3 x 32 line_blend calls, for the root, the world raster and its sample).
  // Now kLutSlots tables are kept per thread and the one whose pair matches is used; a table is a pure function of the pair, so
  // every pixel is the same. SG_APP_P43C=off: one table, as before.
  static const bool multi = [] {
    const char *e = std::getenv("SG_APP_P43C");
    return !(e && std::strcmp(e, "off") == 0);
  }();
  constexpr int kLutSlots = 8;
  thread_local Lut caches[kLutSlots];
  thread_local int next_slot = 0;
  int slot = 0;
  if (multi) {
    slot = -1;
    for (int k = 0; k < kLutSlots; ++k)
      if (caches[k].ok && caches[k].colour == colour && caches[k].a100 == a100) {
        slot = k;
        break;
      }
    if (slot < 0) {
      slot = next_slot;
      next_slot = (next_slot + 1) % kLutSlots;
      caches[slot].ok = false;
    }
  }
  Lut &cache = caches[slot];
  if (!cache.ok || cache.colour != colour || cache.a100 != a100) {
    for (int cell = 0; cell < 16; ++cell)
      for (int d = 0; d < 32; ++d) {
        const int32_t x = cell & 3, y = cell >> 2;
        cache.v[cell][0][d] = static_cast<uint16_t>(line_blend(cr, al, d, x, y) << 10);
        cache.v[cell][1][d] = static_cast<uint16_t>(line_blend(cg, al, d, x, y) << 5);
        cache.v[cell][2][d] = static_cast<uint16_t>(line_blend(cb, al, d, x, y));
      }
    cache.ok = true;
    cache.colour = colour;
    cache.a100 = a100;
  } else if (multi) {
    // development (P43C's evidence): SG_P43C_LUTCHECK=1 rebuilds the table at every reuse and counts the words that differ
    // (stderr "P43C lutcheck" every 4096 reuses; 0 differing = the kept tables give the same pixels)
    static const bool check = std::getenv("SG_P43C_LUTCHECK") != nullptr;
    if (check) {
      thread_local uint64_t reuses = 0, differing = 0;
      for (int cell = 0; cell < 16; ++cell)
        for (int d = 0; d < 32; ++d) {
          const int32_t x = cell & 3, y = cell >> 2;
          differing += cache.v[cell][0][d] != static_cast<uint16_t>(line_blend(cr, al, d, x, y) << 10);
          differing += cache.v[cell][1][d] != static_cast<uint16_t>(line_blend(cg, al, d, x, y) << 5);
          differing += cache.v[cell][2][d] != static_cast<uint16_t>(line_blend(cb, al, d, x, y));
        }
      if (++reuses % 4096 == 0)
        std::fprintf(stderr, "P43C lutcheck reuses %llu differing %llu\n", static_cast<unsigned long long>(reuses),
                     static_cast<unsigned long long>(differing));
    }
  }
  const auto &lut = cache.v;
  return quad_walk(pw, ph, fw, ox, gl, xs, ys, a100, cx0, cy0, cx1, cy1, [&](int32_t x, int32_t y, size_t at, double) {
    uint16_t &d = pxd[at];
    const uint16_t(&t)[3][32] = lut[((y & 3) << 2) | (x & 3)];
    d = static_cast<uint16_t>(t[0][(d >> 10) & 31] | t[1][(d >> 5) & 31] | t[2][d & 31]);
  });
}
// the body "P39C.greenFill"(count, colour 0x8000RGB555, alpha / 100), the quads in gfx_green_fill_quads() (8 words each: x1 .. x4,
// y1 .. y4 in 1 / 16 of a pixel of the 800 frame): drawn on the 800 root, and while the overlay lines' window is open on the world
// layer too (the world raster, its check sample, the world thread as a patch, terrain800 where the root showed the terrain), as
// mirror_line_world draws a line. One call per frame: the world raster is synced, its generation moved and terrain800 updated once.
// Drawing only.
void green_fill_body(Gfx &g, Ctx &ctx, const uint32_t *a, int n) {
  if (n < 3) return;
  const std::vector<int32_t> &q = gfx_green_fill_quads();
  const size_t count = std::min<size_t>(a[0], q.size() / 8);
  if (count == 0) return;
  g.ensure_root(ctx);
  if (mode() == 10) return;
  const uint32_t ter = ctx.gs().gTerrain;
  LineGl gl;
  try {
    if (ter == 0) throw Fault{0, 0};
    const Ptr<TerrainObjectHeader> h(ctx.mem, ter);
    gl.context = h.field(&TerrainObjectHeader::glrc).get() != 0;
    gl.flip_y = h.field(&TerrainObjectHeader::flip_y).get() != 0;
    gl.screen_w = h.field(&TerrainObjectHeader::screen_w).get();
    gl.screen_h = h.field(&TerrainObjectHeader::screen_h).get();
  } catch (const Fault &) {
    return;   // no Terrain object: no course picture to draw on
  }
  if (!gl.context) return;
  LiveTerrain *lt = live(g, ctx, "P39C.greenFill");
  if (!lt) return;
  // P37C: gfx_fill_quad_styles() gives each quad its own colour and alpha when it holds 2 words a quad (else the drop's)
  const std::vector<uint32_t> &styles = gfx_fill_quad_styles();
  const bool styled = styles.size() >= 2 * count;
  const uint32_t colour0 = a[1];
  const int32_t alpha0 = static_cast<int32_t>(a[2]);
  auto colour_of = [&](size_t i) { return styled ? styles[2 * i] : colour0; };
  auto alpha_of = [&](size_t i) { return styled ? static_cast<int32_t>(styles[2 * i + 1]) : alpha0; };
  auto corners = [&](size_t i, double *xs, double *ys) {
    for (int k = 0; k < 4; ++k) {
      xs[k] = q[8 * i + k] / 16.0;
      ys[k] = q[8 * i + 4 + k] / 16.0;
    }
  };
  LiveTerrainWorld *const world = lt->world();
  const bool mirror = world && world->valid && world->lines_open && world->raster && g.hud.cursor_depth == 0 && mode() != 14;
  if (mirror) grid_touch(*world);
  // the root: every quad, the rectangle around them all and its pixels before (lines_into_terrain800, once)
  LineTouch touch;
  touch.x0 = g.root.w;
  touch.y0 = g.root.h;
  touch.xe = touch.ye = -1;
  {
    const double s = static_cast<double>(g.root.h) / 600.0, kx = static_cast<double>(g.root.w) / 800.0;
    for (size_t i = 0; i < count; ++i) {
      double xs[4], ys[4];
      corners(i, xs, ys);
      for (int k = 0; k < 4; ++k) {
        const double X = xs[k] * kx, Y = (gl.flip_y ? ys[k] : static_cast<double>(gl.screen_h) - ys[k]) * s;
        touch.x0 = std::min(touch.x0, static_cast<int32_t>(std::floor(X)));
        touch.xe = std::max(touch.xe, static_cast<int32_t>(std::ceil(X)));
        touch.y0 = std::min(touch.y0, static_cast<int32_t>(std::floor(Y)));
        touch.ye = std::max(touch.ye, static_cast<int32_t>(std::ceil(Y)));
      }
    }
    touch.x0 = std::max(0, touch.x0);
    touch.y0 = std::max(0, touch.y0);
    touch.xe = std::min(g.root.w - 1, touch.xe);
    touch.ye = std::min(g.root.h - 1, touch.ye);
    if (mirror && touch.xe >= touch.x0 && touch.ye >= touch.y0)
      for (int32_t y = touch.y0; y <= touch.ye; ++y)
        for (int32_t x = touch.x0; x <= touch.xe; ++x)
          touch.before.push_back(g.root.px[static_cast<size_t>(y) * static_cast<size_t>(g.root.w) + static_cast<size_t>(x)]);
  }
  bool drawn = false;
  for (size_t i = 0; i < count; ++i) {
    double xs[4], ys[4];
    corners(i, xs, ys);
    drawn = quad_px_body(g.root.px.data(), g.root.w, g.root.h, g.root.w, 0, gl, xs, ys, colour_of(i), alpha_of(i), 0, 0, g.root.w, g.root.h,
                         nullptr) || drawn;
  }
  if (!drawn || !mirror) return;
  // the world layer: one sync of the raster, one generation step, every quad; the check sample and the world thread's patch too
  LiveTerrainWorld &w = *world;
  std::vector<uint16_t> &px = w.raster->pixels();
  if (w.pw <= 0 || w.ph <= 0 || w.fw <= 0 || px.size() != static_cast<size_t>(w.pw) * static_cast<size_t>(w.ph)) return;
  ++w.gen;
  std::vector<uint16_t> *const sample = w.rec && w.sample && w.sample->pixels().size() == px.size() ? &w.sample->pixels() : nullptr;
  for (size_t i = 0; i < count; ++i) {
    double xs[4], ys[4];
    corners(i, xs, ys);
    quad_px_body(px.data(), w.pw, w.ph, w.fw, w.ox, gl, xs, ys, colour_of(i), alpha_of(i), 0, 0, w.pw, w.ph, nullptr);
    if (!w.rec) continue;
    if (sample) quad_px_body(sample->data(), w.pw, w.ph, w.fw, w.ox, gl, xs, ys, colour_of(i), alpha_of(i), 0, 0, w.pw, w.ph, nullptr);
    GfxWorldLine l;
    l.quad = true;
    for (int k = 0; k < 4; ++k) {
      l.qx[k] = xs[k];
      l.qy[k] = ys[k];
    }
    l.colour = colour_of(i);
    l.alpha = alpha_of(i);
    l.flip_y = gl.flip_y;
    l.screen_h = gl.screen_h;
    l.pw = w.pw;
    l.ph = w.ph;
    l.fw = w.fw;
    l.ox = w.ox;
    gfx_world_lines_chunk()->push_back(l);
  }
  if (w.terrain800.size() == g.root.px.size()) lines_into_terrain800(g.root.px, w.terrain800, g.root.w, touch);
}

// Terrain::drawLine into the backend's root surface
void terrain_draw_line(Gfx &g, Ctx &ctx, const char *who, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t colour,
                       int32_t width, int32_t alpha) {
  g.ensure_root(ctx);
  if (mode() == 10) return;   // control 10: the overlay draws nothing (the frame tests' baseline)
  // the Terrain object drawMapLine passes (ecx = gTerrain): its GL context handle, flip byte and screen size
  const uint32_t ter = ctx.gs().gTerrain;
  LineGl gl;
  try {
    if (ter == 0) throw Fault{0, 0};
    const Ptr<TerrainObjectHeader> h(ctx.mem, ter);
    gl.context = h.field(&TerrainObjectHeader::glrc).get() != 0;
    gl.flip_y = h.field(&TerrainObjectHeader::flip_y).get() != 0;
    gl.screen_w = h.field(&TerrainObjectHeader::screen_w).get();
    gl.screen_h = h.field(&TerrainObjectHeader::screen_h).get();
  } catch (const Fault &) {
    g.unsup(std::string(who) + ": no Terrain object at gTerrain (the original's drawLine would read through it)");
    return;
  }
  // no GL context (before Terrain::initSystem, or a headless run's zeroed object): the driver ignores every call
  if (!gl.context && mode() != 9) {
    log_call(g, who, x1, y1, x2, y2, colour, width, alpha, false);
    return;
  }
  LiveTerrain *lt = live(g, ctx, who);
  if (!lt) return;
  gl::GlRaster &r = lt->raster();
  if (r.width() != g.root.w || r.height() != g.root.h) {
    g.unsup(std::string(who) + ": a root surface of another size than the rasteriser's");
    return;
  }
  WidthState &ws = g.state_of<WidthState>("terrain_overlay.width");
  gl.line_width = ws.width;
  if (gl.context && (gl.screen_w != g.root.w || gl.screen_h != g.root.h)) {
    g.unsup(std::string(who) + ": a glOrtho extent other than the viewport (the Terrain object's screen size)");
    return;
  }
  log_call(g, who, x1, y1, x2, y2, colour, width, alpha, gl.context);
  // P10I fix 1 (gfx.h gfx_set_hud_lines): P7's tee-to-cursor line (ML+0xb9b1) and the tee tool's green-to-cursor arm (ML+0xbb2a),
  // drawMinimapSegment(.., 0x80007fff, 2, 7) inside a cursor pass, are recorded with the root pixels they change. Records only.
  const bool tee = g.hud.lines_on && g.hud.cursor_sprites && g.hud.cursor_depth > 0 && !std::strcmp(who, "drawMinimapSegment") &&
                   width == 2 && alpha == 7 && colour == 0x80007fffu && g.root.w == 800 && g.root.h == 600;
  // P22E item 7 (gfx.h gfx_set_hud_edge): P7's placement box, drawMinimapSegment(.., colour, 1, 7) four times from the cursor
  // tile's corners (mainLoop ML+0xa8aa / ML+0xa8ff / ML+0xa957 / ML+0xa9ac; colour 0x80007fff where evalPlacementArea's rating is
  // not -1, else 0x80007d08: ML+0xa80b..ML+0xa824), the only width-1 drawMinimapSegment calls inside a cursor pass: recorded the
  // same way, as still lines
  const bool box = !tee && g.hud.edge_on && g.hud.lines_on && g.hud.cursor_sprites && g.hud.cursor_depth > 0 &&
                   !std::strcmp(who, "drawMinimapSegment") && width == 1 && alpha == 7 &&
                   (colour == 0x80007fffu || colour == 0x80007d08u) && g.root.w == 800 && g.root.h == 600;
  // P23F fix 2 (gfx_text.cpp hover_help_terrain): the bar of P11C's course tip held past the frame's edge, drawPanelBackdrop's
  // drawMapLine(.., 0x80000000, 10, 5): recorded the same way, as a still line
  const bool tip = !tee && !box && g.hud.tip_edge && g.hud.lines_on && !std::strcmp(who, "drawMapLine") && width == 10 &&
                   alpha == 5 && colour == 0x80000000u && g.root.w == 800 && g.root.h == 600;
  // P23D fix 4 (gfx.h GfxBubbleScope): the same bar under a golfer's comment (P4_golferOne's panel style, drawMapLine ML+0x77b5)
  // after the queue: drawn into the wide scene's hr plane as a half-alpha black band over the root pixels it changed (gfx_scene.cpp
  // gfxs::bubble_bar), so the frame's text runs stay above it; not a recorded line
  const bool bubble_bar = !tee && !box && !tip && g.hud.bubble_depth > 0 && !std::strcmp(who, "drawMapLine") && width == 10 &&
                          alpha == 5 && colour == 0x80000000u && g.root.w == 800 && g.root.h == 600;
  // P23E kGfxWideArc (gfx.h gfx_set_hud_wide_lines): P7's swing-arc box in the player's shot (Ph_00419d06's swing-arc block):
  // lineTo(.., 0x80007fff, width, 7) and its shadow drawMinimapSegment(.., 0x80000000, width, 7), the only lineTo calls outside a
  // drawCircle and the only drawMinimapSegment calls of colour 0x80000000 inside a cursor pass: recorded as still lines
  const bool cursor_rec = g.hud.lines_on && g.hud.cursor_sprites && g.hud.cursor_depth > 0 && g.root.w == 800 && g.root.h == 600;
  const bool arc = !tee && !box && cursor_rec && (g.hud.wide_lines & kGfxWideArc) != 0 && g_circle_depth == 0 && alpha == 7 &&
                   ((!std::strcmp(who, "lineTo") && colour == 0x80007fffu) ||
                    (!std::strcmp(who, "drawMinimapSegment") && colour == 0x80000000u));
  // P23E kGfxWideRange: P7's Place Landmark range circle, drawCircle round the cursor tile (the only drawCircle inside a cursor pass):
  // its lineTo steps (body_draw_circle: width 2, alpha 7), recorded as still lines
  const bool range = !tee && !box && cursor_rec && (g.hud.wide_lines & kGfxWideRange) != 0 && g_circle_depth > 0 && alpha == 7 &&
                     !std::strcmp(who, "lineTo");
  // P23E kGfxWideRuler: the drag ruler's drawMinimapSegment lines (P6_Cursor, inside its GfxWideLineScope), recorded as still lines
  const bool ruler = !tee && !box && g.hud.lines_on && (g.hud.wide_lines & g.hud.wide_scope & kGfxWideRuler) != 0 &&
                     !std::strcmp(who, "drawMinimapSegment") && g.root.w == 800 && g.root.h == 600;
  // P23E kGfxWideStaff: the Staff panel's circle (b_detail_panel's drawCircle, its lineTo steps), recorded as still lines
  const bool staff = !tee && !box && g.hud.lines_on && (g.hud.wide_lines & g.hud.wide_scope & kGfxWideStaff) != 0 &&
                     g_circle_depth > 0 && !std::strcmp(who, "lineTo") && g.root.w == 800 && g.root.h == 600;
  // P23E kGfxWideMarks: the terrain tool's mark edges (P4_holeGrid's drawMapLine calls, inside its GfxWideLineScope), still lines
  const bool marks = !tee && !box && g.hud.lines_on && (g.hud.wide_lines & g.hud.wide_scope & kGfxWideMarks) != 0 &&
                     !std::strcmp(who, "drawMapLine") && g.root.w == 800 && g.root.h == 600;
  const bool still = box || tip || arc || range || ruler || staff || marks;
  const bool rec = tee || still;
  // P26B item 7 (log/roadmap/P26/P26B_notes.md): drawPanelBackdrop's bar drawMapLine(.., 0x80000000, 10, 5) drawn while a HUD layer
  // records (the HUD tips: the status boxes' tips, the palettes' and panels' tips): the bar darkened the root's terrain at the
  // 800-space place, and the layer carried those terrain pixels as opaque words to its anchored place (a box of the course from
  // elsewhere behind the tip, fb_img5). Each pixel the bar changes is recorded as the game's half-bright shade (GfxLayerPx kind 3,
  // table 1: g_halfBrightLut's), so the presenter darkens what shows at the tip's own place: the original's look of a half-alpha
  // black band under the tip.
  const bool hud_bar = !rec && !bubble_bar && g.hud.any && !std::strcmp(who, "drawMapLine") && width == 10 && alpha == 5 &&
                       colour == 0x80000000u && g.root.w == 800 && g.root.h == 600 && !tipbar_off();
  std::vector<uint16_t> before;
  // P13D item 7: a line drawn between the frame's terrain picture and the sprite queue goes on the world layer too
  LiveTerrainWorld *const world = lt->world();
  const bool mirror = !rec && world && world->valid && world->lines_open && world->raster && g.hud.cursor_depth == 0 &&
                      (gl.context || mode() == 9) && mode() != 14;
  // P23E: a recorded line keeps only its rectangle too (draw_line writes nothing outside it), not a copy of the whole root per line
  if (mirror && (lines_full() || lines_check())) before = g.root.px;  // P22A: a mirrored line keeps only its rectangle
  LineTouch touch;
  draw_line(g.root.px.data(), g.root.w, g.root.h, gl, x1, y1, x2, y2, colour, width, alpha,
            mirror || rec || bubble_bar || hud_bar ? &touch : nullptr);
  if (hud_bar && touch.xe >= touch.x0 && touch.ye >= touch.y0) {  // P26B item 7: the band as a shade of what lies beneath
    const size_t bw = static_cast<size_t>(touch.xe - touch.x0 + 1);
    for (int32_t y = touch.y0; y <= touch.ye; ++y)
      for (int32_t x = touch.x0; x <= touch.xe; ++x) {
        const size_t i = static_cast<size_t>(y) * static_cast<size_t>(g.root.w) + static_cast<size_t>(x);
        const uint16_t b = touch.before[static_cast<size_t>(y - touch.y0) * bw + static_cast<size_t>(x - touch.x0)];
        if (b != g.root.px[i]) g.note_blend(i, b, g.root.px[i], 3, 0, 1);
      }
  }
  if (bubble_bar) {   // P23D fix 4: rows from the changed pixels, or (a bar wholly past the root) from the line's centre row
    const int32_t yc = gl.flip_y ? y1 : gl.screen_h - y1;
    const bool hit = touch.xe >= touch.x0 && touch.ye >= touch.y0;
    gfxs::bubble_bar(g, ctx, touch.x0, touch.y0, touch.xe, touch.ye, hit ? touch.before.data() : nullptr, std::min(x1, x2),
                     std::max(x1, x2), yc);
  }
  // P22C fix 3: the golfer loop's trail segment with --trail-glide: not drawn on the world layer (the window draws it under the sprites
  // at the ball's drawn offset, gfx.h gfx_trail_take); terrain800 still takes the root's line pixels, so the 800 line is not shown
  const bool trail = mirror && g_trail_golfer >= 0 && g_trail_glide_on.load(std::memory_order_relaxed) &&
                     !std::strcmp(who, "drawMinimapSegment");
  if (mirror) grid_touch(*world);  // P23D fix 1: a frame left as the last one is settled before the root changes
  if (mirror && trail) {
    if (line_world_len(world->ph, world->fw, world->ox, gl, x1, y1, x2, y2)) {  // (mirror_line_world: a line of length 0 changes nothing)
      GfxTrailLine l;
      l.golfer = g_trail_golfer;
      l.x1 = x1;
      l.y1 = y1;
      l.x2 = x2;
      l.y2 = y2;
      l.colour = colour;
      l.alpha = alpha;
      l.line_width = gl.line_width;
      l.flip_y = gl.flip_y;
      l.screen_h = gl.screen_h;
      l.pw = world->pw;
      l.ph = world->ph;
      l.fw = world->fw;
      l.ox = world->ox;
      g_trails.push_back(l);
      ++world->gen;  // P15A (as mirror_line_world)
      if (world->terrain800.size() == g.root.px.size()) {
        if (lines_full() || lines_check()) {
          if (before.size() == g.root.px.size())
            for (size_t i = 0; i < before.size(); ++i)
              if (before[i] != g.root.px[i] && before[i] == world->terrain800[i]) world->terrain800[i] = g.root.px[i];
        } else {
          lines_into_terrain800(g.root.px, world->terrain800, g.root.w, touch);
        }
      }
    }
  } else if (mirror) {
    const PerfDetailScope pd(kPdLines);  // P15A
    mirror_line_world(g, *world, gl, x1, y1, x2, y2, colour, alpha, before, touch);   // gl.line_width: this call's
  }
  if (rec) {
    Gfx::HudCapture &c = g.hud;
    const size_t n = g.root.px.size();
    if (c.line800.size() != n) {
      c.line800.assign(n, 0);
      c.line_word.assign(n, 0);
    }
    if (touch.xe >= touch.x0 && touch.ye >= touch.y0) {  // (an empty rectangle: the line changed no root pixel, it is still recorded)
      const size_t bw = static_cast<size_t>(touch.xe - touch.x0 + 1);
      for (int32_t y = touch.y0; y <= touch.ye; ++y)
        for (int32_t x = touch.x0; x <= touch.xe; ++x) {
          const size_t i = static_cast<size_t>(y) * static_cast<size_t>(g.root.w) + static_cast<size_t>(x);
          if (touch.before[static_cast<size_t>(y - touch.y0) * bw + static_cast<size_t>(x - touch.x0)] != g.root.px[i]) {
            c.line800[i] = 1;
            c.line_word[i] = g.root.px[i];
          }
        }
    }
    GfxHudLine l;
    l.x1 = x1;
    l.y1 = y1;
    l.x2 = x2;
    l.y2 = y2;
    l.colour = colour;
    l.width = gl.line_width;
    l.alpha = alpha;
    l.still = still;  // P22E item 7, P23F fix 2, P23E
    c.lines.push_back(l);
  }
  ws.width = gl.line_width;
  if (gl.context || mode() == 9) apply_state(r, colour, alpha);
}

}  // namespace

int64_t draw_line(uint16_t *fb, int32_t fb_w, int32_t fb_h, LineGl &gl, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t colour,
                  int32_t width, int32_t alpha, LineTouch *touch) {
  if (!gl.context && mode() != 9) return 0;   // no current context: the driver ignores every call
  if (width > 0) gl.line_width = static_cast<float>(width);   // glLineWidth(w <= 0) is GL_INVALID_VALUE: the width stays
  const double wd = mode() == 8 ? static_cast<double>(gl.line_width) : std::min(static_cast<double>(gl.line_width), 10.0);
  // glColor4f(r, g, b, alpha / 10.0f), each component clamped to [0, 1]
  const double cr = clamp01(channel((colour >> 7) & 0xf8u)), cg = clamp01(channel((colour >> 2) & 0xf8u)),
               cb = clamp01(channel((colour << 3) & 0xf8u));
  const double ca = mode() == 2 ? 1.0 : clamp01(static_cast<float>(alpha) / 10.0f);
  // window coordinates through glOrtho and the viewport (0, 0, fb_w, fb_h)
  const bool flip = mode() == 4 ? !gl.flip_y : gl.flip_y;
  // the line rule (see line_rule); control 11 = rule 0, control 12 = the double snap of the ends under rules 8 / 9, control 13 =
  // no second-vertex holes under rule 9
  const int rule = mode() == 11 ? 0 : line_rule();
  const bool float_vertex = (rule == 8 || rule == 9) && mode() != 12;
  bool holes = rule == 9 && mode() != 13;
  double ax, ay, bx, by;
  double ends0[4] = {0.0, 0.0, 0.0, 0.0};   // the ends before the clip (the second-vertex holes are measured from them)
  if (float_vertex) {
    LineGl g2 = gl;
    g2.flip_y = flip;
    if (!float_ends(g2, fb_w, fb_h, x1, y1, x2, y2, mode() != 3, mode() != 5, ax, ay, bx, by, ends0)) return 0;
    if (ax != ends0[0] || ay != ends0[1]) holes = false;   // the clip moved the first end
  } else {
    const double sx = static_cast<double>(fb_w) / gl.screen_w, sy = static_cast<double>(fb_h) / gl.screen_h;
    ax = x1 * sx;
    bx = x2 * sx;
    ay = flip ? y1 * sy : (gl.screen_h - static_cast<double>(y1)) * sy;
    by = flip ? y2 * sy : (gl.screen_h - static_cast<double>(y2)) * sy;
    {
      const double cx0 = fb_w / 2.0, cy0 = fb_h / 2.0;
      ends0[0] = snap(ax, cx0, cx0);
      ends0[1] = snap(ay, cy0, cy0);
      ends0[2] = snap(bx, cx0, cx0);
      ends0[3] = snap(by, cy0, cy0);
    }
    if (mode() != 3 && !clip(ax, ay, bx, by, fb_w, fb_h)) return 0;
    const double cx = fb_w / 2.0, cy = fb_h / 2.0;
    if (snap(ax, cx, cx) != ends0[0] || snap(ay, cy, cy) != ends0[1]) holes = false;   // the clip moved the first end
    ax = snap(ax, cx, cx);
    bx = snap(bx, cx, cx);
    ay = snap(ay, cy, cy);
    by = snap(by, cy, cy);
  }
  const double dx = bx - ax, dy = by - ay, len = std::sqrt(dx * dx + dy * dy);
  if (len == 0.0) return 0;
  const double ux = dx / len, uy = dy / len, half = wd / 2.0;
  const double reach = half + 1.5;
  const int32_t x0 = std::max(0, static_cast<int32_t>(std::floor(std::min(ax, bx) - reach)));
  const int32_t xe = std::min(fb_w - 1, static_cast<int32_t>(std::ceil(std::max(ax, bx) + reach)));
  const int32_t y0 = std::max(0, static_cast<int32_t>(std::floor(std::min(ay, by) - reach)));
  const int32_t ye = std::min(fb_h - 1, static_cast<int32_t>(std::ceil(std::max(ay, by) + reach)));
  LineDump dump(fb, fb_w, fb_h, x0, y0, xe, ye);
  if (touch && xe >= x0 && ye >= y0) {  // P22A: every write below lies in x0..xe, y0..ye (the loops' bounds)
    touch->x0 = x0;
    touch->y0 = y0;
    touch->xe = xe;
    touch->ye = ye;
    const size_t bw = static_cast<size_t>(xe - x0 + 1);
    touch->before.resize(bw * static_cast<size_t>(ye - y0 + 1));
    for (int32_t y = y0; y <= ye; ++y)
      std::memcpy(&touch->before[static_cast<size_t>(y - y0) * bw], fb + static_cast<size_t>(y) * static_cast<size_t>(fb_w) + x0,
                  bw * sizeof(uint16_t));
  }
  if (dump.on()) dump.head(x1, y1, x2, y2, colour, width, alpha, gl);
  // the span rule (roadmap S3.24): per column of the major axis the real GL draws N = floor(w * L / |major|) + 2 pixels, the
  // pixel centres whose minor offset s from the line centre (o times the tie sign) lies in [-N/2, N/2)
  const bool xmaj = std::fabs(dx) >= std::fabs(dy);
  double span_n = 0.0, span_sign = 1.0;
  if (rule != 0) {
    span_n = std::floor(wd * len / std::max(std::fabs(dx), std::fabs(dy))) + 2.0;
    const double sgx = dx < 0.0 ? -1.0 : 1.0, sgy = dy < 0.0 ? -1.0 : 1.0;
    span_sign = (rule == 2 || rule == 8 || rule == 9) ? (xmaj ? sgx * sgy : sgx) : rule == 1 ? (xmaj ? sgy : sgx) : rule == 3 ? sgx * sgy
                : rule == 7 ? (xmaj ? sgx * sgy : -sgx * sgy) : rule == 5 ? -1.0 : 1.0;
  }
  int64_t written = 0;
  for (int32_t y = y0; y <= ye; ++y) {
    for (int32_t x = x0; x <= xe; ++x) {
      if (rule != 0) {
        const double o = xmaj ? (y + 0.5) - (ay + (x + 0.5 - ax) * dy / dx) : (x + 0.5) - (ax + (y + 0.5 - ay) * dx / dy);
        const double s = o * span_sign;
        if (rule == 6 ? std::fabs(o) > span_n / 2.0 + kSpanSlack : !(s >= -span_n / 2.0 && s < span_n / 2.0)) continue;
      }
      const double px = x + 0.5 - ax, py = y + 0.5 - ay;
      const double t = px * ux + py * uy, n = -px * uy + py * ux;
      double cov;
      if (mode() == 1)
        cov = (std::fabs(n) <= half && t >= 0.0 && t <= len) ? 1.0 : 0.0;
      else
        cov = clamp01(half + 0.5 - std::fabs(n)) * clamp01(t + 0.5) * clamp01(len - t + 0.5);
      if (cov <= 0.0) continue;
      if (holes && second_vertex_hole(x + 0.5, y + 0.5, ends0[0], ends0[1], ends0[2], ends0[3], wd)) continue;
      const double al = ca * cov;
      uint16_t &d = fb[static_cast<size_t>(y) * static_cast<size_t>(fb_w) + static_cast<size_t>(x)];
      const int dr = (d >> 10) & 31, dg = (d >> 5) & 31, db = d & 31;
      const double vr = cr * 255.0 * al + dr * 255.0 / 31.0 * (1.0 - al);
      const double vg = cg * 255.0 * al + dg * 255.0 / 31.0 * (1.0 - al);
      const double vb = cb * 255.0 * al + db * 255.0 / 31.0 * (1.0 - al);
      d = static_cast<uint16_t>((quantize(vr, x, y) << 10) | (quantize(vg, x, y) << 5) | quantize(vb, x, y));
      ++written;
    }
  }
  if (dump.on()) dump.tail();
  return written;
}

void apply_state(gl::GlRaster &r, uint32_t colour, int32_t alpha) {
  r.enable(0x0b50);    // GL_LIGHTING
  r.enable(0x0de1);    // GL_TEXTURE_2D
  r.disable(0x0be2);   // GL_BLEND
  r.blend_func(0x0302, 0x0303);
  r.color4f(channel((colour >> 7) & 0xf8u), channel((colour >> 2) & 0xf8u), channel((colour << 3) & 0xf8u),
            static_cast<float>(alpha) / 10.0f);
  r.matrix_mode(0x1700);   // GL_MODELVIEW (the projection matrix and the modelview matrix are popped back)
}

std::vector<CirclePoint> circle_points(Ctx &ctx, int32_t cx, int32_t cy, int32_t r) {
  // the radius in world units: (r << 10) * 0x51eb851f >> 32 >> 3 plus its sign bit (a division by 100 rounded toward zero)
  const int64_t prod = static_cast<int64_t>(static_cast<int32_t>(static_cast<uint32_t>(r) << 10)) * 0x51eb851fLL;
  const int32_t s = static_cast<int32_t>(prod >> 32) >> 3;
  const int32_t radius = s + static_cast<int32_t>(static_cast<uint32_t>(s) >> 31);
  std::vector<CirclePoint> out;
  int32_t sx = r, sy = 0;   // worldToScreen writes them on every visible path; the slots start as the radius argument and 0
  uint32_t angle = 0;
  for (int k = 0; k < 25; ++k) {
    const int32_t x = add32(fold_range(ctx, static_cast<int32_t>(angle), radius), cx);
    const int32_t y = add32(abs_diff(ctx, static_cast<int32_t>(angle), radius), cy);
    const bool vis = world_to_screen(ctx, x, y, sx, sy, 0) != 0;
    out.push_back({sx, sy, vis});
    angle += 0x0aaaaaaau;
  }
  return out;
}

// P39C2: the green highlight fill (green_fill_body above)
void body_green_fill(Gfx &g, Ctx &ctx, const uint32_t *a, int n) { green_fill_body(g, ctx, a, n); }
void body_draw_map_line(Gfx &g, Ctx &ctx, const uint32_t *a, int) {
  terrain_draw_line(g, ctx, "drawMapLine", static_cast<int32_t>(a[0]), static_cast<int32_t>(a[1]), static_cast<int32_t>(a[2]),
                    static_cast<int32_t>(a[3]), a[4], static_cast<int32_t>(a[5]), static_cast<int32_t>(a[6]));
}

void body_draw_minimap_segment(Gfx &g, Ctx &ctx, const uint32_t *a, int) {
  terrain_draw_line(g, ctx, "drawMinimapSegment", static_cast<int32_t>(a[0]), static_cast<int32_t>(a[1]), static_cast<int32_t>(a[2]),
                    static_cast<int32_t>(a[3]), a[4], static_cast<int32_t>(a[5]), static_cast<int32_t>(a[6]));
}

void body_set_line_point(Gfx &g, Ctx &ctx, const uint32_t *a, int) {
  OverlayState &s = state(g, ctx);
  s.px = static_cast<int32_t>(a[0]);
  s.py = static_cast<int32_t>(a[1]);
}

// lineTo(x, y, colour, width, alpha): drawMapLine(x, y, point x, point y, colour, width, alpha), then the point = (x, y)
void body_line_to(Gfx &g, Ctx &ctx, const uint32_t *a, int) {
  OverlayState &s = state(g, ctx);
  terrain_draw_line(g, ctx, "lineTo", static_cast<int32_t>(a[0]), static_cast<int32_t>(a[1]), s.px, s.py, a[2],
                    static_cast<int32_t>(a[3]), static_cast<int32_t>(a[4]));
  if (mode() == 6) return;
  s.px = static_cast<int32_t>(a[0]);
  s.py = static_cast<int32_t>(a[1]);
}

// drawCircle(cx, cy, r, colour): after an invisible step the next visible one only sets the line point; the others draw
// lineTo(sx, sy, colour, 2, 7); the step that follows a visible one compares the previous sx with -1 (c3eh.cpp's `prev`)
void body_draw_circle(Gfx &g, Ctx &ctx, const uint32_t *a, int) {
  const std::vector<CirclePoint> pts =
      circle_points(ctx, static_cast<int32_t>(a[0]), static_cast<int32_t>(a[1]), static_cast<int32_t>(a[2]));
  int32_t prev = -1;
  struct Depth {  // P23E
    Depth() { ++g_circle_depth; }
    ~Depth() { --g_circle_depth; }
  } depth;
  for (const CirclePoint &p : pts) {
    if (!p.visible) {
      prev = -1;
      continue;
    }
    const uint32_t xy[2] = {static_cast<uint32_t>(p.sx), static_cast<uint32_t>(p.sy)};
    if (prev == -1) {
      body_set_line_point(g, ctx, xy, 2);
    } else {
      const uint32_t la[5] = {xy[0], xy[1], a[3], mode() == 7 ? 3u : 2u, 7u};
      body_line_to(g, ctx, la, 5);
    }
    prev = p.sx;
  }
}

// P23D fix 1 (gfx.h gfx_set_wide_grid): mainLoop's grid overlay P1_grid (ML+0x108e..ML+0x11fe: g_flags bit 1, set by the frame
// preamble while the terrain palette's pick is held) draws two edges of every visible cell with Widget_fillRect(root, .., 0x80000000)
// -> line16 into the 800 x 600 root only, so in a wide window the grid stopped at the frame's edge although the per-tile loop visits
// the side columns' cells too (worldToScreen / tileToScreen.wideViewVisibility). Drawn here on the world layer as well, as P13D's
// overlay lines are (mirror_line_world): the root pixel (x, y) is the window point (x + 0.5, y + 0.5) of the root's rows (flip_y), the
// width 1 scales by ph / 600, opaque; the root's changed pixels go into terrain800 (one line, one resolution inside the frame).
// Drawing only: the root, the GameState and the address space are unchanged.
std::atomic<bool> g_wide_grid_on{false};
std::atomic<uint64_t> g_grid_kept{0}, g_grid_drawn{0}, g_grid_mismatch{0}, g_grid_checked{0}, g_grid_check_px{0};
// SG_P23_GRID_CHECK=1 (development): every kept frame's root compared with the back put back and the frame's lines drawn again
bool grid_check_on() {
  static const bool on = std::getenv("SG_P23_GRID_CHECK") && std::atoi(std::getenv("SG_P23_GRID_CHECK")) == 1;
  return on;
}
// a grid line's pixels on a world surface of the world's size: line16 puts the end pixels too, so the root pixel (x, y) is the window
// point (x + 0.5, y + 0.5); a segment of length 0 would draw nothing: a pixel-wide stub instead
void grid_line_px(uint16_t *px, const LiveTerrainWorld &w, const LiveTerrainWorld::GridLine &l) {
  LineGl gl;
  gl.flip_y = true;
  gl.screen_h = 600;
  gl.line_width = 1.0f;
  const bool dot = l.x1 == l.x2 && l.y1 == l.y2;
  const double ax = dot ? l.x1 : l.x1 + 0.5, ay = l.y1 + 0.5, bx = dot ? l.x1 + 1.0 : l.x2 + 0.5, by = dot ? ay : l.y2 + 0.5;
  line_px_body(px, w.pw, w.ph, w.fw, w.ox, gl, ax, ay, bx, by, l.colour, 10, 0, 0, w.pw, w.ph, nullptr);
}
// one grid line on the world root (and, recording, on the check's sample and as a world-thread op); the root's count moves
void grid_line_draw(LiveTerrainWorld &w, const LiveTerrainWorld::GridLine &l) {
  std::vector<uint16_t> &px = w.raster->pixels();
  if (w.pw <= 0 || w.ph <= 0 || w.fw <= 0 || px.size() != static_cast<size_t>(w.pw) * static_cast<size_t>(w.ph)) return;
  LineGl gl;
  gl.flip_y = true;
  gl.screen_h = 600;
  gl.line_width = 1.0f;
  const bool dot = l.x1 == l.x2 && l.y1 == l.y2;
  const double ax = dot ? l.x1 : l.x1 + 0.5, ay = l.y1 + 0.5, bx = dot ? l.x1 + 1.0 : l.x2 + 0.5, by = dot ? ay : l.y2 + 0.5;
  const uint32_t colour = l.colour;
  const PerfDetailScope pd(kPdLines);
  ++w.gen;  // P15A
  const int32_t pw = w.pw, ph = w.ph, fw = w.fw, ox = w.ox;
  grid_line_px(px.data(), w, l);
  if (!w.rec) return;
  // P15A fix 3: on the check's sample and on the world thread's raster too
  if (w.sample && w.sample->pixels().size() == px.size())
    line_px_body(w.sample->pixels().data(), pw, ph, fw, ox, gl, ax, ay, bx, by, colour, 10, 0, 0, pw, ph, nullptr);
  GfxWorldLine wl;  // P23D fix 2: with the job's other lines, as one patch (world_lines_run)
  wl.x1 = ax;
  wl.y1 = ay;
  wl.x2 = bx;
  wl.y2 = by;
  wl.colour = colour;
  wl.alpha = 10;
  wl.line_width = gl.line_width;
  wl.flip_y = gl.flip_y;
  wl.screen_h = gl.screen_h;
  wl.pw = pw;
  wl.ph = ph;
  wl.fw = fw;
  wl.ox = ox;
  gfx_world_lines_chunk()->push_back(wl);
}
// a skipped frame that turned out to differ: the back put on the root (blit 0's copy and count), then this frame's lines so far
void grid_redo(LiveTerrainWorld &w) {
  w.grid_defer = false;
  g_grid_mismatch.fetch_add(1, std::memory_order_relaxed);
  gfx_world_restore_back(w);
  w.grid_cur_ok = w.gen == w.back_gen;
  for (const LiveTerrainWorld::GridLine &l : w.grid_cur) grid_line_draw(w, l);
  w.grid_lines_gen = w.gen;
}
void root_line_world(Gfx &g, Ctx &ctx, int32_t x1, int32_t y1, int32_t x2, int32_t y2, uint32_t colour, const LineTouch &touch) {
  if (!g_wide_grid_on.load(std::memory_order_relaxed) || mode() == 14 || g.hud.cursor_depth != 0) return;
  if (g.root.w != 800 || g.root.h != 600 || !g.root_terrain) return;
  LiveTerrain *lt = has_terrain_api(ctx) ? dynamic_cast<LiveTerrain *>(&terrain_api(ctx)) : nullptr;
  LiveTerrainWorld *const w = lt ? lt->world() : nullptr;
  if (!w || !w->valid || !w->lines_open || !w->raster) return;
  LiveTerrainWorld::GridLine l;
  l.x1 = x1;
  l.y1 = y1;
  l.x2 = x2;
  l.y2 = y2;
  l.colour = colour;
  if (w->grid_defer) {  // a frame left as the last one: compare only, until a line differs
    const size_t i = w->grid_cur.size();
    w->grid_cur.push_back(l);
    if (i >= w->grid_prev.size() || !(w->grid_prev[i] == l)) grid_redo(*w);
  } else {
    if (w->grid_cur.empty()) w->grid_cur_ok = w->gen == w->back_gen;   // the first line: on the back as it was put back or taken
    else if (w->gen != w->grid_lines_gen) w->grid_cur_ok = false;       // something else changed the root between the lines
    w->grid_cur.push_back(l);
    grid_line_draw(*w, l);
    w->grid_lines_gen = w->gen;
  }
  if (w->terrain800.size() == g.root.px.size()) lines_into_terrain800(g.root.px, w->terrain800, g.root.w, touch);
}
bool grid_restore(LiveTerrainWorld &w) {
  grid_touch(w);  // (a frame without a queue start leaves nothing pending: settled here all the same)
  w.grid_cur.clear();
  const bool keep = g_wide_grid_on.load(std::memory_order_relaxed) && w.grid_prev_ok && !w.grid_prev.empty() &&
                    w.gen == w.grid_after_gen && w.back_gen == w.grid_back_gen && w.raster && mode() != 14;
  if (!keep) return false;
  w.grid_defer = true;
  w.grid_cur_ok = true;
  w.grid_lines_gen = w.gen;
  return true;
}
void grid_touch(LiveTerrainWorld &w) {
  if (!w.grid_defer) return;
  if (w.grid_cur == w.grid_prev) {  // every line of the last frame came again: the root is right as it is
    w.grid_defer = false;
    w.grid_matched = true;
    return;
  }
  grid_redo(w);
}
void grid_queue_begin(LiveTerrainWorld &w) {
  grid_touch(w);
  const bool kept = w.grid_matched;
  w.grid_matched = false;
  if (kept && grid_check_on() && w.raster && !w.grid_cur.empty()) {  // (development) the kept root against a restore and a redraw
    const std::vector<uint16_t> &now = w.raster->cpixels();
    std::vector<uint16_t> ref = now;
    if (w.rec) w.raster->copy_masked(w.back_m, ref);
    else if (w.back && w.back->size() == ref.size()) ref = *w.back;
    for (const LiveTerrainWorld::GridLine &l : w.grid_cur) grid_line_px(ref.data(), w, l);
    uint64_t d = 0;
    for (size_t i = 0; i < ref.size(); ++i) d += ref[i] != now[i] ? 1u : 0u;
    g_grid_checked.fetch_add(1, std::memory_order_relaxed);
    g_grid_check_px.fetch_add(d, std::memory_order_relaxed);
  }
  if (w.grid_cur.empty()) {
    w.grid_prev.clear();
    w.grid_prev_ok = false;
    return;
  }
  (kept ? g_grid_kept : g_grid_drawn).fetch_add(1, std::memory_order_relaxed);
  w.grid_prev_ok = w.grid_cur_ok && w.gen == w.grid_lines_gen;
  w.grid_prev.swap(w.grid_cur);
  w.grid_cur.clear();
  w.grid_after_gen = w.gen;
  w.grid_back_gen = w.back_gen;
}

}  // namespace overlay

// ---- P23D fix 2 (terrain_live.h gfx_world_lines_chunk): the lines of a world-thread op as one patch of its raster
namespace {
bool patch_on() {  // SG_P23_PATCH=0 (development, the before arm): each line on the raster's pixels (a lazy frame is read back)
  static const bool on = !(std::getenv("SG_P23_PATCH") && std::atoi(std::getenv("SG_P23_PATCH")) == 0);
  return on;
}
}  // namespace
// the lines of one op as a patch (gl_raster.h GlPatch): each pixel a line covers with its alpha (line_walk, as line_px_body), the
// line's colour as c * 255.0 per channel (line_blend's first product), the n-th line at a pixel in layer n. Whether the GPU or the
// CPU applies it, every channel gets line_blend's value over the channel under it, in the lines' order.
void world_lines_run(LiveTerrainWorld &w, const std::vector<GfxWorldLine> &lines) {
  if (!w.raster || lines.empty()) return;
  const int32_t pw = w.raster->width(), ph = w.raster->height();
  for (const GfxWorldLine &l : lines)
    if (l.pw != pw || l.ph != ph) return;   // drawn for another size (line_px_body's callers checked the same)
  if (!patch_on()) {
    std::vector<uint16_t> &px = w.raster->pixels();
    for (const GfxWorldLine &l : lines) {
      overlay::LineGl gl;
      gl.flip_y = l.flip_y;
      gl.screen_h = l.screen_h;
      gl.line_width = l.line_width;
      if (l.quad)   // P39C2: a ground quad (overlay::body_green_fill)
        overlay::quad_px_body(px.data(), pw, ph, l.fw, l.ox, gl, l.qx, l.qy, l.colour, l.alpha, 0, 0, pw, ph, nullptr);
      else
        overlay::line_px_body(px.data(), pw, ph, l.fw, l.ox, gl, l.x1, l.y1, l.x2, l.y2, l.colour, l.alpha, 0, 0, pw, ph, nullptr);
    }
    return;
  }
  thread_local std::vector<uint8_t> layer_of;   // per pixel the lines of this op so far (0 between ops)
  thread_local std::vector<uint32_t> touched;
  if (layer_of.size() != static_cast<size_t>(pw) * static_cast<size_t>(ph)) layer_of.assign(static_cast<size_t>(pw) * static_cast<size_t>(ph), 0);
  std::vector<std::vector<gl::GlPatchEntry>> layers;
  gl::GlPatch p;
  bool over = false;
  for (const GfxWorldLine &l : lines) {
    overlay::LineGl gl;
    gl.flip_y = l.flip_y;
    gl.screen_h = l.screen_h;
    gl.line_width = l.line_width;
    const uint32_t col = static_cast<uint32_t>(p.col.size() / 3);
    for (const uint32_t bits : {(l.colour >> 7) & 0xf8u, (l.colour >> 2) & 0xf8u, (l.colour << 3) & 0xf8u})
      p.col.push_back(overlay::clamp01(overlay::channel(bits)) * 255.0);
    auto entry = [&](int32_t, int32_t, size_t at, double al) {
      uint8_t &n = layer_of[at];
      if (n == 0) touched.push_back(static_cast<uint32_t>(at));
      if (n == 255) {
        over = true;
        return;
      }
      if (layers.size() <= n) layers.resize(static_cast<size_t>(n) + 1);
      gl::GlPatchEntry q;
      q.at = static_cast<uint32_t>(at);
      q.col = col;
      q.al = al;
      layers[n].push_back(q);
      ++n;
    };
    if (l.quad)   // P39C2: a ground quad (overlay::body_green_fill)
      overlay::quad_walk(pw, ph, l.fw, l.ox, gl, l.qx, l.qy, l.alpha, 0, 0, pw, ph, entry);
    else
      overlay::line_walk(pw, ph, l.fw, l.ox, gl, l.x1, l.y1, l.x2, l.y2, l.alpha, 0, 0, pw, ph, entry);
  }
  for (const uint32_t a : touched) layer_of[a] = 0;
  touched.clear();
  if (over) {  // a pixel under more than 255 lines of one op: drawn directly
    std::vector<uint16_t> &px = w.raster->pixels();
    for (const GfxWorldLine &l : lines) {
      overlay::LineGl gl;
      gl.flip_y = l.flip_y;
      gl.screen_h = l.screen_h;
      gl.line_width = l.line_width;
      if (l.quad)   // P39C2: a ground quad (overlay::body_green_fill)
        overlay::quad_px_body(px.data(), pw, ph, l.fw, l.ox, gl, l.qx, l.qy, l.colour, l.alpha, 0, 0, pw, ph, nullptr);
      else
        overlay::line_px_body(px.data(), pw, ph, l.fw, l.ox, gl, l.x1, l.y1, l.x2, l.y2, l.colour, l.alpha, 0, 0, pw, ph, nullptr);
    }
    return;
  }
  size_t n = 0;
  for (const auto &v : layers) n += v.size();
  p.e.reserve(n);
  for (const auto &v : layers) {
    p.layer.push_back(static_cast<uint32_t>(p.e.size()));
    p.e.insert(p.e.end(), v.begin(), v.end());
  }
  p.layer.push_back(static_cast<uint32_t>(p.e.size()));
  w.raster->apply_patch(std::move(p));
}

// ---- P23D fix 1 (gfx.h)
void gfx_set_wide_grid(bool on) { overlay::g_wide_grid_on.store(on, std::memory_order_relaxed); }
bool gfx_wide_grid() { return overlay::g_wide_grid_on.load(std::memory_order_relaxed); }
void gfx_wide_grid_stats(uint64_t &kept, uint64_t &drawn, uint64_t &mismatch) {
  kept = overlay::g_grid_kept.load(std::memory_order_relaxed);
  drawn = overlay::g_grid_drawn.load(std::memory_order_relaxed);
  mismatch = overlay::g_grid_mismatch.load(std::memory_order_relaxed);
}
void gfx_wide_grid_check(uint64_t &checked, uint64_t &differing_px) {
  checked = overlay::g_grid_checked.load(std::memory_order_relaxed);
  differing_px = overlay::g_grid_check_px.load(std::memory_order_relaxed);
}

// ---- P22C item 3 fix 3 (gfx.h)
void gfx_set_trail_glide(bool on) { overlay::g_trail_glide_on.store(on, std::memory_order_relaxed); }
bool gfx_trail_glide() { return overlay::g_trail_glide_on.load(std::memory_order_relaxed); }
void gfx_trail_scope(int32_t golfer) { overlay::g_trail_golfer = golfer; }
std::vector<GfxTrailLine> gfx_trail_take() {
  std::vector<GfxTrailLine> v;
  v.swap(overlay::g_trails);
  return v;
}
void gfx_trail_reset() { overlay::g_trails.clear(); }
bool gfx_trail_line_px(const GfxTrailLine &l, double dx, double dy, uint16_t *px, int32_t pw, int32_t ph, int32_t cx0, int32_t cy0,
                       int32_t cx1, int32_t cy1, uint8_t *cover) {
  if (!px || pw != l.pw || ph != l.ph || l.fw <= 0) return false;
  overlay::LineGl gl;
  gl.flip_y = l.flip_y;
  gl.screen_h = l.screen_h;
  gl.line_width = l.line_width;
  return overlay::line_px_body(px, pw, ph, l.fw, l.ox, gl, l.x1 + dx, l.y1 + dy, l.x2 + dx, l.y2 + dy, l.colour, l.alpha, cx0, cy0, cx1,
                               cy1, cover);
}
bool gfx_trail_line_box(const GfxTrailLine &l, double dx, double dy, int32_t box[4]) {
  if (l.pw <= 0 || l.ph <= 0 || l.fw <= 0) return false;
  const double s = static_cast<double>(l.ph) / 600.0, kx = static_cast<double>(l.fw) / 800.0;
  auto wy = [&](double y) { return (l.flip_y ? y : static_cast<double>(l.screen_h) - y) * s; };
  const double ax = l.ox + (l.x1 + dx) * kx, ay = wy(l.y1 + dy), bx = l.ox + (l.x2 + dx) * kx, by = wy(l.y2 + dy);
  const double reach = std::min(static_cast<double>(l.line_width), 10.0) * s / 2.0 + 1.5;
  box[0] = std::max(0, static_cast<int32_t>(std::floor(std::min(ax, bx) - reach)));
  box[1] = std::max(0, static_cast<int32_t>(std::floor(std::min(ay, by) - reach)));
  box[2] = std::min(l.pw, static_cast<int32_t>(std::ceil(std::max(ax, bx) + reach)) + 1);
  box[3] = std::min(l.ph, static_cast<int32_t>(std::ceil(std::max(ay, by) + reach)) + 1);
  return box[2] > box[0] && box[3] > box[1];
}

namespace {

float float_bits(uint32_t v) {
  float f;
  std::memcpy(&f, &v, 4);
  return f;
}

// overlay.rasterLine(buf, w, h, x1, y1, x2, y2, colour, width, alpha, flags, prev_width): one drawLine into the RGB555 buffer of
// the address space at buf; returns the pixels written
void a_raster_line(Ctx &ctx, const uint32_t *a, Ret &ret) {
  const int32_t w = static_cast<int32_t>(a[1]), h = static_cast<int32_t>(a[2]);
  if (w <= 0 || h <= 0) throw Fault{a[0], 0};
  uint16_t *fb = reinterpret_cast<uint16_t *>(ctx.mem.at(a[0], static_cast<uint32_t>(w) * static_cast<uint32_t>(h) * 2u, true));
  overlay::LineGl gl;
  gl.flip_y = (a[10] & 1u) != 0;
  gl.context = (a[10] & 2u) == 0;
  gl.screen_w = w;
  gl.screen_h = h;
  gl.line_width = a[11] != 0 ? float_bits(a[11]) : 1.0f;
  const int64_t n = overlay::draw_line(fb, w, h, gl, static_cast<int32_t>(a[3]), static_cast<int32_t>(a[4]), static_cast<int32_t>(a[5]),
                                       static_cast<int32_t>(a[6]), a[7], static_cast<int32_t>(a[8]), static_cast<int32_t>(a[9]));
  ret.set_u32(static_cast<uint32_t>(n));
  uint32_t wb;
  std::memcpy(&wb, &gl.line_width, 4);
  ret.edx = wb;
}

// overlay.setRule(rule): the line rule (overlay::line_rule); eax = the rule before the call
void a_set_rule(Ctx &, const uint32_t *a, Ret &ret) {
  ret.set_u32(static_cast<uint32_t>(overlay::line_rule()));
  overlay::g_line_rule = static_cast<int>(a[0]);
}

// overlay.logStart(): the attached backend logs every Terrain::drawLine call from now on (eax 0 without a backend)
void a_log_start(Ctx &ctx, const uint32_t *, Ret &ret) {
  Gfx *g = gfx(ctx);
  if (g) g->state_of<overlay::CallLog>("terrain_overlay.log").on = true;
  ret.set_u32(g ? 1u : 0u);
}

// overlay.logWrite(): the log into the files overlay as `$gfx/overlay_calls.txt` (one line per call: caller, the four ends, the
// float bits of glLineWidth's and glColor4f's arguments, ctx = a GL context existed); eax = the lines
void a_log_write(Ctx &ctx, const uint32_t *, Ret &ret) {
  Gfx *g = gfx(ctx);
  if (!g) {
    ret.set_u32(0);
    return;
  }
  const overlay::CallLog &cl = g->state_of<overlay::CallLog>("terrain_overlay.log");
  gfxb::put_file(ctx, "$gfx/overlay_calls.txt", std::vector<uint8_t>(cl.text.begin(), cl.text.end()));
  ret.set_u32(static_cast<uint32_t>(std::count(cl.text.begin(), cl.text.end(), '\n')));
}

const FuncDef kFuncs[] = {
    {"overlay.rasterLine", "default", "uint32", 12, 0, a_raster_line, &g_negctl_terrain_overlay},
    {"overlay.setRule", "default", "uint32", 1, 0, a_set_rule, nullptr},
    {"overlay.logStart", "default", "uint32", 0, 0, a_log_start, nullptr},
    {"overlay.logWrite", "default", "uint32", 0, 0, a_log_write, nullptr},
};

}  // namespace

extern const ModuleDef kModule_terrain_overlay = {"terrain_overlay", kFuncs, sizeof(kFuncs) / sizeof(kFuncs[0])};

}  // namespace portsim
