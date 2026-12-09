#include "components.h"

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

float cap_width(Font &font, const std::string &key) {
	return std::max(cap_height(font), font.measure(key) + font.size() * 0.8f);
}

bool face_prompt(Prompt prompt) {
	return prompt == Prompt::Accept || prompt == Prompt::Back || prompt == Prompt::Backspace ||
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
	return cap_height(font);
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

// A round face button: a filled Xbox circle with its letter, or a dark
// PlayStation circle with the coloured shape. The brand colours are fixed and
// do not follow the palette, exactly like the buttons on the controller.
float draw_face_cap(Renderer &r, Font &font, Prompt prompt, float x, float baseline) {
	const float h = cap_height(font);
	const float y = baseline - font.size() * 0.36f - h / 2;
	const float cy = y + h / 2;
	const bool xbox = theme::prompt_style() == theme::PromptStyle::Xbox;
	const char *glyph = "";
	Color bg = rgb(0x1A2233), fg = theme::BASE_CONTENT;
	if (xbox) {
		switch (prompt) {
			case Prompt::Accept: glyph = "A"; bg = rgb(0x107C10); fg = rgb(0xFFFFFF); break;
			case Prompt::Back:
			case Prompt::Backspace: glyph = "B"; bg = rgb(0xD13438); fg = rgb(0xFFFFFF); break;
			case Prompt::Triangle: glyph = "Y"; bg = rgb(0xFFB900); fg = rgb(0x1A1A1A); break;
			case Prompt::Square: glyph = "X"; bg = rgb(0x0078D7); fg = rgb(0xFFFFFF); break;
			default: break;
		}
	} else {
		switch (prompt) {
			case Prompt::Accept: glyph = "\xC3\x97"; fg = rgb(0x4F8BFF); break;
			case Prompt::Back:
			case Prompt::Backspace: glyph = "\xE2\x97\x8B"; fg = rgb(0xFF5A6E); break;
			case Prompt::Triangle: glyph = "\xE2\x96\xB3"; fg = rgb(0x4FD37A); break;
			case Prompt::Square: glyph = "\xE2\x96\xA1"; fg = rgb(0xFF7AC8); break;
			default: break;
		}
	}
	r.rounded_rect(x, y, h, h, h / 2, bg);
	r.text(font, glyph, x + (h - font.measure(glyph)) / 2, centred_baseline(font, cy), fg);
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

float hints_width(Font &font, const std::vector<Hint> &list) {
	float w = 0;
	for (const Hint &h : list) {
		w += prompt_width(font, h.prompt) + font.size() * 0.5f + font.measure(h.label) + hint_gap(font);
	}
	return list.empty() ? 0 : w - hint_gap(font);
}

void hints(Renderer &r, Font &font, const std::vector<Hint> &list, float x, float baseline) {
	for (const Hint &h : list) {
		x += kbd(r, font, h.prompt, x, baseline) + font.size() * 0.5f;
		x += r.text(font, h.label, x, baseline, theme::BASE_CONTENT_MUTED) + hint_gap(font);
	}
}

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

} // namespace ui
