// The Prism identity and the glass surfaces every screen shares.
//
// The mark is drawn from geometry (triangles and light beams), so it scales
// cleanly at any UI scale and needs no texture: an original cyan/violet prism
// with a white beam entering and three refracted beams leaving. The wordmark
// is Inter with wide tracking. Nothing here is loaded from a file, so the
// brand costs no texture memory on the console.
#pragma once

#include "screen.h"
#include "theme.h"

#include <string>
#include <vector>

namespace prism {

// The triangular prism mark, `size` x `size` at (x, y).
void mark(Renderer &r, float x, float y, float size, float alpha = 1.0f, float focus = 0.0f);

// "PRISM" in wide tracking. Returns the width drawn.
float wordmark(Renderer &r, Font &font, float x, float baseline, const Color &c, float tracking = 0.16f);

// Mark + wordmark as one lockup, vertically centred on `cy`. Returns the
// total width. `subtitle` (optional) is drawn under the wordmark in small type.
float lockup(Renderer &r, Fonts &fonts, float x, float cy, float mark_size, const std::string &subtitle = "");

// A translucent panel with a lit edge and a top sheen. `tint` colours the
// glass slightly (e.g. PRIMARY for a focused surface).
void glass(Renderer &r, float x, float y, float w, float h, float radius, float fill = theme::GLASS_FILL,
		float tint = 0.0f, const Color &tint_colour = theme::PRIMARY, float edge = theme::GLASS_EDGE_ALPHA);

// The cinematic treatment: full-bleed artwork, a cool tint and the scrims that
// keep text and rows readable. `left` is the content's left inset, used for the
// left-to-right scrim. Returns false when there is no artwork (the caller can
// then draw a generated backdrop).
bool backdrop(Renderer &r, const std::vector<std::string> &images, float left, float strength = 1.0f,
		const std::vector<std::string> &headers = {});

// The generated fallback backdrop: the palette's canvas with two soft light
// washes.
void empty_backdrop(Renderer &r);

// A quiet full-screen canvas in the active palette. Purple Nebula uses wide
// purple/pink/blue washes; Light and Dark use a faint one; Stock stays ink.
// Called once per frame before the top screen draws, so screens that do not
// cover the canvas still belong to the theme. Three quads at most.
void theme_backdrop(Renderer &r);

// Launch splash: the mark, the wordmark and a loading hairline. `alpha` is the
// overlay opacity (1 = fully covering), `progress` 0..1 draws the hairline.
void splash(Renderer &r, Fonts &fonts, float alpha, float progress);

} // namespace prism
