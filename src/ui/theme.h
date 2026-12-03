// Design tokens (docs/DESIGN.md): Prism, the 1.4.0 identity. The names follow
// daisyUI's semantic theme roles (base-100/200/300, primary, accent, ...); the
// values are the Prism palette. Screens use these roles, never raw colours.
//
// The look is "liquid glass on ink": a near-black navy canvas, translucent
// surfaces that let artwork through, cool cyan and violet light, and a single
// aqua accent. Artwork supplies most of the colour; chrome stays quiet.
#pragma once

#include "../render/renderer.h"

namespace theme {

// Base: the backdrop and surfaces one elevation step above it.
inline const Color BASE_100 = rgb(0x05070E); // Ink: the canvas behind artwork
inline const Color BASE_200 = rgb(0x0C1220); // glass panels, list rows, keys
inline const Color BASE_300 = rgb(0x18223A); // raised glass, key caps, avatars
inline const Color BASE_CONTENT = rgb(0xF2F6FF);
inline const Color BASE_CONTENT_MUTED = rgb(0xC3CEE4);

// Prism light: cyan leads (focus, progress, active), violet follows (a second
// light source, focus on something already active), aqua marks state.
inline const Color PRIMARY = rgb(0x3CC9F2);   // refracted cyan: focus, active
inline const Color PRIMARY_CONTENT = rgb(0x03121A); // ink on cyan
inline const Color SECONDARY = rgb(0x8B7BFF); // refracted violet
inline const Color ACCENT = rgb(0x5FE3C0);    // aqua: "in use", toasts, best match
inline const Color ACCENT_CONTENT = BASE_100;
inline const Color WARNING = rgb(0xF3C46A);
inline const Color ERROR = rgb(0xFF7189);

// Glass: translucent surfaces with a lit top edge. Fill alpha is the default
// (drawn over artwork); dense panels use GLASS_SOLID instead.
inline const Color GLASS_EDGE = rgb(0xBFE9FF);
inline const Color HIGHLIGHT = rgb(0xE8F6FF);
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
inline float S(float v) { return v * ui_scale_value; }
int ui_scale_percent();
// Saved in <data dir>/ui_scale.txt; load_ui_scale() reads it at start-up.
void set_ui_scale(int percent);
void load_ui_scale();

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
