// The shared text field: one widget for every place the app takes typed text.
// These checks cover what a PC user does with it (paste a full server address,
// select, copy, cut, word motion, backspace and Delete) and the two rules that
// must never slip: a password stays masked and a paste lands once.
#include "../src/ui/text_field.h"

#include "test.h"

#include <string>

namespace {

// A predictable metric: ten pixels per byte, so positions are easy to check.
ui::TextField make_field(const std::string &text, bool password = false) {
	ui::TextField field;
	field.set_measure([](const std::string &s) { return (float)s.size() * 10.0f; });
	field.set_password(password);
	field.set_text(text);
	return field;
}

} // namespace

TEST(text_field_pastes_a_server_address_once) {
	ui::TextField field = make_field("");
	// Exactly what the clipboard holds after copying a URL from a browser.
	const std::string clip = "https://jelly.girsociety.com/";
	CHECK(field.insert(clip));
	CHECK_EQ(field.text(), clip);
	CHECK_EQ(field.caret(), clip.size());
	// One insert call = one paste. A second key event would append the text again.
	const ui::TextResult again = field.handle(ui::TextKey::Paste, false, "");
	CHECK(!again.changed);
	CHECK_EQ(field.text(), clip);
}

TEST(text_field_paste_replaces_the_selection) {
	ui::TextField field = make_field("https://old/");
	field.select_all();
	const ui::TextResult result = field.handle(ui::TextKey::Paste, false, "https://jelly.girsociety.com/");
	CHECK(result.changed);
	CHECK_EQ(field.text(), std::string("https://jelly.girsociety.com/"));
	CHECK(!field.has_selection());
}

TEST(text_field_paste_is_one_line) {
	ui::TextField field = make_field("");
	// A trailing newline from a text editor must not become part of the value.
	field.handle(ui::TextKey::Paste, false, "https://media.example/jellyfin\r\n");
	CHECK_EQ(field.text(), std::string("https://media.example/jellyfin"));
}

TEST(text_field_password_stays_masked_and_keeps_its_value) {
	ui::TextField field = make_field("", true);
	field.insert("hunter2");
	// Six characters, six dots.
	CHECK_EQ(field.shown(), std::string("\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2\xE2\x80\xA2"));
	CHECK_EQ(field.text(), std::string("hunter2"));
	field.select_all();
	const ui::TextResult copy = field.handle(ui::TextKey::Copy, false);
	CHECK(!copy.copied); // never leaves the field
	CHECK(copy.clipboard.empty());
	const ui::TextResult cut = field.handle(ui::TextKey::Cut, false);
	CHECK(!cut.copied);
	CHECK_EQ(field.text(), std::string("hunter2"));
	// A paste still lands, once, at the caret.
	field.deselect();
	field.handle(ui::TextKey::Paste, false, "newpass");
	CHECK_EQ(field.text(), std::string("hunter2newpass"));
	field.handle(ui::TextKey::Paste, false, ""); // an empty clipboard changes nothing
	CHECK_EQ(field.text(), std::string("hunter2newpass"));
	// Revealing shows the real value but does not unlock copying.
	field.set_masked(false);
	CHECK_EQ(field.shown(), field.text());
	CHECK(field.password());
}

TEST(text_field_select_copy_cut) {
	ui::TextField field = make_field("jelly.girsociety.com");
	field.select_all();
	CHECK(field.has_selection());
	const ui::TextResult copy = field.handle(ui::TextKey::Copy, false);
	CHECK(copy.copied);
	CHECK_EQ(copy.clipboard, std::string("jelly.girsociety.com"));
	CHECK_EQ(field.text(), std::string("jelly.girsociety.com")); // copy keeps it
	const ui::TextResult cut = field.handle(ui::TextKey::Cut, false);
	CHECK(cut.copied);
	CHECK(cut.changed);
	CHECK_EQ(field.text(), std::string(""));
	CHECK_EQ(field.caret(), (size_t)0);
}

TEST(text_field_backspace_and_delete) {
	ui::TextField field = make_field("ab");
	field.set_caret(1);
	field.handle(ui::TextKey::Backspace, false);
	CHECK_EQ(field.text(), std::string("b"));
	CHECK_EQ(field.caret(), (size_t)0);
	field.handle(ui::TextKey::Backspace, false); // at the start: nothing happens
	CHECK_EQ(field.text(), std::string("b"));
	field.handle(ui::TextKey::Delete, false);
	CHECK_EQ(field.text(), std::string(""));
	// Delete removes a selection without moving the caret first.
	field = make_field("abcdef");
	field.move_to(1, false);
	field.move_to(4, true);
	field.handle(ui::TextKey::Delete, false);
	CHECK_EQ(field.text(), std::string("aef"));
}

TEST(text_field_home_end_and_word_motion) {
	ui::TextField field = make_field("https://jelly.girsociety.com/x");
	field.move_to(0, false);
	field.handle(ui::TextKey::End, false);
	CHECK_EQ(field.caret(), field.text().size());
	field.handle(ui::TextKey::Home, false);
	CHECK_EQ(field.caret(), (size_t)0);
	// Ctrl+Right steps past a whole URL part at a time.
	field.handle(ui::TextKey::WordRight, false);
	CHECK_EQ(field.text().substr(0, field.caret()), std::string("https"));
	field.handle(ui::TextKey::WordRight, false);
	CHECK_EQ(field.text().substr(0, field.caret()), std::string("https://jelly"));
	field.handle(ui::TextKey::WordLeft, false);
	CHECK_EQ(field.text().substr(0, field.caret()), std::string("https://"));
}

TEST(text_field_shift_arrows_extend_the_selection) {
	ui::TextField field = make_field("abcdef");
	field.move_to(2, false);
	field.handle(ui::TextKey::Right, true);
	field.handle(ui::TextKey::Right, true);
	CHECK_EQ(field.selection(), std::string("cd"));
	// A plain arrow collapses to the selection's edge, as on Windows.
	field.handle(ui::TextKey::Left, false);
	CHECK(!field.has_selection());
	CHECK_EQ(field.caret(), (size_t)2);
	// Backspace deletes a selection in one press.
	field.move_to(4, true);
	CHECK_EQ(field.selection(), std::string("cd"));
	field.handle(ui::TextKey::Backspace, false);
	CHECK_EQ(field.text(), std::string("abef"));
}

TEST(text_field_click_positions_the_caret) {
	ui::TextField field = make_field("https://x");
	CHECK_EQ(field.caret_at(0.0f), (size_t)0);
	CHECK_EQ(field.caret_at(4.0f), (size_t)0);  // before the middle of 'h'
	CHECK_EQ(field.caret_at(6.0f), (size_t)1);  // past it
	CHECK_EQ(field.caret_at(29.0f), (size_t)3);
	CHECK_EQ(field.caret_at(500.0f), field.text().size());
}

TEST(text_field_double_click_selects_a_word) {
	ui::TextField field = make_field("https://jelly.girsociety.com/");
	field.select_word(9); // inside "jelly"
	CHECK_EQ(field.selection(), std::string("jelly"));
	field.select_word(15); // inside "girsociety"
	CHECK_EQ(field.selection(), std::string("girsociety"));
	field.select_word(3); // inside "https"
	CHECK_EQ(field.selection(), std::string("https"));
}

TEST(text_field_max_length_keeps_whole_characters) {
	ui::TextField field = make_field("");
	field.set_max_bytes(8);
	CHECK(field.insert("abcdef"));
	CHECK(!field.insert("ghijkl")); // no room
	CHECK_EQ(field.text(), std::string("abcdef"));
	// A 3-byte character that would be cut in half is not added at all.
	field.set_text("");
	field.set_max_bytes(5);
	field.insert("ab");
	CHECK(!field.insert("\xE2\x82\xAC\xE2\x82\xAC")); // two euro signs: 6 bytes
	CHECK_EQ(field.text(), std::string("ab"));
}
