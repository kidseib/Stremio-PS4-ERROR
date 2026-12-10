// Design tokens (docs/DESIGN.md): semantic theme roles, not fixed colours.
// The names follow daisyUI (base-100/200/300, primary, accent, ...); screens use
// these roles and never raw colours, which is what lets Settings > Appearance
// switch the whole app at runtime without touching a screen.
//
// Four palettes share one shape: Stock (the 1.4.0 liquid-glass-on-ink look),
// Light, Dark (near-black with silver light) and Purple Nebula (cosmic). The
// tokens are mutable inline variables: one assignment changes every screen at
// once. Nothing here allocates, compiles a shader or loads a texture.
#pragma once

#include "../render/renderer.h"

namespace theme {

enum class Palette { Stock, Light, Dark, PurpleNebula };

// Base: the backdrop and surfaces one elevation step above it. These are
// deliberately not const: apply() rewrites them in place.
inline Color BASE_100 = rgb(0x05070E); // canvas behind artwork
inline Color BASE_200 = rgb(0x0C1220); // glass panels, list rows, keys
inline Color BASE_300 = rgb(0x18223A); // raised glass, key caps, avatars
inline Color BASE_CONTENT = rgb(0xF2F6FF);
inline Color BASE_CONTENT_MUTED = rgb(0xC3CEE4);

// PRIMARY leads (focus, progress, active), SECONDARY is the second light
// source, ACCENT marks state ("in use", toasts, best match).
inline Color PRIMARY = rgb(0x3CC9F2);
inline Color PRIMARY_CONTENT = rgb(0x03121A);
inline Color SECONDARY = rgb(0x8B7BFF);
inline Color ACCENT = rgb(0x5FE3C0);
inline Color ACCENT_CONTENT = BASE_100;
inline Color WARNING = rgb(0xF3C46A);
inline Color ERROR = rgb(0xFF7189);

// Glass: translucent surfaces with a lit top edge. Fill alpha is the default
// (drawn over artwork); dense panels use GLASS_SOLID instead.
inline Color GLASS_EDGE = rgb(0xBFE9FF);
inline Color HIGHLIGHT = rgb(0xE8F6FF);

// Palette selection. apply() rewrites the tokens without touching the file,
// set() applies and stores the choice, load() restores it at start-up. Saved in
// <data dir>/theme.txt; Stock is the default and the "restore" choice.
int palette_count();
const char *palette_name(Palette palette);
Palette palette();
void apply(Palette palette);
bool set_palette(Palette palette);
void load_palette();
constexpr float GLASS_FILL = 0.62f;
constexpr float GLASS_SOLID = 0.88f;
constexpr float GLASS_EDGE_ALPHA = 0.16f;

// An opaque colour faded toward the canvas (PS4 text ignores fill alpha, so
// muted copy over artwork is mixed, not made transparent).
inline Color fade(const Color &c, float amount) { return mix(BASE_100, c, amount); }

// Everything is drawn at the base sizes below x the UI scale: 15% larger by
// default (reads better on a TV), times the percentage chosen in Settings.
// It changes live, so sizes are computed when used.
constexpr float BASE_SCALE = 1.15f;
constexpr int UI_SCALE_MIN = 80, UI_SCALE_MAX = 130, UI_SCALE_STEP = 5; // percent of the default
inline float ui_scale_value = BASE_SCALE; // set by set_ui_scale()
// The canvas is the space the interface is laid out in. The PC sets it to the
// window's own pixel size every time that changes, so the layout is computed for
// the room that is really there instead of a 1920x1080 picture that is stretched.
// The console never calls set_canvas(), so it keeps 1920x1080 exactly as before.
inline float canvas_w_value = 1920.0f, canvas_h_value = 1080.0f;
inline float canvas_w() { return canvas_w_value; }
inline float canvas_h() { return canvas_h_value; }
inline void set_canvas(float w, float h) {
	if (w < 320.0f || h < 240.0f) return; // ignore minimised frames
	canvas_w_value = w;
	canvas_h_value = h;
}
// Sizes are written for a 1080-high canvas; scale with the canvas height so the
// proportions stay the same and the glyphs are drawn at the window's own pixel
// size (sharp at 4K) instead of being stretched up from 1080.
inline float S(float v) { return v * ui_scale_value * (canvas_h_value / 1080.0f); }
int ui_scale_percent();
// Saved in <data dir>/ui_scale.txt; load_ui_scale() reads it at start-up.
void set_ui_scale(int percent);
void load_ui_scale();

// On-screen button prompts. Off shows keyboard words; Xbox and PlayStation
// show the pad's face buttons. One choice decides every hint, footer and
// dialog prompt in the app. Saved in <data dir>/prompt_icons.txt; Xbox is the
// default on Windows, PlayStation on the console and on Linux.
enum class PromptStyle { Off, Xbox, PlayStation };
int prompt_style_count();
const char *prompt_style_name(PromptStyle style);
PromptStyle prompt_style();
bool set_prompt_style(PromptStyle style);
void load_prompt_style();

// Typography (1920x1080 canvas): docs/DESIGN.md sizes x the UI scale.
inline int size_page_header() { return (int)S(52); }    // Bold
inline int size_section_header() { return (int)S(34); } // Semi-Bold
inline int size_card_title() { return (int)S(26); }     // Medium
inline int size_body() { return (int)S(22); }           // Regular
inline int size_small() { return (int)S(18); }          // Regular: kbd hints, details
// Semi-Bold: video subtitles, which keep their size at any UI scale.
constexpr int SIZE_SUBTITLE = (int)(42 * BASE_SCALE);

// Shape: softer than a card grid; large panels are noticeably rounded, pills
// stay fully rounded.
inline float radius_field() { return S(14); }    // cards, buttons, list rows
inline float radius_box() { return S(28); }      // large panels, hero glass
inline float radius_selector() { return S(99); } // pills: tabs, badges
inline float focus_ring() { return S(3); }

// Focus motion
constexpr float FOCUS_SCALE = 1.08f;
constexpr float FOCUS_DURATION = 0.15f;
constexpr float ALPHA_UNFOCUSED = 0.68f;

} // namespace theme
