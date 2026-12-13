// Theme palettes (1.9.1): every screen reads one set of mutable tokens, so a
// switch must rewrite all of them at once, survive a restart and stay readable.
// These tests pin the round trip and WCAG AA contrast: the Light-theme
// screensaver regression of 1.9.1 was found by rendering, not by a check.
#include "../src/ui/theme.h"
#include "../src/ui/tab_bar.h"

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
	// 2.0.5: the words the Settings row shows.
	CHECK_EQ(std::string(theme::prompt_style_label(theme::PromptStyle::Off)), "Keyboard and mouse");
	CHECK_EQ(std::string(theme::prompt_style_label(theme::PromptStyle::Xbox)), "Xbox pad");
	CHECK_EQ(std::string(theme::prompt_style_label(theme::PromptStyle::PlayStation)), "PlayStation pad");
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
	// 2.0.5: a PC with no saved choice draws the keyboard and mouse set.
	CHECK(theme::prompt_style() == theme::PromptStyle::Off);
#else
	CHECK(theme::prompt_style() == theme::PromptStyle::PlayStation);
#endif
	fake::files["/fake/prompt_icons.txt"] = "gamecube\n";
	theme::load_prompt_style();
#if defined(_WIN32)
	CHECK(theme::prompt_style() == theme::PromptStyle::Off);
#else
	CHECK(theme::prompt_style() == theme::PromptStyle::PlayStation);
#endif
	fake::files.erase("/fake/prompt_icons.txt");
	theme::load_prompt_style();
	// The Settings row walks keyboard -> Xbox -> PlayStation -> keyboard.
	theme::set_prompt_style(theme::PromptStyle::Off);
	CHECK(theme::next_prompt_style() == theme::PromptStyle::Xbox);
	theme::set_prompt_style(theme::PromptStyle::Xbox);
	CHECK(theme::next_prompt_style() == theme::PromptStyle::PlayStation);
	theme::set_prompt_style(theme::PromptStyle::PlayStation);
	CHECK(theme::next_prompt_style() == theme::PromptStyle::Off);
}

// 1.9.13: the Interface scale slider. Auto is the old behaviour; the range is
// 75..200 in steps of 5, and the ends really draw at different sizes.
TEST(theme_interface_scale_covers_the_whole_range) {
	theme::set_ui_scale(theme::UI_SCALE_AUTO);
	// Auto is what earlier builds did: 100%, the base sizes.
	CHECK_EQ(theme::ui_scale_percent(), 100);
	CHECK_EQ(theme::ui_scale_chosen(), theme::UI_SCALE_AUTO);
	CHECK(theme::ui_scale_value == theme::BASE_SCALE);
	// 27 slider positions: Auto, then 75, 80 ... 200.
	CHECK_EQ(theme::UI_SCALE_POSITIONS, 27);
	CHECK_EQ(theme::ui_scale_at_position(0), theme::UI_SCALE_AUTO);
	CHECK_EQ(theme::ui_scale_at_position(1), 75);
	CHECK_EQ(theme::ui_scale_at_position(2), 80);
	CHECK_EQ(theme::ui_scale_at_position(theme::UI_SCALE_POSITIONS - 1), 200);
	CHECK_EQ(theme::ui_scale_position(theme::UI_SCALE_AUTO), 0);
	CHECK_EQ(theme::ui_scale_position(75), 1);
	CHECK_EQ(theme::ui_scale_position(200), theme::UI_SCALE_POSITIONS - 1);
	// A drag between steps lands on the step below, never on a stray percent.
	CHECK_EQ(theme::ui_scale_position(122), theme::ui_scale_position(120));
	// The ends of the range are two different sizes, applied at once.
	theme::set_ui_scale(200);
	const float at_200 = theme::S(100);
	CHECK_EQ(theme::ui_scale_percent(), 200);
	theme::set_ui_scale(75);
	const float at_75 = theme::S(100);
	CHECK_EQ(theme::ui_scale_percent(), 75);
	CHECK(at_200 > at_75 * 2.6f);
	// Out-of-range values clamp; Auto restores the base sizes exactly.
	theme::set_ui_scale(900);
	CHECK_EQ(theme::ui_scale_percent(), 200);
	theme::set_ui_scale(10);
	CHECK_EQ(theme::ui_scale_percent(), 75);
	theme::set_ui_scale(theme::UI_SCALE_AUTO);
	CHECK(theme::ui_scale_value == theme::BASE_SCALE);
}

// 1.9.14: no page may assume a 1920-wide canvas. The owner reported that a
// large scale in fullscreen broke some menus, so every page now lays itself out
// from the window and the scale. These are the worst cases: the smallest window
// at both ends of the slider, and 4K at both ends.
namespace {
struct LayoutCase {
	int w, h, scale;
};
const LayoutCase LAYOUT_CASES[] = {
	{ 900, 560, 75 }, { 900, 560, 200 },
	{ 1280, 720, 75 }, { 1280, 720, 200 },
	{ 2560, 1440, 75 }, { 2560, 1440, 200 },
	{ 3840, 2160, 75 }, { 3840, 2160, 200 },
};
// The content column the tab screens use, from the inline rail width. The
// animated rail_width() is not linked into the test binary, so the formula is
// written here exactly as tab_bar.h has it.
float content_left() { return tabs::rail_w() + theme::S(58); }
float content_right() { return theme::canvas_w() - theme::S(52); }
} // namespace

// A page laid out at 200% in a short window keeps every element inside the
// window: the rail, the content column, and whole cards that follow the scale.
TEST(layout_keeps_every_page_inside_the_window) {
	for (const LayoutCase &c : LAYOUT_CASES) {
		theme::set_canvas((float)c.w, (float)c.h);
		theme::set_ui_scale(c.scale);
		const std::string at = std::to_string(c.w) + "x" + std::to_string(c.h) + " at " +
				std::to_string(c.scale) + "%";
		// The rail grows with the scale but leaves the page most of the window.
		CHECK(tabs::rail_w() > 0);
		CHECK(tabs::rail_w() <= c.w * 0.23f);
		CHECK(content_left() > tabs::rail_w());
		CHECK(content_left() < content_right());
		CHECK(content_right() <= (float)c.w);
		// The content column is wide enough for a settings row and its value.
		CHECK(content_right() - content_left() >= theme::S(240));
		// Cards: whole, never narrower than the scale asks for, never past the
		// right edge, and centred in the area.
		const float area = content_right() - content_left();
		const theme::Grid g = theme::grid(area, theme::S(150), theme::S(28), theme::S(420));
		CHECK(g.columns >= 1);
		CHECK(g.card_w > 0);
		if (g.columns > 1) CHECK(g.card_w >= theme::S(150) - 0.5f);
		CHECK(g.used <= area + 0.5f);
		CHECK(content_left() + g.used <= content_right() + 0.5f);
		// A card's caption is never wider than the card, so it cannot run over
		// the next one or past the edge.
		CHECK(g.card_w <= area);
		// The grid really follows the scale: 200% gives bigger cards than 75%.
		if (c.scale == 200) {
			theme::set_ui_scale(75);
			const theme::Grid small = theme::grid(area, theme::S(150), theme::S(28), theme::S(420));
			CHECK(g.card_w > small.card_w);
			theme::set_ui_scale(200);
		}
	}
	theme::set_ui_scale(theme::UI_SCALE_AUTO);
	theme::set_canvas(1920.0f, 1080.0f);
}

// The one global file of older builds is read once and then removed, so it
// cannot override the profile's own choice after an upgrade.
TEST(theme_legacy_scale_file_is_read_once) {
	fake::files.erase("/fake/ui_scale.txt");
	CHECK_EQ(theme::load_legacy_ui_scale(), -1);
	fake::files["/fake/ui_scale.txt"] = "130\n";
	CHECK_EQ(theme::load_legacy_ui_scale(), 130);
	fake::files["/fake/ui_scale.txt"] = "1.0\n"; // a 1.6-era record is not a percent
	CHECK_EQ(theme::load_legacy_ui_scale(), -1);
	fake::files["/fake/ui_scale.txt"] = "130\n";
	theme::forget_legacy_ui_scale();
	CHECK_EQ(theme::load_legacy_ui_scale(), -1);
}
