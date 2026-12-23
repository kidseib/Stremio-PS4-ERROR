#include "components.h"

// Button bits are shared with the console (the quick-action menu reads them),
// so this header is needed by every build.
#include "../platform/platform.h"
#if !defined(STREMIO_PS4)
#include "mouse_targets.h"
#endif

#include <algorithm>
#include <cmath>

namespace ui {

using theme::S;

namespace {
const float TOAST_SECONDS = 2.5f, TOAST_FADE = 0.3f;

// Baseline that centres a line of `font` vertically on cy.
float centred_baseline(Font &font, float cy) {
	return cy + font.size() * 0.36f;
}

float cap_height(Font &font) {
	return font.size() * 1.5f;
}

// PlayStation face glyphs need a larger circle than the Xbox letters: the
// shapes (not letterforms) carry the meaning at 1280x720, so give them room.
float face_cap_height(Font &font) {
	return theme::prompt_style() == theme::PromptStyle::PlayStation ? font.size() * 1.9f : cap_height(font);
}

float cap_width(Font &font, const std::string &key) {
	return std::max(cap_height(font), font.measure(key) + font.size() * 0.8f);
}

bool face_prompt(Prompt prompt) {
	return prompt == Prompt::Accept || prompt == Prompt::Space || prompt == Prompt::Back || prompt == Prompt::Backspace ||
			prompt == Prompt::Triangle || prompt == Prompt::Square;
}

bool icon_prompt(Prompt prompt) {
	return face_prompt(prompt) || prompt == Prompt::Options || prompt == Prompt::Up || prompt == Prompt::Down ||
			prompt == Prompt::Left || prompt == Prompt::Right || prompt == Prompt::UpDown ||
			prompt == Prompt::LeftRight;
}

float hint_gap(Font &font) {
	return font.size() * 1.4f;
}
} // namespace

std::string prompt_name(Prompt prompt) {
	const theme::PromptStyle style = theme::prompt_style();
	if (style == theme::PromptStyle::Off) {
		switch (prompt) {
			case Prompt::Accept: return "Enter";
			case Prompt::Space: return "Space";
			case Prompt::Back: return "Esc";
			case Prompt::Backspace: return "Backspace";
			case Prompt::Triangle: return "T";
			case Prompt::Square: return "F";
			case Prompt::Options: return "F10";
			case Prompt::L1: return "Q";
			case Prompt::R1: return "E";
			case Prompt::Shoulders: return "Q / E";
			case Prompt::Up: return "Up";
			case Prompt::Down: return "Down";
			case Prompt::Left: return "Left";
			case Prompt::Right: return "Right";
			case Prompt::UpDown: return "Up / Down";
			case Prompt::LeftRight: return "Left / Right";
		}
		return std::string();
	}
	if (style == theme::PromptStyle::Xbox) {
		switch (prompt) {
			case Prompt::Accept: return "A";
			case Prompt::Space: return "A";
			case Prompt::Back: return "B";
			case Prompt::Backspace: return "B";
			case Prompt::Triangle: return "Y";
			case Prompt::Square: return "X";
			case Prompt::Options: return "Menu";
			case Prompt::L1: return "LB";
			case Prompt::R1: return "RB";
			case Prompt::Shoulders: return "LB / RB";
			case Prompt::Up: return "Up";
			case Prompt::Down: return "Down";
			case Prompt::Left: return "Left";
			case Prompt::Right: return "Right";
			case Prompt::UpDown: return "D-pad";
			case Prompt::LeftRight: return "D-pad";
		}
		return std::string();
	}
	switch (prompt) {
		case Prompt::Accept: return "\xC3\x97";
		case Prompt::Space: return "\xC3\x97";
		case Prompt::Back: return "\xE2\x97\x8B";
		case Prompt::Backspace: return "\xE2\x97\x8B";
		case Prompt::Triangle: return "\xE2\x96\xB3";
		case Prompt::Square: return "\xE2\x96\xA1";
		case Prompt::Options: return "Options";
		case Prompt::L1: return "L1";
		case Prompt::R1: return "R1";
		case Prompt::Shoulders: return "L1 / R1";
		case Prompt::Up: return "Up";
		case Prompt::Down: return "Down";
		case Prompt::Left: return "Left";
		case Prompt::Right: return "Right";
		case Prompt::UpDown: return "D-pad";
		case Prompt::LeftRight: return "D-pad";
	}
	return std::string();
}

namespace {

// A console screen writes its hint row in the pad's own symbols ("×", "○",
// "□", "△", "OPTIONS", "L1/R1"). This table says what each one does, so the
// same row on a PC reads the key that does that job in the set chosen in
// Settings: Enter, Esc, T, F, F10, Q and E. A key with no pad meaning (the
// arrows, "R3") keeps its literal spelling, because a keyboard has those.
#if !defined(STREMIO_PS4)
struct PadSymbol {
	const char *key;
	Prompt prompt;
	uint32_t button;
};

const PadSymbol PAD_SYMBOLS[] = {
		{ "\xC3\x97", Prompt::Accept, platform::BUTTON_ACCEPT },         // Cross
		{ "\xE2\x97\x8B", Prompt::Back, platform::BUTTON_BACK },         // Circle
		{ "\xE2\x96\xA1", Prompt::Square, platform::BUTTON_SQUARE },     // square
		{ "\xE2\x96\xB3", Prompt::Triangle, platform::BUTTON_TRIANGLE }, // triangle
		{ "OPTIONS", Prompt::Options, platform::BUTTON_OPTIONS },
		{ "Options", Prompt::Options, platform::BUTTON_OPTIONS },
		{ "L1/R1", Prompt::Shoulders, 0 }, // two keys: the chips name them
		{ "L1", Prompt::L1, platform::BUTTON_L1 },
		{ "R1", Prompt::R1, platform::BUTTON_R1 },
};

// The name this build draws for a hand-written pad symbol, when the key is one.
bool named_key(const std::string &key, std::string &out) {
	for (const PadSymbol &symbol : PAD_SYMBOLS) {
		if (key != symbol.key) continue;
		out = prompt_name(symbol.prompt);
		return true;
	}
	return false;
}
#endif

// The list with its pad symbols named the way this build draws them. The
// console uses the list exactly as the screen wrote it, so nothing changes
// there.
std::vector<Hint> named_hints(const std::vector<Hint> &list) {
#if defined(STREMIO_PS4)
	return list;
#else
	std::vector<Hint> out;
	out.reserve(list.size());
	for (const Hint &hint : list) {
		std::string name;
		if (!hint.key.empty() && named_key(hint.key, name)) out.emplace_back(name.c_str(), hint.label);
		else out.push_back(hint);
	}
	return out;
#endif
}

} // namespace

float approach(float current, float target, double dt) {
	const float k = 1.0f - std::exp(-(float)dt * 3.0f / theme::FOCUS_DURATION);
	return current + (target - current) * k;
}

float follow(float scroll, float start, float size, float view, double dt) {
	float target = scroll;
	if (start - target < 0) target = start;
	if (start + size - target > view) target = start + size - view;
	return approach(scroll, target, dt);
}

void begin_focus(Renderer &r, float x, float y, float w, float h, float radius, float focus, float scale,
		const Color &ring) {
	r.push(x + w / 2, y + h / 2, 1.0f + (scale - 1.0f) * focus, 1.0f);
	if (focus > 0.02f) {
		const float t = theme::focus_ring();
		r.rounded_rect(x - t, y - t, w + 2 * t, h + 2 * t, radius + t, ring.with_alpha(focus));
	}
}

void end_focus(Renderer &r, float x, float y, float w, float h, float radius, float focus, const Color &behind) {
	const float opacity = theme::ALPHA_UNFOCUSED + (1.0f - theme::ALPHA_UNFOCUSED) * focus;
	if (opacity < 0.999f) r.rounded_rect(x, y, w, h, radius, behind.with_alpha(1.0f - opacity));
	r.pop();
}

float chip_width(Font &font, const std::string &label) {
	return font.measure(label) + font.size() * 2.0f;
}

void chip(Renderer &r, Font &font, const std::string &label, float x, float y, float w, float h, bool active,
		float focus, const Color &behind) {
	const float R = theme::radius_selector();
	begin_focus(r, x, y, w, h, R, focus, theme::FOCUS_SCALE, active ? theme::SECONDARY : theme::PRIMARY);
	r.rounded_rect(x, y, w, h, R, active ? theme::PRIMARY : mix(theme::BASE_200, theme::BASE_300, focus));
	// (Opaque: translucent text would be blended toward the backdrop, not the chip.)
	const Color muted = mix(theme::BASE_200, theme::BASE_CONTENT, theme::ALPHA_UNFOCUSED);
	const Color fg = active ? theme::PRIMARY_CONTENT : mix(muted, theme::BASE_CONTENT, focus);
	r.text(font, label, x + (w - font.measure(label)) / 2, centred_baseline(font, y + h / 2), fg);
	if (active) {
		end_focus(r, x, y, w, h, R, focus, behind);
	} else {
		r.pop(); // inactive chips are dimmed by their muted label
	}
}

float badge_height(Font &font) {
	return font.size() * 1.5f;
}

float badge_width(Font &font, const std::string &text) {
	return font.measure(text) + font.size() * 1.2f;
}

float badge(Renderer &r, Font &font, const std::string &text, float x, float y, const Color &bg, const Color &fg) {
	const float w = badge_width(font, text), h = badge_height(font);
	r.rounded_rect(x, y, w, h, theme::radius_selector(), bg);
	r.text(font, text, x + font.size() * 0.6f, centred_baseline(font, y + h / 2), fg);
	return w;
}

void progress(Renderer &r, float x, float y, float w, float h, float value, float alpha) {
	r.rounded_rect(x, y, w, h, h / 2, theme::BASE_CONTENT.with_alpha(0.25f * alpha));
	value = std::clamp(value, 0.0f, 1.0f);
	if (value > 0) r.rounded_rect(x, y, std::max(h, w * value), h, h / 2, theme::PRIMARY.with_alpha(alpha));
}

void status(Renderer &r, float cx, float cy, const Color &c) {
	const float d = S(12);
	r.rounded_rect(cx - d / 2, cy - d / 2, d, d, d / 2, c);
}

#if !defined(STREMIO_PS4)
namespace {
MouseTargets g_mouse_targets;
}

// 2.0.2: text fields say so, so the pointer can become an I-beam over them
// and a hand over everything that takes a click.
int g_text_ids[128];
int g_text_count = 0;

void mouse_begin_frame() {
	g_mouse_targets.begin();
	g_text_count = 0;
}

void mouse_target(int id, float x, float y, float w, float h) { g_mouse_targets.add(id, x, y, w, h); }

void mouse_target_text(int id, float x, float y, float w, float h) {
	g_mouse_targets.add(id, x, y, w, h);
	if (g_text_count < (int)(sizeof(g_text_ids) / sizeof(g_text_ids[0]))) g_text_ids[g_text_count++] = id;
}

bool mouse_is_text(int id) {
	for (int i = 0; i < g_text_count; i++)
		if (g_text_ids[i] == id) return true;
	return false;
}

int mouse_hit(float x, float y) { return g_mouse_targets.hit(x, y); }

int mouse_count() { return g_mouse_targets.count(); }
bool mouse_rect(int i, int &id, float &x, float &y, float &w, float &h) {
	if (i < 0 || i >= g_mouse_targets.count()) return false;
	const ui::MouseRect &r = g_mouse_targets.at(i);
	id = r.id; x = r.x; y = r.y; w = r.w; h = r.h;
	return true;
}

namespace {
int g_hovered = -1;   // the control under the pointer
int g_pressed = -1;   // the control the left button went down on
bool g_held = false;  // ... and the button is still down
} // namespace

void mouse_set_state(int hovered, int pressed, bool held) {
	g_hovered = hovered;
	if (held) {
		if (pressed != g_pressed && pressed >= 0) g_pressed = pressed;
	} else {
		g_pressed = -1;
	}
	g_held = held;
}

int mouse_clicks() {
#if defined(_WIN32)
	return platform::mouse().clicks >= 2 ? 2 : 1;
#else
	return 1;
#endif
}

bool mouse_shift() {
#if defined(_WIN32)
	return platform::mouse().shift;
#else
	return false;
#endif
}

void mouse_draw_states(Renderer &r) {
	auto tint = [&](int id, float alpha) {
		if (id < 0 || id == MOUSE_BACK) return;
		const MouseRect *rect = g_mouse_targets.find(id);
		if (!rect) return;
		r.rounded_rect(rect->x, rect->y, rect->w, rect->h, S(10), rgb(0xFFFFFF).with_alpha(alpha));
	};
	if (g_held) tint(g_pressed, 0.16f); // pushed in
	tint(g_hovered, 0.05f);             // under the pointer
}

void mouse_draw_debug(Renderer &r) {
	// Thin outline per registered rectangle. Colour by id band so a picture can
	// be read without the log: rail ids are magenta, page controls green.
	const float th = std::max(1.0f, theme::S(2));
	const int n = g_mouse_targets.count();
	for (int i = 0; i < n; i++) {
		const MouseRect &t = g_mouse_targets.at(i);
		const Color c = (t.id >= 900000) ? rgb(0xFF3BD1) : (t.id < 1000 ? rgb(0x00E676) : rgb(0x00CFFF));
		r.rect(t.x, t.y, t.w, th, c);
		r.rect(t.x, t.y + t.h - th, t.w, th, c);
		r.rect(t.x, t.y, th, t.h, c);
		r.rect(t.x + t.w - th, t.y, th, t.h, c);
	}
}

void mouse_back_edge(float width) { g_mouse_targets.add(MOUSE_BACK, 0, 0, width, theme::canvas_h()); }

void mouse_draw_back_pointer(Renderer &r, float x, float y) {
	const float s = theme::S(24);
	auto arrow = [&](float ox, float oy, float scale, const Color &c) {
		r.triangle(x + ox, y + oy + 0.42f * s * scale, x + ox + 0.38f * s * scale,
				y + oy + 0.08f * s * scale, x + ox + 0.38f * s * scale,
				y + oy + 0.76f * s * scale, c);
		r.rect(x + ox + 0.34f * s * scale, y + oy + 0.31f * s * scale, 0.54f * s * scale,
				0.22f * s * scale, c);
	};
	arrow(-S(1.5f), -S(1.5f), 1.10f, rgb(0x08101C).with_alpha(0.75f));
	arrow(0, 0, 1.0f, rgb(0xFFFFFF));
}

void mouse_draw_pointer(Renderer &r, float x, float y) {
	// 2.0.2: the OS pointer is the Prism cursor now (platform::set_pointer); this
	// drawn arrow is kept only for the debug hit pictures.
	const float s = theme::S(24);
	// A native arrow, drawn as a triangle fan: tip at the hot spot, a notch at
	// the tail. A dark offset copy gives it an outline on bright artwork.
	auto arrow = [&](float ox, float oy, float scale, const Color &c) {
		const float px[7] = { 0.00f, 0.00f, 0.20f, 0.38f, 0.52f, 0.34f, 0.56f };
		const float py[7] = { 0.00f, 0.78f, 0.63f, 0.98f, 0.92f, 0.55f, 0.55f };
		for (int i = 1; i + 1 < 7; i++)
			r.triangle(x + ox + px[0] * s * scale, y + oy + py[0] * s * scale, x + ox + px[i] * s * scale,
					y + oy + py[i] * s * scale, x + ox + px[i + 1] * s * scale,
					y + oy + py[i + 1] * s * scale, c);
	};
	arrow(-S(1.5f), -S(1.5f), 1.10f, rgb(0x08101C).with_alpha(0.75f));
	arrow(0, 0, 1.0f, rgb(0xFFFFFF));
}
#endif

void avatar(Renderer &r, Font &font, const std::string &name, float x, float y, float size) {
	r.rounded_rect(x, y, size, size, size / 2, theme::BASE_300);
	size_t first = 0; // whole UTF-8 character (e.g. "Ж", "千")
	if (!name.empty()) next_codepoint(name, first);
	std::string initial = name.empty() ? "?" : name.substr(0, first);
	if (initial[0] >= 'a' && initial[0] <= 'z') initial[0] = (char)(initial[0] - 'a' + 'A');
	r.text(font, initial, x + (size - font.measure(initial)) / 2, centred_baseline(font, y + size / 2), theme::BASE_CONTENT);
}

namespace {

float prompt_width(Font &font, Prompt prompt) {
	if (theme::prompt_style() == theme::PromptStyle::Off || !icon_prompt(prompt))
		return cap_width(font, prompt_name(prompt));
	return face_prompt(prompt) ? face_cap_height(font) : cap_height(font);
}

// daisyUI kbd: a raised cap, its border thicker at the bottom.
float draw_key_cap(Renderer &r, Font &font, const std::string &key, float x, float baseline) {
	const float w = cap_width(font, key), h = cap_height(font);
	const float y = baseline - font.size() * 0.36f - h / 2;
	const float radius = S(8), edge = S(1.5f);
	r.rounded_rect(x, y, w, h, radius, mix(theme::BASE_300, theme::BASE_CONTENT, 0.25f));
	r.rounded_rect(x + edge, y + edge, w - 2 * edge, h - 3 * edge, radius - edge, theme::BASE_300);
	r.text(font, key, x + (w - font.measure(key)) / 2, centred_baseline(font, y + (h - edge) / 2), theme::BASE_CONTENT);
	return w;
}

// A round face button: a filled Xbox circle with its letter, or a PlayStation
// circle with a large, bright geometric shape. The shapes are drawn from
// primitives, not the small UI font, so they stay crisp at 1280x720. The brand
// colours are fixed and do not follow the palette, like the controller.
float draw_face_cap(Renderer &r, Font &font, Prompt prompt, float x, float baseline) {
	const float h = face_cap_height(font);
	const float y = baseline - font.size() * 0.36f - h / 2;
	const float cy = y + h / 2;
	const bool xbox = theme::prompt_style() == theme::PromptStyle::Xbox;
	if (xbox) {
		const char *glyph = "";
		Color bg = rgb(0x1A2233), fg = theme::BASE_CONTENT;
		switch (prompt) {
			case Prompt::Accept:
			case Prompt::Space: glyph = "A"; bg = rgb(0x107C10); fg = rgb(0xFFFFFF); break;
			case Prompt::Back:
			case Prompt::Backspace: glyph = "B"; bg = rgb(0xD13438); fg = rgb(0xFFFFFF); break;
			case Prompt::Triangle: glyph = "Y"; bg = rgb(0xFFB900); fg = rgb(0x1A1A1A); break;
			case Prompt::Square: glyph = "X"; bg = rgb(0x0078D7); fg = rgb(0xFFFFFF); break;
			default: break;
		}
		r.rounded_rect(x, y, h, h, h / 2, bg);
		r.text(font, glyph, x + (h - font.measure(glyph)) / 2, centred_baseline(font, cy), fg);
		return h;
	}

	// A lighter slate ring around a deep blue face: the circle is no longer
	// near-black, so the coloured shape reads against it.
	r.rounded_rect(x, y, h, h, h / 2, rgb(0x46587A));
	r.rounded_rect(x + S(1.5f), y + S(1.5f), h - S(3), h - S(3), (h - S(3)) / 2, rgb(0x233049));
	const float cx = x + h / 2;
	const float g = h * 0.58f;
	auto bar = [&](float x1, float y1, float x2, float y2, float thickness, const Color &color) {
		const float dx = x2 - x1, dy = y2 - y1;
		const float len = std::max(1.0f, (float)std::sqrt(dx * dx + dy * dy));
		const float nx = -dy / len * thickness / 2, ny = dx / len * thickness / 2;
		r.triangle(x1 + nx, y1 + ny, x2 + nx, y2 + ny, x2 - nx, y2 - ny, color);
		r.triangle(x1 + nx, y1 + ny, x2 - nx, y2 - ny, x1 - nx, y1 - ny, color);
	};
	switch (prompt) {
		case Prompt::Accept:
		case Prompt::Space: {
			const Color c = rgb(0x74B4FF);
			bar(cx - g * 0.42f, cy - g * 0.42f, cx + g * 0.42f, cy + g * 0.42f, h * 0.13f, c);
			bar(cx + g * 0.42f, cy - g * 0.42f, cx - g * 0.42f, cy + g * 0.42f, h * 0.13f, c);
			break;
		}
		case Prompt::Back:
		case Prompt::Backspace: {
			const float radius = g * 0.48f, ring = h * 0.11f;
			r.rounded_rect(cx - radius, cy - radius, radius * 2, radius * 2, radius, rgb(0xFF8494));
			r.rounded_rect(cx - radius + ring, cy - radius + ring, (radius - ring) * 2, (radius - ring) * 2,
					radius - ring, rgb(0x233049));
			break;
		}
		case Prompt::Triangle:
			r.triangle(cx, cy - g * 0.52f, cx - g * 0.52f, cy + g * 0.38f, cx + g * 0.52f, cy + g * 0.38f,
					rgb(0x74E6A2));
			break;
		case Prompt::Square:
			r.rounded_rect(cx - g * 0.43f, cy - g * 0.43f, g * 0.86f, g * 0.86f, S(4), rgb(0xFF9ADB));
			break;
		default: break;
	}
	return h;
}

// Options is the menu button (three lines); the D-pad is a plus, or a single
// arrow when only one direction is meant.
float draw_icon_cap(Renderer &r, Font &font, Prompt prompt, float x, float baseline) {
	if (face_prompt(prompt)) return draw_face_cap(r, font, prompt, x, baseline);
	const float h = cap_height(font);
	const float y = baseline - font.size() * 0.36f - h / 2;
	const float cx = x + h / 2, cy = y + h / 2;
	const float radius = S(8), edge = S(1.5f);
	r.rounded_rect(x, y, h, h, radius, mix(theme::BASE_300, theme::BASE_CONTENT, 0.25f));
	r.rounded_rect(x + edge, y + edge, h - 2 * edge, h - 3 * edge, radius - edge, theme::BASE_300);
	if (prompt == Prompt::Options) {
		const float line_w = h * 0.46f, line_h = std::max(S(2), h * 0.075f);
		for (int i = -1; i <= 1; i++)
			r.rounded_rect(cx - line_w / 2, cy + i * h * 0.17f - line_h / 2, line_w, line_h, line_h / 2,
					theme::BASE_CONTENT);
	} else if (prompt == Prompt::Up || prompt == Prompt::Down || prompt == Prompt::Left || prompt == Prompt::Right) {
		const char *arrow = prompt == Prompt::Up ? "\xE2\x96\xB2" : prompt == Prompt::Down ? "\xE2\x96\xBC"
				: prompt == Prompt::Left ? "\xE2\x97\x80" : "\xE2\x96\xB6";
		r.text(font, arrow, x + (h - font.measure(arrow)) / 2, centred_baseline(font, cy), theme::BASE_CONTENT);
	} else {
		const float arm = h * 0.18f, len = h * 0.50f;
		r.rounded_rect(cx - arm / 2, cy - len / 2, arm, len, arm / 2, theme::BASE_CONTENT);
		r.rounded_rect(cx - len / 2, cy - arm / 2, len, arm, arm / 2, theme::BASE_CONTENT);
	}
	return h;
}

} // namespace

float kbd_width(Font &font, Prompt prompt) {
	return prompt_width(font, prompt);
}

float kbd(Renderer &r, Font &font, Prompt prompt, float x, float baseline) {
	if (theme::prompt_style() == theme::PromptStyle::Off || !icon_prompt(prompt))
		return draw_key_cap(r, font, prompt_name(prompt), x, baseline);
	return draw_icon_cap(r, font, prompt, x, baseline);
}

float kbd_width(Font &font, const std::string &key) { return cap_width(font, key); }

float kbd(Renderer &r, Font &font, const std::string &key, float x, float baseline) {
	return draw_key_cap(r, font, key, x, baseline);
}

float hints_width(Font &font, const std::vector<Hint> &list) {
	const std::vector<Hint> named = named_hints(list);
	float w = 0;
	for (const Hint &h : named) {
		const float key = h.key.empty() ? prompt_width(font, h.prompt) : cap_width(font, h.key);
		w += key + font.size() * 0.5f + font.measure(h.label) + hint_gap(font);
	}
	return named.empty() ? 0 : w - hint_gap(font);
}

void hints(Renderer &r, Font &font, const std::vector<Hint> &list, float x, float baseline) {
	for (const Hint &h : named_hints(list)) {
		x += (h.key.empty() ? kbd(r, font, h.prompt, x, baseline) : kbd(r, font, h.key, x, baseline)) +
				font.size() * 0.5f;
		x += r.text(font, h.label, x, baseline, theme::BASE_CONTENT_MUTED) + hint_gap(font);
	}
}

namespace {
float chip_height(Font &font) { return font.size() * 2.05f; }
float chip_pad(Font &font) { return font.size() * 0.66f; }
float chip_gap(Font &font) { return font.size() * 0.5f; }
float chip_width(Font &font, const Hint &h) {
	const float key = h.key.empty() ? prompt_width(font, h.prompt) : cap_width(font, h.key);
	return chip_pad(font) * 2 + key + font.size() * 0.45f + font.measure(h.label);
}
} // namespace

float hint_buttons_width(Font &font, const std::vector<Hint> &list) {
	const std::vector<Hint> named = named_hints(list);
	float w = 0;
	for (const Hint &h : named) w += chip_width(font, h) + chip_gap(font);
	return named.empty() ? 0 : w - chip_gap(font);
}

// A footer a PC user can click: every action is a chip with its key small on
// the left. The key is the same one the pad shows, so nothing is lost there.
float hint_buttons(Renderer &r, Font &font, const std::vector<Hint> &list, float x, float baseline, int base, int hovered) {
	const float h = chip_height(font), pad = chip_pad(font), gap = chip_gap(font);
	const float y = baseline - font.size() * 0.36f - h / 2;
	const float text_baseline = y + h / 2 + font.size() * 0.36f;
	const std::vector<Hint> named = named_hints(list);
	float cx = x;
	for (size_t i = 0; i < named.size(); i++) {
		const Hint &hint = named[i];
		const float w = chip_width(font, hint);
		const bool hot = (int)i == hovered;
		r.rounded_rect(cx, y, w, h, S(10),
				hot ? mix(theme::BASE_200, theme::PRIMARY, 0.45f) : theme::BASE_200.with_alpha(0.62f));
		const float key_w = hint.key.empty() ? prompt_width(font, hint.prompt) : cap_width(font, hint.key);
		if (hint.key.empty()) kbd(r, font, hint.prompt, cx + pad, text_baseline);
		else kbd(r, font, hint.key, cx + pad, text_baseline);
		r.text(font, hint.label, cx + pad + key_w + font.size() * 0.45f, text_baseline,
				hot ? theme::BASE_CONTENT : theme::BASE_CONTENT_MUTED);
#if !defined(STREMIO_PS4)
		mouse_target(base + (int)i, cx, y, w, h);
#endif
		cx += w + gap;
	}
	return named.empty() ? 0 : cx - gap - x;
}

#if !defined(STREMIO_PS4)
namespace {

// Filled by the last pc_hints call, so a click maps back to the same action.
std::vector<uint32_t> g_pc_hint_buttons;

} // namespace

float pc_hints(Renderer &r, Font &font, const std::vector<Hint> &list, float x, float baseline,
		int base, int hovered) {
	std::vector<Hint> named;
	named.reserve(list.size());
	g_pc_hint_buttons.clear();
	for (const Hint &hint : list) {
		bool matched = false;
		if (!hint.key.empty()) {
			for (const PadSymbol &symbol : PAD_SYMBOLS) {
				if (hint.key != symbol.key) continue;
				named.emplace_back(symbol.prompt, hint.label);
				g_pc_hint_buttons.push_back(symbol.button);
				matched = true;
				break;
			}
		}
		if (matched) continue;
		named.push_back(hint);
		g_pc_hint_buttons.push_back(0);
	}
	return hint_buttons(r, font, named, x, baseline, base, hovered);
}

uint32_t pc_hint_button_at(int index) {
	if (index < 0 || index >= (int)g_pc_hint_buttons.size()) return 0;
	return g_pc_hint_buttons[(size_t)index];
}
#endif

namespace {

size_t utf8_length(unsigned char c) {
	if (c < 0x80) return 1;
	if ((c >> 5) == 0x6) return 2;
	if ((c >> 4) == 0xE) return 3;
	if ((c >> 3) == 0x1E) return 4;
	return 1;
}

// The byte start of character `index` in a UTF-8 string.
size_t byte_of_char(const std::string &utf8, size_t index) {
	size_t at = 0;
	for (size_t n = 0; n < index && at < utf8.size(); n++) at += utf8_length((unsigned char)utf8[at]);
	return std::min(at, utf8.size());
}

// How many whole characters come before `bytes`.
size_t chars_before(const std::string &utf8, size_t bytes) {
	size_t count = 0, at = 0;
	while (at < utf8.size() && at < bytes) {
		at += utf8_length((unsigned char)utf8[at]);
		count++;
	}
	return count;
}

size_t char_count(const std::string &utf8) { return chars_before(utf8, utf8.size()); }

// The pixel start of every character, plus the end of the last one.
std::vector<float> char_offsets(Font &font, const std::string &utf8) {
	std::vector<float> offsets;
	const size_t count = char_count(utf8);
	offsets.reserve(count + 1);
	offsets.push_back(0.0f);
	for (size_t i = 0; i < count; i++) {
		offsets.push_back(font.measure(utf8.substr(0, byte_of_char(utf8, i + 1))));
	}
	return offsets;
}

} // namespace

void text_field(Renderer &r, Font &font, TextField &field, float &scroll, float x, float y, float w, float h,
		float pad, const TextFieldPaint &paint) {
	const float R = theme::radius_field();
	if (paint.focused) {
		const float t = theme::focus_ring();
		r.rounded_rect(x - t, y - t, w + 2 * t, h + 2 * t, R + t, theme::PRIMARY);
	}
	r.rounded_rect(x, y, w, h, R, paint.focused ? theme::BASE_200 : mix(theme::BASE_200, theme::BASE_300, 0.35f));

	const float room = std::max(S(24), w - pad * 2);
	const float baseline = y + h / 2 + font.size() * 0.36f;
	const float tx = x + pad;
	const std::string shown = field.shown();
	const std::vector<float> offsets = char_offsets(font, shown);
	const size_t total = offsets.size() - 1;
	const size_t caret_char = std::min(chars_before(field.text(), field.caret()), total);
	const size_t anchor_char = std::min(chars_before(field.text(), field.anchor()), total);

	if (field.empty() && !paint.placeholder.empty()) {
		scroll = 0;
		r.text(font, font.ellipsize(paint.placeholder, room), tx, baseline, theme::BASE_CONTENT_MUTED);
		return;
	}

	// Keep the caret inside the box; long values scroll instead of running on.
	if (offsets[caret_char] - scroll > room) scroll = offsets[caret_char] - room;
	if (offsets[caret_char] - scroll < 0) scroll = offsets[caret_char];
	scroll = std::max(0.0f, scroll);

	size_t first = 0;
	while (first < total && offsets[first + 1] - scroll <= 0) first++;
	size_t last = first;
	while (last < total && offsets[last + 1] - scroll <= room) last++;

	// Selection behind the text, so the glyphs stay readable on top.
	if (field.has_selection() && paint.focused) {
		const size_t from = std::min(caret_char, anchor_char), to = std::max(caret_char, anchor_char);
		const float sx = std::max(0.0f, offsets[from] - scroll);
		const float ex = std::min(room, offsets[to] - scroll);
		if (ex > sx)
			r.rect(tx + sx, baseline - font.size() * 0.95f, ex - sx, font.size() * 1.25f, theme::PRIMARY.with_alpha(0.30f));
	}

	const std::string visible = shown.substr(byte_of_char(shown, first), byte_of_char(shown, last) - byte_of_char(shown, first));
	if (!visible.empty()) r.text(font, visible, tx + offsets[first] - scroll, baseline, theme::BASE_CONTENT);

	if (paint.caret && paint.focused && std::fmod(paint.time, 1.0) < 0.55) {
		const float cx = std::clamp(tx + offsets[caret_char] - scroll, tx, tx + room);
		r.rect(cx, baseline - font.size() * 0.85f, std::max(S(2), S(2)), font.size() * 1.1f, theme::PRIMARY);
	}
}

#if !defined(STREMIO_PS4)
namespace {
const float MENU_ROW = 44.0f; // at 100% UI scale
const char *MENU_LABEL[ui::TextMenu::ACT_COUNT] = { "Cut", "Copy", "Paste", "Select all" };
} // namespace

void TextMenu::open(float x, float y, bool has_selection, bool password, bool clipboard_has_text) {
	enabled_[ACT_CUT] = has_selection && !password;
	enabled_[ACT_COPY] = has_selection && !password;
	enabled_[ACT_PASTE] = clipboard_has_text;
	enabled_[ACT_SELECT_ALL] = true;
	open_ = true;
	selected_ = enabled_[ACT_CUT] ? ACT_CUT : enabled_[ACT_PASTE] ? ACT_PASTE : ACT_SELECT_ALL;
	w_ = S(196);
	h_ = S(MENU_ROW) * ACT_COUNT + S(12);
	// Open inside the window, with the pointer at the top-left corner of the
	// first row, as a Windows context menu does.
	x_ = std::clamp(x, S(8), theme::canvas_w() - w_ - S(8));
	y_ = std::clamp(y, S(8), theme::canvas_h() - h_ - S(8));
}

bool TextMenu::hit(float x, float y) const {
	return open_ && x >= x_ && x < x_ + w_ && y >= y_ && y < y_ + h_;
}

void TextMenu::select(int index) {
	if (index >= 0 && index < ACT_COUNT) selected_ = index;
}

// Steps to the next row a menu can offer, wrapping, so Up and Down skip the
// rows this moment cannot use.
void TextMenu::move(int delta) {
	if (delta == 0) return;
	for (int step = 1; step <= ACT_COUNT; step++) {
		const int candidate = ((selected_ + delta * step) % ACT_COUNT + ACT_COUNT) % ACT_COUNT;
		if (enabled_[candidate]) {
			selected_ = candidate;
			return;
		}
	}
}

void TextMenu::draw(Renderer &r, Font &font, int hovered) const {
	if (!open_) return;
	r.rounded_rect(x_ - S(3), y_ - S(3), w_ + S(6), h_ + S(6), theme::radius_field() + S(3), rgb(0x000000).with_alpha(0.45f));
	r.rounded_rect(x_, y_, w_, h_, theme::radius_field(), mix(theme::BASE_200, theme::BASE_300, 0.55f));
	const float row_h = S(MENU_ROW);
	for (int i = 0; i < ACT_COUNT; i++) {
		const float ry = y_ + S(6) + i * row_h;
		const bool hot = enabled_[i] && (hovered == i || (hovered < 0 && i == selected_));
		if (hot) r.rounded_rect(x_ + S(6), ry, w_ - S(12), row_h, S(8), theme::PRIMARY.with_alpha(0.28f));
		r.text(font, MENU_LABEL[i], x_ + S(16), ry + row_h / 2 + font.size() * 0.36f,
				enabled_[i] ? theme::BASE_CONTENT : theme::BASE_CONTENT.with_alpha(0.35f));
		if (enabled_[i]) mouse_target(MOUSE_TEXT_MENU + i, x_ + S(6), ry, w_ - S(12), row_h);
	}
}
#endif

void Toast::show(const std::string &text, bool error) {
	text_ = text;
	error_ = error;
	time_ = TOAST_SECONDS;
}

void Toast::update(double dt) {
	if (time_ > 0) time_ -= (float)dt;
}

void Toast::draw(Renderer &r, Font &font, float cx, float y) const {
	if (time_ <= 0) return;
	const Color tone = error_ ? theme::ERROR : theme::ACCENT;
	const float pad = font.size() * 0.9f, dot = S(12);
	const float h = font.size() * 2.2f;
	const float w = pad + dot + font.size() * 0.6f + font.measure(text_) + pad;
	const float x = cx - w / 2;
	r.push(cx, y, 1.0f, std::min(1.0f, time_ / TOAST_FADE));
	r.rounded_rect(x, y, w, h, theme::radius_field(), mix(theme::BASE_200, tone, 0.18f));
	status(r, x + pad + dot / 2, y + h / 2, tone);
	r.text(font, text_, x + pad + dot + font.size() * 0.6f, centred_baseline(font, y + h / 2), theme::BASE_CONTENT);
	r.pop();
}

void QuickMenu::open(std::vector<Item> items) {
        items_ = std::move(items);
        selected_ = 0;
        active_ = !items_.empty();
        choose_pending_ = false;
        anim_ = 0;
        focus_.assign(items_.size(), 0.0f);
}

int QuickMenu::update(double dt, uint32_t pressed) {
        if (!active_) return -1;
        anim_ = std::min(1.0f, anim_ + (float)dt * 7.0f);
        if (choose_pending_) {
                choose_pending_ = false;
                const int index = selected_;
                const bool enabled = index >= 0 && index < (int)items_.size() && items_[(size_t)index].enabled;
                close();
                return enabled ? index : -1;
        }
        focus_.resize(items_.size(), 0.0f);
        if (pressed & platform::BUTTON_BACK) {
                close();
                return -1;
        }
        if (pressed & platform::BUTTON_UP) selected_ = std::max(0, selected_ - 1);
        if (pressed & platform::BUTTON_DOWN) selected_ = std::min((int)items_.size() - 1, selected_ + 1);
        for (size_t i = 0; i < focus_.size(); i++) {
                focus_[i] = approach(focus_[i], (int)i == selected_ ? 1.0f : 0.0f, dt);
        }
        if ((pressed & platform::BUTTON_ACCEPT) && selected_ < (int)items_.size() && items_[selected_].enabled) {
                close();
                return selected_;
        }
        return -1;
}

void QuickMenu::draw(Renderer &r, Fonts &fonts) const {
        if (!active_ || items_.empty()) return;
        const float item_h = S(58), gap = S(6), pad = S(22), header = S(52);
        float widest = S(300);
        for (const Item &item : items_) widest = std::max(widest, fonts.body.measure(item.label) + S(150));
        const float w = std::min(S(560), widest);
        const float h = header + (float)items_.size() * (item_h + gap) + pad;
        const float screen_w = theme::canvas_w(), screen_h = theme::canvas_h();
        const float x = screen_w - w - S(56), y = (screen_h - h) / 2;
#if !defined(STREMIO_PS4)
        // Backdrop first, rows after: the last target registered wins, so a row
        // on top of the backdrop is what the pointer hits there.
        mouse_target(MOUSE_BASE, 0, 0, screen_w, screen_h);
#endif
        r.push(screen_w / 2, screen_h / 2, 1.0f, anim_);
        r.rounded_rect(x - 2, y - 2, w + 4, h + 4, theme::radius_box() + 2,
                        mix(theme::BASE_100, theme::PRIMARY, 0.45f).with_alpha(0.85f));
        r.rounded_rect(x, y, w, h, theme::radius_box(), mix(theme::BASE_200, theme::BASE_100, 0.25f).with_alpha(0.97f));
        r.text(fonts.section, "Actions", x + pad, y + S(34), theme::BASE_CONTENT);
        float iy = y + header;
        for (size_t i = 0; i < items_.size(); i++) {
                const Item &item = items_[i];
                const bool focused = (int)i == selected_;
                if (focused) {
                        r.rounded_rect(x + S(10), iy, w - S(20), item_h, theme::radius_field(),
                                        mix(theme::BASE_300, theme::PRIMARY, 0.30f));
                }
                const Color tone = item.enabled ? theme::BASE_CONTENT : theme::BASE_CONTENT_MUTED;
                r.text(fonts.body, item.label, x + pad, iy + S(37), tone);
                if (item.checked) {
                        ui::badge(r, fonts.small, "On", x + w - pad - ui::badge_width(fonts.small, "On"), iy + S(15),
                                        theme::ACCENT, theme::ACCENT_CONTENT);
                }
#if !defined(STREMIO_PS4)
                mouse_target(MOUSE_BASE + 1 + (int)i, x + S(10), iy, w - S(20), item_h);
#endif
                iy += item_h + gap;
        }
        r.pop();
}

#if !defined(STREMIO_PS4)
void QuickMenu::mouse_hover(int target) {
        if (!active_) return;
        const int index = target - MOUSE_BASE - 1;
        if (index >= 0 && index < (int)items_.size()) selected_ = index;
}

bool QuickMenu::mouse_click(int target) {
        if (!active_) return false;
        const int index = target - MOUSE_BASE - 1;
        if (index >= 0 && index < (int)items_.size()) {
                selected_ = index;
                if (items_[(size_t)index].enabled) choose_pending_ = true;
        } else {
                close(); // the backdrop or anything outside the menu dismisses it
        }
        return true;
}
#endif

} // namespace ui
