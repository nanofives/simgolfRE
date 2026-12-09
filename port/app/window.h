// The app's window (roadmap S7.3): an 800x600 content area scaled for the monitor's DPI, the port's back buffer presented in
// it (present.h), and the real input it receives translated into root-handler commands (input_map.h, S7.2).
//
// DPI: the process is per-monitor DPI aware (v2), so Windows neither stretches the window nor rescales its mouse
// coordinates; the window sizes its client area itself as MulDiv(800, dpi, 96) x MulDiv(600, dpi, 96) and follows
// WM_DPICHANGED (or keeps a fixed dpi given on the command line). The client's 4:3 content rectangle is the translator's
// Viewport, so a client point maps to the logical point the presenter shows there.
//
// Input: every key and mouse message goes, in dispatch order, through one Translator with a live HostInput (GetKeyState,
// GetAsyncKeyState, MapVirtualKeyA, GetCursorPos + ScreenToClient, timeGetTime). Each message yields an InputEvent: the
// message, the host's answers in the order the translator asked for them, the steps, and the root-handler commands
// (portsim::Command, kind RootHandler) copied from the steps' calls. The sink (S7.6: the live core) receives them; the shell
// writes them to a log (input.jsonl) that `--translate` re-checks offline.
#ifndef PORTAPP_WINDOW_H
#define PORTAPP_WINDOW_H

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "input_map.h"
#include "present.h"
#include "portsim/sim/commands.h"

namespace portapp {

// One answer the host gave the translator, in the order it was asked.
struct HostAnswer {
  enum class Api : uint8_t { KeyState = 1, AsyncKeyState = 2, MapVk = 3, Cursor = 4, Focus = 5, Now = 6 } api = Api::KeyState;
  uint32_t a = 0, b = 0;   // KeyState / AsyncKeyState: vk; MapVk: code, type; Focus: msg, wp
  uint32_t result = 0;     // the answer (Focus: 0 / 1; Now: ms)
  int32_t x = 0, y = 0;    // Cursor: client coordinates
};

struct InputEvent {
  uint32_t seq = 0;
  uint32_t msg = 0, wp = 0, lp = 0;
  Viewport vp;
  Evidence evidence = Evidence::NotInput;
  std::vector<HostAnswer> answers;
  std::vector<Step> steps;
  std::vector<portsim::Command> commands;  // the steps' calls, as RootHandler commands
  bool vacated = false;  // P9E fix 3: a mouse button message whose point is a moved HUD panel's vacated place (PanelRemap::map)
  int32_t remap_dx = 0;  // P9E fix 4: the client offset the remap moved the message's point by (0 = not over a moved layer)
  // P12A fix 1: lp without the camera slide's move (PanelRemap::set_slide): H1's edge-scroll read under --cursor message takes it;
  // with no remap it stays lp (set below with lp)
  uint32_t lp_edge = 0;
  bool has_lp_edge = false;
  uint32_t lp_raw = 0;  // P12A fix 1: the message's own client point (before the remap): the window's live preview reads it
};

// Step (a Call) -> portsim::Command (RootHandler): handler, a0, a1, async_ctrl, async_shift, t (S7.2 notes section 4).
portsim::Command to_command(const Step &s);

// The answers recorded live, replayed in order (the offline check). Asking for something other than the next recorded
// answer is a mismatch: `ok` turns false and the call answers 0.
class ScriptedHost : public HostInput {
 public:
  explicit ScriptedHost(const std::vector<HostAnswer> &a) : a_(a) {}
  uint16_t get_key_state(uint32_t vk) override;
  uint16_t get_async_key_state(uint32_t vk) override;
  uint32_t map_virtual_key(uint32_t code, uint32_t map_type) override;
  Point cursor() override;
  bool focus_child_takes(uint32_t msg, uint32_t wp) override;
  uint32_t now_ms() override;
  bool ok() const { return ok_ && k_ == a_.size(); }

 private:
  const HostAnswer *next(HostAnswer::Api api, uint32_t a, uint32_t b);
  const std::vector<HostAnswer> &a_;
  size_t k_ = 0;
  bool ok_ = true;
};

// Deliberately wrong input path for the negative control (`--negctl input-bypass`): the window builds its commands from
// the raw message (client coordinates, no reads) instead of the translator.
enum class InputDefect : uint8_t { None = 0, Bypass = 1 };

struct WindowOptions {
  // G32: the HUD compositor's point remap (present.h PanelRemap): applied to every mouse message's point and cursor read before
  // the translator; null = none
  const class PanelRemap *remap = nullptr;
  std::string title = "SimGolf (port)";
  std::string icon_exe;       // P23A item 1: the exe whose first icon the window shows (the install's golf_clean.exe); "" = default
  uint32_t dpi = 0;           // 0 = the monitor's (GetDpiForWindow), else fixed
  bool activate = true;       // false: shown without taking the focus (test runs)
  InputDefect input_defect = InputDefect::None;
  // the focused child's key test (U-1616: the port's window tree answers it in S7.6); default: never
  std::function<bool(uint32_t msg, uint32_t wp)> focus_child_takes;
  // roadmap S7.4: called with every input message before the translator reads anything for it, and the key state the
  // translator's GetKeyState / GetAsyncKeyState reads get (a result < 0: ask Windows); both default to nothing
  std::function<void(uint32_t msg, uint32_t wp)> before_translate;
  std::function<int32_t(uint32_t vk, bool async)> key_state;
  // P5B (log/roadmap/P5/P5B_notes.md; defaults are the S7 behaviour here, main.cpp turns the new ones on):
  // item 4: a sizing border and the maximise box; the client follows the user's size (the 4:3 content fitted inside it)
  bool resizable = false;
  // item 3: the close button / Alt+F4 (WM_SYSCOMMAND SC_CLOSE) calls this instead of closing; a WM_CLOSE sent to the window
  // (--exit-after, the game's quit, a test driver) still closes it
  std::function<void()> on_close_button;
  // item 2: + and - as the game's zoom keys: 0 off, 1 the numeric keypad's (VK_ADD / VK_SUBTRACT), 2 those and the main
  // keyboard's (VK_OEM_PLUS / VK_OEM_MINUS). A key-down of one becomes the 'Z' (zoom in) / 'X' (zoom out) key-down and its
  // WM_CHAR the character 'z' / 'x', the keys mainLoop H1 zooms with (key 0x7a ML+0xd36d, key 0x78 ML+0xd327), but only while
  // zoom_context() says the game is in its frame body (never in a text box, popup or menu)
  uint8_t zoom_keys = 0;
  std::function<bool()> zoom_context;
  // P7 (widescreen stage 1): the logical width the client opens at (its height stays 600 logical pixels; both scaled by the
  // dpi). kLogicalW = the 800x600 window; `--wide` gives 1067 (16:9). The 4:3 content stays fitted (full height, centred).
  int32_t logical_w = kLogicalW;
  // P10A: F12 (key-down without repeat) calls this and repaints; F12's messages are then never handed to the game. Null = F12
  // goes to the game as before.
  std::function<void()> on_overlay_key;
  // P11D: Ctrl+Z calls this with 1 and Ctrl+Y with 2 while undo_context() says the game is in its frame body; their key-down,
  // character and key-up messages are then never handed to the game. Null = both go to the game as before.
  std::function<void(int op)> on_undo_key;
  std::function<bool()> undo_context;
  // P33A fix 2: the keys 1 / 2 / 3 (the main row's or the numeric keypad's, no Shift / Ctrl / Alt) call this with 1 / 2 / 3 while
  // it returns true for the key-down (the game is in its frame body, LiveSession::speed_key); their key-down, auto-repeat,
  // character and key-up are then never handed to the game or the recording. Null = the keys go to the game as before.
  std::function<bool(int n)> on_speed_key;
  // P37C: the key M (no Shift / Ctrl / Alt) calls this while it returns true for the key-down (the game is in its frame body:
  // main.cpp toggles the problem spots); its key-down, auto-repeat, character and key-up are then never handed to the game or the
  // recording. Null = M goes to the game as before (mainLoop's key switch has no case for 'm' / 'M').
  std::function<bool()> on_spots_key;
  // P37E: the key O (no Shift / Ctrl / Alt) calls on_goals_key while it returns true for the key-down (main.cpp toggles the goals
  // page), and while goals_open() is true Page Down / Page Up call on_goals_cap(-1 / +1) (the budget cap); the taken keys' key-down,
  // auto-repeat, character and key-up are never handed to the game or the recording. Null = the keys go to the game as before
  // (mainLoop's key switch has no case for 'o' / 'O').
  std::function<bool()> on_goals_key;
  std::function<bool()> goals_open;
  std::function<void(int dir)> on_goals_cap;
  std::function<void()> on_goals_reset;   // P43A round 2: U while goals_open(): the spending count restarts
  // P34A item 4 (--caps-shortcuts): while caps_context() says the game is in its frame body, a letter's WM_CHAR typed with Caps
  // Lock on reaches the game in the case it has without Caps Lock (Shift still gives the capital). mainLoop H1's key switch
  // takes the character: 'h' opens / closes the hole, 'g' and others have no capital case, and 'S' / 'L' / 'N' / 'P' / 'R' / 'T' /
  // 'W' / 'X' are other commands than their small letters. Never in a text box, popup or menu. Null = as typed.
  std::function<bool()> caps_context;
  // P24D: a mouse move / left press / release at the game's logical point (x, y) goes here first; true = taken (the game and the
  // recording never see it). Null = every mouse message goes to the game as before.
  std::function<bool(uint32_t msg, int32_t x, int32_t y)> on_mouse;
  // P33A item 1: a left press (or double-click) at the game's logical point (x, y) after the HUD remap (a point over a moved HUD
  // layer is its 800-space place; a vacated place is never offered) goes here first; true = taken: the press and its release
  // never reach the game or the recording. Null = every press goes to the game as before.
  std::function<bool(int32_t x, int32_t y)> on_hud_press;
  // P27C fix 2: true while the picture is a flat screen (no world, no layers: the title menu, the full-screen modal screens). Then
  // a mouse button message whose point lies outside the 800 x 600 content (the side bands) is dropped: in the original no point
  // past the screen's edge can be clicked. Null = every button message goes to the game as before.
  std::function<bool()> flat_frame;
  // P19A item 1: with the sim's play switch mainLoop.arrowKeyHeldRepeat on, a held arrow scrolls until its key-up; when the window
  // loses the focus with an arrow down (its key-up then goes to another window), a key-up of that arrow is handed to the game
  bool release_arrow_on_blur = false;
  std::function<void()> on_blur;  // P26A: the window lost the focus (the arrow glide lets go of every held arrow)
};

class AppWindow {
 public:
  AppWindow(Presenter &presenter, WindowOptions opt);
  ~AppWindow();
  AppWindow(const AppWindow &) = delete;
  AppWindow &operator=(const AppWindow &) = delete;

  bool create();               // registers the class and creates the window (false: see error())
  const std::string &error() const { return error_; }
  void *hwnd() const { return hwnd_; }
  int32_t client_w() const { return cw_; }
  int32_t client_h() const { return ch_; }
  uint32_t dpi() const { return dpi_; }
  Viewport viewport() const { return fit_viewport(cw_, ch_); }

  void set_sink(std::function<void(const InputEvent &)> sink) { sink_ = std::move(sink); }
  // P23B: the app's own posted messages (WM_APP and above) that reach the window procedure: a modal loop (the frame's move / size
  // tracking, the maximize button, the system menu) dispatches posted messages there instead of the app's loop; true = handled
  void set_app_message(std::function<bool(uint32_t msg)> fn) { app_message_ = std::move(fn); }
  void invalidate();           // repaint from the presenter's current frame
  uint32_t paints() const { return paints_; }

  // Runs the message loop until the window is destroyed; `exit_after_ms` > 0 closes it after that long.
  int run(uint32_t exit_after_ms = 0);

  // window procedure entry (static trampoline in window.cpp)
  intptr_t on_message(uint32_t msg, uintptr_t wp, intptr_t lp);

 private:
  void size_for_dpi(uint32_t dpi, const void *suggested_rect);
  void input(uint32_t msg, uint32_t wp, uint32_t lp);
  void client_changed();       // P5B item 4: re-read the client size, refit the viewport
  uint32_t speed_vk_ = 0;      // P33A fix 2: the 1 / 2 / 3 key whose repeats, character and key-up are kept from the game
  bool spots_vk_ = false;      // P37C: M was taken; its repeats, character and key-up are kept from the game
  uint32_t goals_vk_ = 0;      // P37E: the O / Page Up / Page Down key that was taken; its repeats, character and key-up are kept from the game
  uint64_t caps_folds_ = 0;    // P34A item 4: letters whose case Caps Lock had changed, given back
  uint32_t undo_vk_ = 0;       // P11D: the Z / Y key whose character and key-up are being kept from the game (0: none)
  uint32_t zoom_char_ = 0;     // P5B item 2: the character the next WM_CHAR becomes (0: none)
  uint32_t zoom_remaps_ = 0;
  uint32_t piece_presses_ = 0;  // P27A fix 2: presses moved outside every popup (PanelRemap::piece_vacated)
  // P13B item 1: the mouse buttons (bit 0 left, bit 1 right) whose last press went to the frame (title bar, maximize button) and
  // not to the client; that button's next client button-up is the end of a title-bar double-click or a frame click, not a click
  uint32_t nc_press_ = 0;
  uint32_t nc_ups_dropped_ = 0;
  uint32_t flat_drops_ = 0;    // P27C fix 2: button messages dropped outside a flat screen's content
  uint32_t down_vk_ = 0;      // P19A: the last key-down handed to the game, 0 after any key-up (the game's held-key word)
  uint32_t blur_releases_ = 0;

 public:
  uint32_t blur_releases() const { return blur_releases_; }
  uint32_t zoom_remaps() const { return zoom_remaps_; }
  uint32_t piece_presses() const { return piece_presses_; }  // P27A fix 2
  uint32_t nc_ups_dropped() const { return nc_ups_dropped_; }
  uint32_t flat_drops() const { return flat_drops_; }  // P27C fix 2

 private:
  Presenter &presenter_;
  WindowOptions opt_;
  void *hwnd_ = nullptr;
  std::string error_;
  int32_t cw_ = kLogicalW, ch_ = kLogicalH;
  uint32_t dpi_ = 96;
  uint32_t paints_ = 0;
  uint32_t seq_ = 0;
  bool hud_press_taken_ = false;  // P33A item 1: a press on_hud_press took; its release is dropped too
  Translator tr_;
  std::function<void(const InputEvent &)> sink_;
  std::function<bool(uint32_t msg)> app_message_;  // P23B
};

// JSON line of an event (input.jsonl) and its parser (the offline `--translate` check).
std::string event_json(const InputEvent &e);
bool parse_event_json(const std::string &line, InputEvent &e);
std::string steps_json(const std::vector<Step> &steps);

}  // namespace portapp

#endif
