#include "theme.h"

#include "../platform/platform.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <string>

namespace theme {

namespace {

// Local conversion keeps theme.cpp independent of the GL renderer, so the pure
// palette/policy code can be linked into the unit tests without a window.
Color color(uint32_t hex) {
	return Color{ ((hex >> 16) & 0xFF) / 255.0f, ((hex >> 8) & 0xFF) / 255.0f, (hex & 0xFF) / 255.0f, 1.0f };
}

const char *UI_SCALE_FILE = "ui_scale.txt";
const char *THEME_FILE = "theme.txt";
const char *PROMPT_FILE = "prompt_icons.txt";
Palette g_palette = Palette::Stock;
#if defined(_WIN32)
// A PC starts on the keyboard and mouse set. Pad glyphs are a choice, never a
// side effect of a controller plugged in.
PromptStyle g_prompt_style = PromptStyle::Off;
#else
PromptStyle g_prompt_style = PromptStyle::PlayStation;
#endif
// True while the owner has not saved a choice: the connected pad then picks
// the glyphs. A saved choice always wins.
bool g_prompt_auto = true;

struct Look {
	uint32_t base_100, base_200, base_300, content, muted;
	uint32_t primary, primary_content, secondary, accent, accent_content;
	uint32_t warning, error, glass_edge, highlight;
};

// Each palette is defined in one place, so a new screen cannot accidentally
// pick a colour from only one theme. Contrast is checked by tests/test_theme.cpp.
const Look STOCK = {
	0x05070E, 0x0C1220, 0x18223A, 0xF2F6FF, 0xC3CEE4,
	0x3CC9F2, 0x03121A, 0x8B7BFF, 0x5FE3C0, 0x05070E,
	0xF3C46A, 0xFF7189, 0xBFE9FF, 0xE8F6FF,
};
const Look LIGHT = {
	0xF5F7FB, 0xE8ECF4, 0xD7DEEB, 0x101828, 0x475467,
	0x1D4ED8, 0xFFFFFF, 0x6D4AFF, 0x067A57, 0xFFFFFF,
	0x8A5000, 0xB42318, 0xFFFFFF, 0xFFFFFF,
};
const Look DARK = {
	0x050506, 0x101013, 0x1C1C21, 0xF4F5F7, 0xBCBDC5,
	0xC9CDD6, 0x0A0A0C, 0x8C93A3, 0xE2E6EF, 0x0A0A0C,
	0xE3B45E, 0xF0736A, 0xF2F3F7, 0xFFFFFF,
};
const Look NEBULA = {
	0x0A0514, 0x170B28, 0x281443, 0xF8F0FF, 0xCEB9E9,
	0xD96BFF, 0x1B0624, 0x718BFF, 0xFF7AC8, 0x220614,
	0xFFC46B, 0xFF6B8B, 0xE9C4FF, 0xFFE9FF,
};

const Look &look(Palette palette) {
	switch (palette) {
		case Palette::Light: return LIGHT;
		case Palette::Dark: return DARK;
		case Palette::PurpleNebula: return NEBULA;
		case Palette::Stock: break;
	}
	return STOCK;
}

std::string lower(std::string text) {
	std::transform(text.begin(), text.end(), text.begin(),
			[](unsigned char c) { return (char)std::tolower(c); });
	return text;
}

} // namespace

int palette_count() {
	return 4;
}

const char *palette_name(Palette palette) {
	switch (palette) {
		case Palette::Light: return "Light";
		case Palette::Dark: return "Dark";
		case Palette::PurpleNebula: return "Purple Nebula";
		case Palette::Stock: break;
	}
	return "Stock";
}

Palette palette() {
	return g_palette;
}

void apply(Palette palette) {
	const Look &l = look(palette);
	BASE_100 = color(l.base_100);
	BASE_200 = color(l.base_200);
	BASE_300 = color(l.base_300);
	BASE_CONTENT = color(l.content);
	BASE_CONTENT_MUTED = color(l.muted);
	PRIMARY = color(l.primary);
	PRIMARY_CONTENT = color(l.primary_content);
	SECONDARY = color(l.secondary);
	ACCENT = color(l.accent);
	ACCENT_CONTENT = color(l.accent_content);
	WARNING = color(l.warning);
	ERROR = color(l.error);
	GLASS_EDGE = color(l.glass_edge);
	HIGHLIGHT = color(l.highlight);
	g_palette = palette;
}

bool set_palette(Palette palette) {
	apply(palette);
	return platform::write_file(platform::data_dir() + THEME_FILE,
			std::string(palette_name(palette)) + "\n");
}

void load_palette() {
	std::string text;
	Palette saved = Palette::Stock;
	if (platform::read_file(platform::data_dir() + THEME_FILE, text)) {
		const std::string name = lower(text);
		if (name.find("light") != std::string::npos) saved = Palette::Light;
		else if (name.find("dark") != std::string::npos) saved = Palette::Dark;
		else if (name.find("nebula") != std::string::npos || name.find("purple") != std::string::npos)
			saved = Palette::PurpleNebula;
	}
	apply(saved);
}

int ui_scale_percent() {
	return ui_scale_choice == UI_SCALE_AUTO ? 100 : ui_scale_choice;
}

int ui_scale_chosen() {
	return ui_scale_choice;
}

void set_ui_scale(int percent) {
	if (percent <= UI_SCALE_AUTO) {
		ui_scale_choice = UI_SCALE_AUTO;
		ui_scale_value = BASE_SCALE;
		return;
	}
	const int clamped = std::clamp(percent, UI_SCALE_MIN, UI_SCALE_MAX);
	// Snap down to the step, so a drag that lands between steps still shows a
	// value the slider itself can stand on.
	ui_scale_choice = UI_SCALE_MIN + ((clamped - UI_SCALE_MIN) / UI_SCALE_STEP) * UI_SCALE_STEP;
	ui_scale_value = BASE_SCALE * ui_scale_choice / 100.0f;
}

int load_legacy_ui_scale() {
	std::string text;
	if (!platform::read_file(platform::data_dir() + UI_SCALE_FILE, text)) return -1;
	const int percent = atoi(text.c_str());
	if (percent < UI_SCALE_MIN || percent > UI_SCALE_MAX) return -1;
	return percent;
}

void forget_legacy_ui_scale() {
	platform::remove_file(platform::data_dir() + UI_SCALE_FILE);
}

int prompt_style_count() {
	return 3;
}

const char *prompt_style_name(PromptStyle style) {
	switch (style) {
		case PromptStyle::Off: return "Off";
		case PromptStyle::Xbox: return "Xbox";
		case PromptStyle::PlayStation: return "PlayStation";
	}
	return "PlayStation";
}

const char *prompt_style_label(PromptStyle style) {
	switch (style) {
		case PromptStyle::Off: return "Keyboard and mouse";
		case PromptStyle::Xbox: return "Xbox pad";
		case PromptStyle::PlayStation: return "PlayStation pad";
	}
	return "Keyboard and mouse";
}

PromptStyle prompt_style() {
#if defined(_WIN32)
	// A PC is driven by a keyboard and a mouse. Its key names are the default,
	// and a pad that is connected does not change them: Xbox or PlayStation
	// glyphs appear only when the owner picks them in Settings. This is the
	// 2.0.5 rule, and it is the one place that decides it.
	return g_prompt_auto ? PromptStyle::Off : g_prompt_style;
#else
	// The console: the pad it has picks the glyphs on a first run, and a saved
	// choice always wins. Unchanged from earlier builds.
	if (g_prompt_auto) {
		const platform::PadKind pad = platform::pad_kind();
		if (pad == platform::PAD_PLAYSTATION) return PromptStyle::PlayStation;
		if (pad == platform::PAD_XBOX) return PromptStyle::Xbox;
	}
	return g_prompt_style;
#endif
}

PromptStyle next_prompt_style() {
	switch (prompt_style()) {
		case PromptStyle::Off: return PromptStyle::Xbox;
		case PromptStyle::Xbox: return PromptStyle::PlayStation;
		case PromptStyle::PlayStation: return PromptStyle::Off;
	}
	return PromptStyle::Off;
}

const char *prompt_style_note() {
	switch (prompt_style()) {
		case PromptStyle::Off: return "keyboard and mouse keys (Enter, Esc, arrows)";
		case PromptStyle::Xbox: return "Xbox pad glyphs, chosen in Settings";
		case PromptStyle::PlayStation: return "PlayStation pad glyphs, chosen in Settings";
	}
	return "keyboard and mouse keys";
}

bool set_prompt_style(PromptStyle style) {
	g_prompt_auto = false;
	g_prompt_style = style;
	return platform::write_file(platform::data_dir() + PROMPT_FILE, std::string(prompt_style_name(style)) + "\n");
}

void load_prompt_style() {
	// Missing or unreadable: use the platform default, not whatever the last
	// run happened to leave in memory. On Windows that default is the keyboard
	// set; the console lets the connected pad choose.
#if defined(_WIN32)
	g_prompt_style = PromptStyle::Off; // keyboard and mouse first on a PC
#else
	g_prompt_style = PromptStyle::PlayStation;
#endif
	g_prompt_auto = true;
	std::string text;
	if (!platform::read_file(platform::data_dir() + PROMPT_FILE, text)) return;
	const std::string name = lower(text);
	if (name.find("off") != std::string::npos) g_prompt_style = PromptStyle::Off;
	else if (name.find("xbox") != std::string::npos) g_prompt_style = PromptStyle::Xbox;
	else if (name.find("playstation") != std::string::npos || name.find("ps") != std::string::npos)
		g_prompt_style = PromptStyle::PlayStation;
	else return; // unreadable content: still automatic
	g_prompt_auto = false;
}

} // namespace theme
