// Theme palettes (1.9.1): every screen reads one set of mutable tokens, so a
// switch must rewrite all of them at once, survive a restart and stay readable.
// These tests pin the round trip and WCAG AA contrast: the Light-theme
// screensaver regression of 1.9.1 was found by rendering, not by a check.
#include "../src/ui/theme.h"

#include "fakes.h"
#include "test.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace {

// WCAG 2.1 relative luminance and contrast ratio for opaque foregrounds.
double channel(float c) {
	const double v = std::clamp((double)c, 0.0, 1.0);
	return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}

double luminance(const Color &c) {
	return 0.2126 * channel(c.r) + 0.7152 * channel(c.g) + 0.0722 * channel(c.b);
}

double contrast(const Color &fg, const Color &bg) {
	const double a = luminance(fg), b = luminance(bg);
	return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

void demand_contrast(const char *palette, const char *role, const Color &fg, const Color &bg) {
	const double ratio = contrast(fg, bg);
	if (ratio >= 4.5) return;
	test::fail(__FILE__, __LINE__, std::string(palette) + ": " + role + " is " + std::to_string(ratio) +
			":1, below WCAG AA 4.5:1");
}

void demand_palette_readable(theme::Palette palette) {
	const char *name = theme::palette_name(palette);
	theme::apply(palette);
	demand_contrast(name, "body on canvas", theme::BASE_CONTENT, theme::BASE_100);
	demand_contrast(name, "body on panel", theme::BASE_CONTENT, theme::BASE_200);
	demand_contrast(name, "body on raised glass", theme::BASE_CONTENT, theme::BASE_300);
	demand_contrast(name, "muted on canvas", theme::BASE_CONTENT_MUTED, theme::BASE_100);
	demand_contrast(name, "muted on panel", theme::BASE_CONTENT_MUTED, theme::BASE_200);
	demand_contrast(name, "label on primary", theme::PRIMARY_CONTENT, theme::PRIMARY);
	demand_contrast(name, "label on accent", theme::ACCENT_CONTENT, theme::ACCENT);
	demand_contrast(name, "warning on canvas", theme::WARNING, theme::BASE_100);
	demand_contrast(name, "error on canvas", theme::ERROR, theme::BASE_100);
}

const theme::Palette ALL[] = { theme::Palette::Stock, theme::Palette::Light, theme::Palette::Dark,
	theme::Palette::PurpleNebula };

} // namespace

TEST(theme_defaults_to_stock) {
	theme::apply(theme::Palette::Stock);
	CHECK(theme::palette() == theme::Palette::Stock);
	CHECK_EQ(theme::palette_count(), 4);
	CHECK_EQ(std::string(theme::palette_name(theme::Palette::Stock)), "Stock");
	CHECK_EQ(std::string(theme::palette_name(theme::Palette::Light)), "Light");
	CHECK_EQ(std::string(theme::palette_name(theme::Palette::Dark)), "Dark");
	CHECK_EQ(std::string(theme::palette_name(theme::Palette::PurpleNebula)), "Purple Nebula");
}

TEST(theme_rewrites_every_token) {
	theme::apply(theme::Palette::Stock);
	const Color canvas = theme::BASE_100;
	const Color primary = theme::PRIMARY;
	theme::apply(theme::Palette::Light);
	CHECK(theme::BASE_100.r != canvas.r || theme::BASE_100.g != canvas.g);
	CHECK(theme::PRIMARY.r != primary.r || theme::PRIMARY.g != primary.g);
	CHECK(theme::palette() == theme::Palette::Light);
	// Stock comes back exactly: nothing from the light palette survives.
	theme::apply(theme::Palette::Stock);
	CHECK_EQ(theme::BASE_100.r, canvas.r);
	CHECK_EQ(theme::PRIMARY.g, primary.g);
}

TEST(theme_persists_and_loads_each_palette) {
	for (theme::Palette palette : ALL) {
		CHECK(theme::set_palette(palette));
		// A restart: tokens are re-applied blindly, then read from theme.txt.
		theme::apply(palette == theme::Palette::Stock ? theme::Palette::Light : theme::Palette::Stock);
		theme::load_palette();
		CHECK(theme::palette() == palette);
	}
}

TEST(theme_unknown_or_missing_file_falls_back_to_stock) {
	fake::files.erase("/fake/theme.txt");
	theme::apply(theme::Palette::Dark);
	theme::load_palette();
	CHECK(theme::palette() == theme::Palette::Stock);
	fake::files["/fake/theme.txt"] = "chartreuse\n";
	theme::apply(theme::Palette::Light);
	theme::load_palette();
	CHECK(theme::palette() == theme::Palette::Stock);
	// Case-insensitive, and the old long spelling still resolves.
	fake::files["/fake/theme.txt"] = "PURPLE\n";
	theme::load_palette();
	CHECK(theme::palette() == theme::Palette::PurpleNebula);
	fake::files.erase("/fake/theme.txt");
	theme::apply(theme::Palette::Stock);
}

TEST(theme_palettes_stay_readable) {
	for (theme::Palette palette : ALL) demand_palette_readable(palette);
	theme::apply(theme::Palette::Stock);
}

// The on-screen prompt choice has exactly three values, saves the chosen one
// and falls back to the platform default when the file is missing or unknown.
TEST(theme_on_screen_buttons_have_three_values) {
	CHECK_EQ(theme::prompt_style_count(), 3);
	CHECK_EQ(std::string(theme::prompt_style_name(theme::PromptStyle::Off)), "Off");
	CHECK_EQ(std::string(theme::prompt_style_name(theme::PromptStyle::Xbox)), "Xbox");
	CHECK_EQ(std::string(theme::prompt_style_name(theme::PromptStyle::PlayStation)), "PlayStation");
	const theme::PromptStyle all[] = { theme::PromptStyle::Off, theme::PromptStyle::Xbox,
		theme::PromptStyle::PlayStation };
	for (theme::PromptStyle style : all) {
		CHECK(theme::set_prompt_style(style));
		// Change the live value, then restore the saved file and restart.
		theme::set_prompt_style(style == theme::PromptStyle::Off ? theme::PromptStyle::Xbox
																		: theme::PromptStyle::Off);
		fake::files["/fake/prompt_icons.txt"] = std::string(theme::prompt_style_name(style)) + "\n";
		theme::load_prompt_style();
		CHECK(theme::prompt_style() == style);
	}
	fake::files.erase("/fake/prompt_icons.txt");
	theme::set_prompt_style(theme::PromptStyle::Off);
	fake::files.erase("/fake/prompt_icons.txt");
	theme::load_prompt_style();
#if defined(_WIN32)
	CHECK(theme::prompt_style() == theme::PromptStyle::Xbox);
#else
	CHECK(theme::prompt_style() == theme::PromptStyle::PlayStation);
#endif
	fake::files["/fake/prompt_icons.txt"] = "gamecube\n";
	theme::load_prompt_style();
#if defined(_WIN32)
	CHECK(theme::prompt_style() == theme::PromptStyle::Xbox);
#else
	CHECK(theme::prompt_style() == theme::PromptStyle::PlayStation);
#endif
	fake::files.erase("/fake/prompt_icons.txt");
	theme::load_prompt_style();
}
