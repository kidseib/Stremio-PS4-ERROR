#include "prism.h"

#include "../net/images.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace prism {

namespace {
// Layout is computed for the canvas the app is drawing into (the window's own
// pixel size), not a fixed 1920x1080, so the page fills the window at any size.
#define W (theme::canvas_w())
#define H (theme::canvas_h())

// Triangle inset about its centroid: a cheap outline without line primitives.
void inset(float &x0, float &y0, float &x1, float &y1, float &x2, float &y2, float amount) {
	const float cx = (x0 + x1 + x2) / 3, cy = (y0 + y1 + y2) / 3;
	x0 = cx + (x0 - cx) * amount;
	y0 = cy + (y0 - cy) * amount;
	x1 = cx + (x1 - cx) * amount;
	y1 = cy + (y1 - cy) * amount;
	x2 = cx + (x2 - cx) * amount;
	y2 = cy + (y2 - cy) * amount;
}
} // namespace

void mark(Renderer &r, float x, float y, float s, float alpha, float focus) {
	// The triangle occupies the middle of the box; the beams use its sides.
	const float ax = x + s * 0.50f, ay = y + s * 0.10f;
	const float blx = x + s * 0.14f, bry = y + s * 0.86f;
	const float brx = x + s * 0.86f;
	const float split = 0.62f; // where the white beam enters

	// A soft halo while focused.
	if (focus > 0.02f) {
		r.rounded_rect(x - s * 0.08f, y - s * 0.08f, s * 1.16f, s * 1.16f, s * 0.26f,
				mix(theme::PRIMARY, theme::SECONDARY, 0.4f).with_alpha(0.22f * focus * alpha));
	}

	// Edge light: a slightly larger triangle behind the body.
	float ex0 = ax, ey0 = ay, ex1 = blx, ey1 = bry, ex2 = brx, ey2 = bry;
	inset(ex0, ey0, ex1, ey1, ex2, ey2, 1.10f); // grow by scaling about the centroid
	r.triangle(ex0, ey0, ex1, ey1, ex2, ey2, theme::HIGHLIGHT.with_alpha(0.30f * alpha));

	// Three facets: cyan, violet, and a deep base that grounds the shape.
	const float midx = x + s * 0.50f, midy = y + s * 0.74f;
	r.triangle(ax, ay, blx, bry, midx, midy, mix(theme::PRIMARY, theme::HIGHLIGHT, 0.18f).with_alpha(alpha));
	r.triangle(ax, ay, midx, midy, brx, bry, mix(theme::SECONDARY, theme::HIGHLIGHT, 0.10f).with_alpha(alpha));
	r.triangle(blx, bry, midx, midy, brx, bry, mix(theme::BASE_300, theme::SECONDARY, 0.45f).with_alpha(alpha));

	// An inner glass window catches the light.
	float ix0 = ax, iy0 = ay, ix1 = blx, iy1 = bry, ix2 = brx, iy2 = bry;
	inset(ix0, iy0, ix1, iy1, ix2, iy2, 0.52f);
	r.triangle(ix0, iy0 + s * 0.04f, ix1, iy1, ix2, iy2, theme::BASE_100.with_alpha(0.30f * alpha));

	// White beam in, three refracted beams out.
	const float beam = std::max(1.0f, s * 0.035f);
	r.rect(x + s * 0.02f, y + s * split, s * 0.46f, beam, theme::HIGHLIGHT.with_alpha(0.85f * alpha));
	const float out_x = x + s * 0.52f;
	const float out_w = s * 0.46f;
	const Color beams[3] = { theme::PRIMARY, theme::SECONDARY, theme::ACCENT };
	for (int i = 0; i < 3; i++) {
		const float by = y + s * (0.44f + i * 0.13f);
		r.rect(out_x, by, out_w, beam, beams[i].with_alpha(0.90f * alpha));
	}
}

float wordmark(Renderer &r, Font &font, float x, float baseline, const Color &c, float tracking) {
	const std::string text = "PRISM";
	const float advance = font.size() * tracking;
	float cx = x;
	for (char ch : text) {
		const std::string one(1, ch);
		r.text(font, one, cx, baseline, c);
		cx += font.measure(one) + advance;
	}
	return cx - advance - x;
}

float lockup(Renderer &r, Fonts &fonts, float x, float cy, float mark_size, const std::string &subtitle) {
	mark(r, x, cy - mark_size / 2, mark_size);
	const float tx = x + mark_size + theme::S(16);
	const float baseline = cy - (subtitle.empty() ? 0 : theme::S(9)) + fonts.section.size() * 0.36f;
	const float w = wordmark(r, fonts.section, tx, baseline, theme::BASE_CONTENT, 0.18f);
	if (!subtitle.empty()) {
		r.text(fonts.small, subtitle, tx + theme::S(2), baseline + theme::S(26), theme::BASE_CONTENT_MUTED);
	}
	return std::max(w, mark_size);
}

void glass(Renderer &r, float x, float y, float w, float h, float radius, float fill, float tint,
		const Color &tint_colour, float edge) {
	const Color body = tint > 0.0f ? mix(theme::BASE_200, tint_colour, tint) : theme::BASE_200;
	// The lit edge is a slightly larger rounded rect showing behind the fill.
	r.rounded_rect(x - 1, y - 1, w + 2, h + 2, radius + 1, mix(theme::BASE_100, theme::HIGHLIGHT, 0.55f).with_alpha(edge));
	r.rounded_rect(x, y, w, h, radius, body.with_alpha(fill));
	// Sheen across the top third, kept inside the straight edges so it cannot
	// spill past the rounded corners.
	const float inset = std::min(radius, h / 2);
	r.vertical_fade(x + inset, y + 1, std::max(0.0f, w - 2 * inset), h * 0.42f, theme::HIGHLIGHT, 0.06f + 0.06f * tint, 0.0f);
}

bool backdrop(Renderer &r, const std::vector<std::string> &images, float left, float strength,
		const std::vector<std::string> &headers) {
	const Texture &art = images::first(images, headers);
	if (!art.valid()) {
		empty_backdrop(r);
		return false;
	}
	r.image_cover(art, 0, 0, W, H, 0.94f * strength);
	// Cool the artwork a little so cyan chrome belongs on it.
	r.rect(0, 0, W, H, mix(theme::BASE_100, theme::SECONDARY, 0.55f).with_alpha(0.08f * strength));
	// A short scrim under the rail brand, and a longer one under the rows. Both
	// span the full width, so the artwork still reads edge to edge.
	r.vertical_fade(0, 0, W, H * 0.26f, theme::BASE_100, 0.58f * strength, 0.0f);
	r.vertical_fade(0, H * 0.40f, W, H * 0.60f, theme::BASE_100, 0.0f, 0.92f * strength);
	// Left-to-right scrim for the rail and the hero text, gone by mid-screen.
	r.horizontal_fade(0, 0, W * 0.56f, H, theme::BASE_100, 0.92f * strength, 0.0f);
	(void)left;
	return true;
}

void empty_backdrop(Renderer &r) {
	r.rect(0, 0, W, H, theme::BASE_100);
	// Washes from the palette's lights. They span the full width and fade only
	// vertically: a narrower panel would leave a visible rectangular seam, which
	// is exactly what a no-artwork screen must not look like.
	r.vertical_fade(0, 0, W, H * 0.78f, mix(theme::BASE_100, theme::PRIMARY, 0.34f), 0.50f, 0.0f);
	r.vertical_fade(0, H * 0.24f, W, H * 0.76f, mix(theme::BASE_100, theme::SECONDARY, 0.28f), 0.0f, 0.42f);
}

void theme_backdrop(Renderer &r) {
	r.rect(0, 0, W, H, theme::BASE_100);
	// One full-screen wash per theme. These are plain quads (the renderer has no
	// gradient path and no shader compiler on PS4), so a themed canvas costs no
	// more than the clear plus three draw calls; no texture or shader is added.
	switch (theme::palette()) {
		case theme::Palette::PurpleNebula:
			r.horizontal_fade(0, 0, W * 0.72f, H, mix(theme::BASE_100, theme::PRIMARY, 0.40f), 0.55f, 0.0f);
			r.horizontal_fade(W * 0.28f, 0, W * 0.72f, H, mix(theme::BASE_100, theme::SECONDARY, 0.38f), 0.0f, 0.48f);
			r.vertical_fade(0, H * 0.48f, W, H * 0.52f, mix(theme::BASE_100, theme::ACCENT, 0.22f), 0.0f, 0.30f);
			break;
		case theme::Palette::Light:
			r.vertical_fade(0, 0, W, H * 0.70f, mix(theme::BASE_100, theme::PRIMARY, 0.055f), 0.75f, 0.0f);
			r.vertical_fade(0, H * 0.40f, W, H * 0.60f, mix(theme::BASE_100, theme::SECONDARY, 0.045f), 0.0f, 0.55f);
			break;
		case theme::Palette::Dark:
			r.vertical_fade(0, 0, W, H * 0.60f, mix(theme::BASE_100, theme::PRIMARY, 0.045f), 0.60f, 0.0f);
			break;
		case theme::Palette::Stock:
			break; // the original ink canvas; artwork supplies the colour
	}
}

void splash(Renderer &r, Fonts &fonts, float alpha, float progress) {
	if (alpha <= 0.002f) return;
	r.push(W / 2, H / 2, 1.0f, alpha);
	empty_backdrop(r);
	const float mark_size = theme::S(132);
	mark(r, (W - mark_size) / 2, H / 2 - mark_size - theme::S(18), mark_size);
	// The wordmark centred under the mark, with generous tracking.
	const float wm = fonts.page_header.measure("PRISM") + 5 * fonts.page_header.size() * 0.18f;
	float cx = (W - wm) / 2;
	auto font = fonts.page_header;
	for (char ch : std::string("PRISM")) {
		const std::string one(1, ch);
		r.text(font, one, cx, H / 2 + theme::S(62), theme::BASE_CONTENT);
		cx += font.measure(one) + font.size() * 0.18f;
	}
#if defined(PRISM_CONSOLE)
	const std::string tag = "An independent media hub for PS4";
#else
	const std::string tag = "An independent media hub for your PC";
#endif
	r.text(fonts.body, tag, (W - fonts.body.measure(tag)) / 2, H / 2 + theme::S(104), theme::BASE_CONTENT_MUTED);
	const float bar_w = theme::S(240), bar_x = (W - bar_w) / 2, bar_y = H / 2 + theme::S(152);
	r.rounded_rect(bar_x, bar_y, bar_w, theme::S(4), theme::S(2), theme::BASE_300);
	r.rounded_rect(bar_x, bar_y, std::max(theme::S(4), bar_w * std::clamp(progress, 0.0f, 1.0f)), theme::S(4), theme::S(2), theme::PRIMARY);
	r.text(fonts.small, "Unofficial — not affiliated with Stremio or Sony", (W - fonts.small.measure("Unofficial — not affiliated with Stremio or Sony")) / 2,
			H - theme::S(56), theme::BASE_CONTENT_MUTED);
	r.pop();
}

} // namespace prism
