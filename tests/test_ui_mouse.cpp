// Mouse hit testing and direct typing: the two paths that are testable
// without a window. The registry is what the main loop queries before it calls
// a screen's hover/click handlers; text helpers are the exact code the
// Windows search field and text-entry screen use.
#include "../src/ui/components.h"
#include "../src/ui/hit_map.h"
#include "../src/ui/mouse_targets.h"
#include "../src/ui/screen.h"
#include "../src/ui/text_input.h"

#include "test.h"

#include <string>
#include <vector>

namespace {

class FocusScreen : public Screen {
public:
	void update(double, uint32_t) override {}
	void draw(Renderer &) override {}
#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override { focus = target; }
	bool mouse_click(int target) override {
		focus = target;
		return true;
	}
#endif
	int focus = -1;
};

} // namespace

TEST(mouse_hit_test_is_topmost_and_drives_hover_focus) {
	ui::MouseTargets targets;
	targets.begin();
	targets.add(7, 10, 10, 100, 40);
	targets.add(8, 50, 20, 100, 40); // overlaps 7; drawn later, so topmost
	CHECK_EQ(targets.hit(15, 15), 7);
	CHECK_EQ(targets.hit(60, 25), 8);
	CHECK_EQ(targets.hit(5, 5), -1);
	CHECK_EQ(targets.hit(200, 200), -1);

	// The main loop's handoff: hit the previous frame, then hover that target.
	FocusScreen screen;
	const int hit = targets.hit(60, 25);
	CHECK(hit >= 0);
	if (hit >= 0) screen.mouse_hover(hit);
	CHECK_EQ(screen.focus, 8);

	// A new frame starts empty; stale targets must not win a click.
	targets.begin();
	CHECK_EQ(targets.hit(60, 25), -1);
}

TEST(mouse_back_edge_covers_only_the_empty_strip) {
	ui::MouseTargets targets;
	targets.begin();
	targets.add(ui::MOUSE_BACK, 0, 0, 110, 1080);
	targets.add(7, 110, 300, 400, 60); // first content column starts at the edge
	CHECK_EQ(targets.hit(50, 500), ui::MOUSE_BACK);
	CHECK_EQ(targets.hit(5, 20), ui::MOUSE_BACK);
	CHECK_EQ(targets.hit(120, 320), 7); // content still wins at its own edge
}

TEST(text_insert_replaces_selection_and_backspace_deletes_it) {
	std::string text = "hello";
	size_t caret = 5, anchor = 2; // select "llo"
	ui::text_insert(text, caret, anchor, "p");
	CHECK_EQ(text, std::string("hep"));
	CHECK_EQ(caret, (size_t)3);
	CHECK_EQ(anchor, (size_t)3);

	// A selection that points backwards works the same way.
	text = "hello";
	caret = 2;
	anchor = 5;
	ui::text_insert(text, caret, anchor, "XY");
	CHECK_EQ(text, std::string("heXY"));
	CHECK_EQ(caret, (size_t)4);
	CHECK_EQ(anchor, (size_t)4);

	text = "hello";
	caret = 5;
	anchor = 2;
	ui::text_backspace_at(text, caret, anchor);
	CHECK_EQ(text, std::string("he"));
	CHECK_EQ(caret, (size_t)2);
	CHECK_EQ(anchor, (size_t)2);

	// Backspace without a selection deletes one whole UTF-8 character.
	text = "caf\xC3\xA9";
	caret = anchor = text.size();
	ui::text_backspace_at(text, caret, anchor);
	CHECK_EQ(text, std::string("caf"));
}

TEST(mouse_typing_appends_and_deletes_whole_utf8_characters) {
	std::string text;
	ui::text_append(text, "abc");
	CHECK_EQ(text, std::string("abc"));
	ui::text_append(text, "\xC3\xA9"); // é, two bytes
	CHECK_EQ(text, std::string("abc\xC3\xA9"));
	ui::text_backspace(text);
	CHECK_EQ(text, std::string("abc"));
	ui::text_append(text, "\xE4\xB8\xAD"); // 中, three bytes
	ui::text_backspace(text);
	CHECK_EQ(text, std::string("abc"));

	// A full byte limit must not split a multi-byte character.
	std::string full(199, 'a');
	ui::text_append(full, "\xC3\xA9");
	CHECK_EQ(full.size(), (size_t)199);
	ui::text_append(full, "b");
	CHECK_EQ(full.size(), (size_t)200);
	ui::text_append(full, "c");
	CHECK_EQ(full.size(), (size_t)200);

	ui::text_backspace(full);
	CHECK_EQ(full.size(), (size_t)199);
}

// --- the side rail, the tab rows and the filter chips ---------------------------
//
// The rail and the chip rows are laid out from the window and the interface
// scale. These tests ask the same functions the app draws with (hit_map.h)
// where a click lands, at the window sizes and scales the owner uses, so a row
// or a chip that has moved, grown past the window or stopped answering is
// visible without eyes on screen.

namespace {

struct Window {
	float w, h;
};

const Window WINDOWS[] = {
	{ 900, 560 },   // the smallest window the owner uses
	{ 1280, 720 },
	{ 3840, 2160 },
};
const int SCALES[] = { 75, 200 };

void use_window(const Window &win, int scale) {
	theme::set_canvas(win.w, win.h);
	theme::set_ui_scale(scale);
}

// The rail's row grid, with `break_at` the first service row (tab_bar.cpp
// counts it from the live list).
ui::RailGrid rail_grid(int break_at) {
	ui::RailGrid g;
	g.top = ui::rail_items_top();
	g.pitch = ui::rail_item_pitch();
	g.h = ui::rail_item_h();
	g.break_gap = ui::rail_break_gap();
	g.offset = 0;
	g.break_at = break_at;
	return g;
}

} // namespace

TEST(rail_rows_each_answer_for_themselves_at_real_sizes) {
	for (const Window &win : WINDOWS) {
		for (int scale : SCALES) {
			use_window(win, scale);
			const ui::RailGrid g = rail_grid(4);
			const int fit = ui::rail_capacity(g.top, ui::rail_limit(), g.pitch);
			// A rail with no row on it could not be used at all.
			CHECK(fit >= 1);
			for (int i = 0; i < fit; i++) {
				const float y = ui::rail_row_y(g, i);
				// The row stays above the profile card at the foot of the rail,
				// so no row is drawn through that card.
				CHECK(y >= g.top - 0.5f);
				CHECK(y + g.h <= ui::rail_profile_top() + 0.5f);
				// Its own middle answers for it, and so does the small gap under
				// it, which belongs to it rather than to nothing.
				CHECK_EQ(ui::rail_row_at(g, y + g.h * 0.5f, 0, fit), i);
				CHECK_EQ(ui::rail_row_at(g, y + g.h + theme::S(2), 0, fit), i);
			}
			// Below the last visible row there is no control, so a click there
			// does nothing instead of opening a row that is scrolled away.
			CHECK_EQ(ui::rail_row_at(g, ui::rail_profile_top() + theme::S(4), 0, fit), -1);
		}
	}
}

TEST(rail_fits_the_window_at_75_and_200_percent) {
	for (const Window &win : WINDOWS) {
		for (int scale : SCALES) {
			use_window(win, scale);
			// The rail keeps a fifth of the window at most, and the page keeps
			// room beside it: a click target off the window cannot be clicked.
			CHECK(ui::rail_w() > 0);
			CHECK(ui::rail_w() < win.w * 0.4f);
			const float left = ui::rail_w() + theme::S(58);
			const float right = win.w - theme::S(52);
			CHECK(right - left >= theme::S(240));
			const ui::RailGrid g = rail_grid(4);
			const int fit = ui::rail_capacity(g.top, ui::rail_limit(), g.pitch);
			const float last = ui::rail_row_y(g, fit - 1) + g.h;
			CHECK(last <= ui::rail_profile_top() + 0.5f);
			CHECK(last <= win.h);
		}
	}
}

TEST(rail_hit_ids_decode_to_the_row_they_name) {
	for (int i = 0; i < 12; i++) {
		CHECK_EQ(ui::rail_id(i), ui::MOUSE_RAIL_BASE + i);
		CHECK_EQ(ui::rail_index_of(ui::rail_id(i)), i);
	}
	// The profile card is the row after the last one, and the decoder refuses
	// anything past a full rail, so two rail targets never share an index.
	CHECK_EQ(ui::rail_index_of(ui::rail_id(12)), 12);
	CHECK_EQ(ui::rail_index_of(ui::rail_id(ui::MOUSE_RAIL_MAX)), -1);
	CHECK_EQ(ui::rail_index_of(ui::MOUSE_RAIL_BASE - 1), -1);
}

TEST(chip_rows_each_answer_for_themselves_at_real_sizes) {
	for (const Window &win : WINDOWS) {
		for (int scale : SCALES) {
			use_window(win, scale);
			const float left = ui::rail_w() + theme::S(58);
			const float right = win.w - theme::S(52);
			const float top = theme::S(240);
			const float h = theme::S(44);
			// Four chips of different widths: a tab row or a filter row this
			// wide fits the content column at every size and scale below.
			std::vector<float> widths, lefts(4, 0.0f);
			for (int i = 0; i < 4; i++) widths.push_back(theme::S(90) + theme::S(8) * i);
			ui::MouseTargets targets;
			ui::place_chips(targets, nullptr, widths.data(), 4, left, top, h, theme::S(10), right, lefts.data(),
					nullptr);
			CHECK_EQ(lefts[0], left);
			for (int i = 0; i < 4; i++) {
				// No chip runs past the page on either side.
				CHECK(lefts[i] >= left - 0.5f);
				CHECK(lefts[i] + widths[i] <= right + 0.5f);
				// Its own middle answers for it; a point above or below the row
				// answers for nothing.
				CHECK_EQ(ui::chip_at(lefts[i] + widths[i] * 0.5f, top + h * 0.5f, lefts.data(), widths.data(), 4,
							 top, h), i);
				CHECK_EQ(ui::chip_at(lefts[i] + widths[i] * 0.5f, top - theme::S(2), lefts.data(), widths.data(), 4,
							 top, h), -1);
				CHECK_EQ(ui::chip_at(lefts[i] + widths[i] * 0.5f, top + h + theme::S(2), lefts.data(), widths.data(),
							 4, top, h), -1);
			}
			// The gap between two chips belongs to neither, so one click can
			// never change two filters.
			const float gap = lefts[1] - (lefts[0] + widths[0]);
			if (gap > theme::S(4)) {
				CHECK_EQ(ui::chip_at(lefts[0] + widths[0] + gap * 0.5f, top + h * 0.5f, lefts.data(), widths.data(), 4,
							 top, h), -1);
			}
			// The active chip is the same box on a second click, which is what
			// lets a screen treat "already active" as a no-op.
			CHECK_EQ(ui::chip_at(lefts[3] + widths[3] * 0.5f, top + h * 0.5f, lefts.data(), widths.data(), 4, top, h),
					3);
		}
	}
}

TEST(the_rail_and_the_chip_rows_do_not_overlap) {
	for (const Window &win : WINDOWS) {
		for (int scale : SCALES) {
			use_window(win, scale);
			// A click on the rail must never be taken by a chip, and the other
			// way round: the two columns are apart at every size.
			const float rail_right = ui::rail_w();
			const float content_left = ui::rail_w() + theme::S(58);
			CHECK(rail_right < content_left);
			const float widths[1] = { theme::S(150) };
			const float lefts[1] = { content_left };
			CHECK_EQ(ui::chip_at(rail_right * 0.5f, theme::S(240) + theme::S(10), lefts, widths, 1, theme::S(240),
						 theme::S(44)), -1);
		}
	}
}
