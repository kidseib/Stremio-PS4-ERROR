// Pick which source plays a merged title: Stremio, or one of the Jellyfin
// connections that hold the same item. Opened only when a card really has more
// than one confident source, so the user always sees where playback will come
// from. Profile restrictions are re-checked when the choice is made.
#pragma once

#include "card.h"
#include "screen.h"

#include <functional>
#include <memory>
#include <string>
#include <vector>

class SourcePickerScreen final : public Screen {
public:
	SourcePickerScreen(Fonts &fonts, Navigator &nav, std::string title, Card card, std::vector<CardSource> sources,
			std::function<void(const CardSource &)> chosen = {});
	void update(double dt, uint32_t pressed) override;
	void on_show() override { playing_ = false; }
	void draw(Renderer &r) override;
#if !defined(PRISM_CONSOLE)
	void mouse_hover(int target) override;
	bool mouse_click(int target) override;
	void mouse_wheel(float delta) override;
#endif

private:
	Fonts &fonts_;
	Navigator &nav_;
	std::string title_;
	Card card_;
	std::vector<CardSource> sources_;
	std::function<void(const CardSource &)> chosen_;
	int selected_ = 0;
	bool playing_ = false; // one negotiation at a time
	std::shared_ptr<int> alive_ = std::make_shared<int>(0);
	std::string status_;
	bool status_error_ = false;
	std::vector<float> focus_;
};
