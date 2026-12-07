// Shared UI types: fonts and the screen interface.
#pragma once

#include "../render/font.h"
#include "../render/renderer.h"
#include "theme.h"
#include "screensaver.h"

#include <cstdint>
#include <memory>

struct Fonts {
	Font page_header; // bold
	Font section;     // semibold
	Font card_title;  // medium
	Font body;        // regular
	Font small;       // regular (controller hints, details)
	Font subtitle;    // semibold, large (video subtitles)

	// Sizes for the current UI scale (subtitles keep theirs).
	void resize() {
		page_header.set_size(theme::size_page_header());
		section.set_size(theme::size_section_header());
		card_title.set_size(theme::size_card_title());
		body.set_size(theme::size_body());
		small.set_size(theme::size_small());
	}
};

class Screen {
public:
	virtual ~Screen() = default;
	// `pressed` = platform::Button flags pressed this frame (with auto-repeat).
	virtual void update(double dt, uint32_t pressed) = 0;
	virtual void draw(Renderer &r) = 0;
	// Called when this screen becomes the top of the stack again (a pushed
	// player or details page closed). Screens use it to refresh provider state
	// that changed while they were covered.
	virtual void on_show() {}
	virtual screensaver::Activity saver_activity() const { return screensaver::Activity::Browse; }
	// True for screens where holding Circle/B means "keep deleting": the input
	// layer then auto-repeats BUTTON_BACK. Off everywhere else, so a held Back
	// can never pop several screens in a row.
	virtual bool wants_back_repeat() const { return false; }
};

// Screen stack: Home -> Details -> Player. Changes are applied after the
// current frame, so a screen may pop itself from its own update().
class Navigator {
public:
	virtual ~Navigator() = default;
	virtual void push(std::unique_ptr<Screen> screen) = 0;
	virtual void pop() = 0;
	// Replace a completed player and its directly underlying title Details.
	// Other underlying screens remain intact; this bounds autoplay stack depth.
	virtual void replace_player_with_details(std::unique_ptr<Screen> screen) = 0;
	// Replaces the bottom screen (switching tabs) and drops everything above.
	virtual void replace_root(std::unique_ptr<Screen> screen) = 0;
};
