// A controller-first text field: the on-screen keyboard used to enter a
// Jellyfin server address, user name and password at TV distance.
//
// Cross types, Circle deletes a character (the app's existing cancel
// meaning), Done submits, and Circle on an empty field cancels the whole
// entry and returns to the previous screen. Passwords are drawn as dots.
#pragma once

#include "screen.h"

#include <functional>
#include <string>
#include <vector>

class TextEntryScreen : public Screen {
public:
	using Done = std::function<void(bool accepted, const std::string &text)>;
	TextEntryScreen(Fonts &fonts, Navigator &nav, std::string title, std::string prompt, std::string initial,
			bool password, Done done);
	void update(double dt, uint32_t pressed) override;
	void draw(Renderer &r) override;

private:
	struct Key {
		std::string label, text;
		int col = 0, row = 0, span = 1;
		float focus = 0;
	};
	void build_keys();
	int key_at(int col, int row) const;
	void press(const Key &key);
	void cancel();
	void submit();

	Fonts &fonts_;
	Navigator &nav_;
	std::string title_, prompt_, text_;
	bool password_ = false;
	Done done_;
	std::vector<Key> keys_;
	int key_ = 0;
	float cursor_time_ = 0;
};
