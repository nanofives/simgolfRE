// Body family `text` of the software graphics backend (roadmap S3.7; port/src/sim/gfx_text.cpp, listed in
// port/src/sim/gfx_families.inc): the exe's marked-up text on the root surface (drawRichText's markup scanner, the run drawer
// drawTextRun with its shadow run and palette colours, drawMarkupRun's width), the message window drawWindow (the ticker and
// the help windows, with the golfer portrait), drawWindowFrame, and the HUD panels' hover tips.
//
// The family keeps the root text object's state the original keeps in the Image at g_rootWindow + 0x274 (the three style /
// dropdown sets of drawRichText, drawMarkupRun and measureMarkupRun, the link state, the per-style colours) in the Gfx's
// family state. Nothing is written into the GameState for good: a text the original builds in g_textBuffer is built there and
// the buffer put back, as the other families do.
#ifndef PORTSIM_SIM_GFX_TEXT_H
#define PORTSIM_SIM_GFX_TEXT_H

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace portsim {

class Ctx;
class Gfx;

namespace gfxt {

// Widget_setQuad (k = 0) / Widget_setQuad70 / 74 / 78 (k = 1 / 2 / 3) on `target`: the style's main colour, shadow colour and
// shadow offsets (the Image's +0x6c, +0x7c, +0x8c, +0x9c plus 4 k)
void set_quad(Gfx &g, uint32_t target, int k, uint32_t colour, uint32_t shadow, uint32_t dx, uint32_t dy);
// The core text helper's path (gfx.cpp gfxb::draw_text_string hands over a text holding a markup character or a tab, or a
// colour that is a palette index): drawRichText on the root at (x0, y0), centred on x0 by drawMarkupRun's width when `centre`,
// every run in `colour` (the caller's state-0 main colour) with no shadow run (the callers draw their shadow pass themselves)
void draw_string(Gfx &g, Ctx &ctx, const std::string &text, int32_t x0, int32_t y0, uint32_t colour, bool centre,
                 const char *who);
// Text_put on the root surface: drawMarkupRun(text, strlen(text)) in the root's fonts (0 when no text provider can measure)
int32_t text_put(Gfx &g, Ctx &ctx, const std::string &text);

// The hover tips of the HUD panels (gfx_hud.cpp hands them over where S3.6 reported them; roadmap S3.7, U-1353)
// showInfoCursorPanel's tip of tool `sel` (0..0x13) and of a slot (sel >= 0x14) after ten frames of dwell
void info_panel_tool_tip(Gfx &g, Ctx &ctx, int32_t sel);
// P11B fix 2's shift up of that tip (0 with the original's fixed box): its title strip is at row 0x185 - dy (P11C fix 2)
int32_t info_panel_tool_tip_dy(Gfx &g, Ctx &ctx, int32_t sel);
void info_panel_slot_tip(Gfx &g, Ctx &ctx, int32_t sel);
// drawTerrainToolbar's tip of `sel` at the cursor (a, b)
void terrain_toolbar_tip(Gfx &g, Ctx &ctx, int32_t sel, int32_t a, int32_t b);
// drawGolferActionPanel's / drawEmployeeViewPanel's / drawEmployeeDetailPanel's tip of the hovered control at the cursor (x, y)
void action_panel_tip(Gfx &g, Ctx &ctx, int32_t hit, int32_t x, int32_t y);
// P24G (gfx.h gfx_set_tourney_hold): the "Starting tournament..." line (lang::tr) as the game's one-line tip at (x, y)
void tourney_starting_tip(Gfx &g, Ctx &ctx, int32_t x, int32_t y);
// P32A item 9 (gfx.h gfx_set_photo_banner): the "Taking a photo for the bulletin board" line (lang::tr) as the game's one-line tip
void photo_banner_tip(Gfx &g, Ctx &ctx, int32_t x, int32_t y);
// P37C (holeadvice.h problem_spots_legend): lines of (text, colour word) in drawPanelBackdrop's look (a dark bar per line, the
// palette tip's font), centred on x, the first bar at y, 12 rows apart. Drawing only.
void spots_legend(Gfx &g, Ctx &ctx, const std::vector<std::pair<std::string, uint32_t>> &lines, int32_t x, int32_t y);
// P43A round 2 (gfx.h hud_panel_set): the same lines and rows on one framed panel sized to the measured text (the Hole Stats look: lavender frame,
// a dark slate box under the text). Drawing only.
void hud_panel(Gfx &g, Ctx &ctx, const std::vector<std::pair<std::string, uint32_t>> &lines, int32_t x, int32_t y);
// `why` (P32C item 5): the text for a hovered list slot, which the original's tip leaves empty ("" = the original)
void view_panel_tip(Gfx &g, Ctx &ctx, int32_t hover, int32_t x, int32_t y, const std::string &why = std::string());
// P22D fix 3 (gfx.h gfx_set_meter_tips): `text` as the game's one-line tip, drawPanelBackdrop(x, y) (centre x, text row y - 5)
void meter_tip(Gfx &g, Ctx &ctx, const std::string &text, int32_t x, int32_t y);
// P32C FIX 3 (gfx.h gfx_set_explain_tips): a tip on a modal screen, which repaints nothing between its own hover changes: the
// in-game tip's look (the black bar the HUD tips get from drawMapLine, here filled into the root as drawPanelBackdrop does over the
// character editor, P13B; the text white, drawCenteredText in the screen's current font), centred on cx with its bar's bottom row
// at y_bottom - 1 and kept inside the 800-wide root; the root's words under it are kept, and modal_untip puts back every word that
// still shows the tip (a word the screen redrew since is left: a full redraw has replaced the tip already)
void modal_tip(Gfx &g, Ctx &ctx, const std::string &text, int32_t cx, int32_t y_bottom);
void modal_untip(Gfx &g);
// P35G item 9 (gfx.h gfx_set_criteria_tips): modal_tip's box for a longer text in the palette tip's small font
// (g_fontRef_519fd8, showInfoCursorPanel's description), its words wrapped into lines at most max_w wide, the lines left-aligned,
// the box's left column x_left and its bottom row y_bottom - 1, kept inside the 800 x 600 root; the same tip slot, so modal_untip
// takes it away
void modal_tip_box(Gfx &g, Ctx &ctx, const std::string &text, int32_t x_left, int32_t y_bottom, int32_t max_w);
// P37A (gfx.h gfx_set_hole_advice): a panel of coloured lines (text, drawCenteredText colour word) in the palette tip's small
// font, left-aligned in a dark box with a gold rule, top-left (x0, y0), w wide; a line wider than the box is cut, rows past max_h
// are dropped. Drawing only.
void advice_panel(Gfx &g, Ctx &ctx, const std::vector<std::pair<std::string, uint32_t>> &lines, int32_t x0, int32_t y0, int32_t w,
                  int32_t max_h, const std::vector<int32_t> &tabs = {}, int32_t flow_from = -1, int32_t columns = 1);
void detail_panel_tip(Gfx &g, Ctx &ctx, int32_t hit, int32_t x, int32_t y);
// drawAmenitiesPanel's dwell tip of item L and its mode-4 hovered building row r, at the cursor (a, b)
void amenities_tip(Gfx &g, Ctx &ctx, int32_t L, int32_t a, int32_t b);
void amenities_row_tip(Gfx &g, Ctx &ctx, int32_t r, int32_t a, int32_t b);
// P39A4: the bridge length button beside the bridge row: its hover tip and its digit
void bridge_length_tip(Gfx &g, Ctx &ctx, bool two, int32_t a, int32_t b);
void bridge_length_label(Gfx &g, Ctx &ctx, bool two, int32_t x, int32_t y);

// P11C (log/roadmap/P11/P11C_notes.md): the hover help. hover_help_line(t) = tile type t's name and short clauses from its live
// g_tileTypeAttrs record ("" for no type); hover_help_tool = palette tool sel's line above showInfoCursorPanel's tip;
// hover_help_terrain = the line of the tile under the cursor (cx, cy) after the HUD tips' dwell. Drawing only (gfx.h
// gfx_set_hover_help); the GameState is read, never written.
std::string hover_help_line(Ctx &ctx, int32_t t);
void hover_help_tool(Gfx &g, Ctx &ctx, int32_t sel);
void hover_help_terrain(Gfx &g, Ctx &ctx, int32_t cx, int32_t cy);
// fix 2: the line of showInfoCursorPanel's slot sel (0x14..0x16) above its slot tip, of drawAmenitiesPanel's item L above
// amenities_tip (at the cursor (a, b) for L -2)
void hover_help_slot(Gfx &g, Ctx &ctx, int32_t sel);
void hover_help_amenity(Gfx &g, Ctx &ctx, int32_t L, int32_t a, int32_t b);

}  // namespace gfxt
}  // namespace portsim

#endif
