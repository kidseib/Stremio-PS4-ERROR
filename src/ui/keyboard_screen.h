// A controller-first text field: the on-screen keyboard used for Jellyfin
// server addresses, user names and passwords at TV distance, and anywhere else
// the app asks for text.
//
// 1.6.1 rebuild: a conventional QWERTY layout with a number row, a symbol
// page, real caret editing (not append-only), a shift key and a password
// reveal, so typing an address or a password feels like a keyboard rather than
// a grid of characters.
//
// Controls
//   Cross      type the focused key
//   Circle     backspace (hold to repeat; never leaves the screen)
//   Triangle   space
//   Square     shift (lower case / upper case)
//   L1 / R1    move the text caret
//   Options    submit (the Done key does the same)
//   Cancel key leaves without submitting; Circle on an empty field does
//   nothing, so Back can never throw away typed text by accident.
//
// Passwords are drawn as dots unless the reveal key is on; the Done callback
// always receives the real text.
#pragma once

#include "screen.h"

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

class TextEntryScreen : public Screen {
public:
	using Done = std::function<void(bool accepted, const std::string &text)>;
	TextEntryScreen(Fonts &fonts, Navigator &nav, std::string title, std::string prompt, std::string initial,
			bool password, Done done, bool submit_on_back = false);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;

	// Circle is backspace here, so the caller may auto-repeat it while this
	// screen is on top. It never asks the navigator to pop.
	bool wants_back_repeat() const override { return !submit_on_back_; }
	bool wants_text_input() const override { return true; }
#if !defined(STREMIO_PS4)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
#endif

private:
	enum class Action { Insert, Space, Backspace, Clear, Shift, Mode, Reveal, Done, Cancel };

	struct Key {
		std::string label, text;
		int col = 0, row = 0, span = 1;
		Action action = Action::Insert;
		float focus = 0;
	};

	void build_keys();
	int key_at(int col, int row) const;
	void move_focus(int dx, int dy);
	void press(const Key &key);
	void insert_text(const std::string &text);
	void backspace();
	void move_caret(int delta);
	void set_mode(int mode);
	void cancel();
	void submit();
	// The field contents as drawn (dots for a hidden password).
	std::string shown_text() const;
	// The slice of shown_text() that fits the field around the caret. These are
	// non-const because Font::measure() fills the glyph cache.
	std::string visible_text(size_t &start);
	std::string caret_prefix(size_t start);

	Fonts &fonts_;
	Navigator &nav_;
	std::string title_, prompt_, text_;
	bool password_ = false;
	Done done_;
	bool submit_on_back_;
	std::vector<Key> keys_;
	int key_ = 0;
	int mode_ = 0; // 0 = letters (with number row), 1 = symbols
	bool shift_ = false;
	bool reveal_ = false;
	size_t caret_ = 0;
	float cursor_time_ = 0;
};
