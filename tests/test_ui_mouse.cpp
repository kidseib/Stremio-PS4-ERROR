// Mouse hit testing and direct typing: the two paths that are testable
// without a window. The registry is what the main loop queries before it calls
// a screen's hover/click handlers; text helpers are the exact code the
// Windows search field and text-entry screen use.
#include "../src/ui/mouse_targets.h"
#include "../src/ui/screen.h"
#include "../src/ui/text_input.h"

#include "test.h"

#include <string>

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
