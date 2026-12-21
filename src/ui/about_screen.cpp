#include "about_screen.h"

#include "../core/diagnostics.h"
#include "../core/failure.h"
#include "../platform/platform.h"
#include "tab_bar.h"
#include "theme.h"

#include <algorithm>

#ifndef APP_VERSION
#define APP_VERSION "dev"
#endif

namespace {
using theme::S;
// Layout is computed for the canvas the app is drawing into (the window's own
// pixel size), not a fixed 1920x1080, so the page fills the window at any size.
#define W (theme::canvas_w())
#define H (theme::canvas_h())
float margin_x() { return tabs::content_left(); }
float view_w() { return tabs::content_right() - margin_x(); }
float content_top() { return S(190); }
float content_bottom() { return tabs::content_bottom() - S(10); }
} // namespace

AboutScreen::AboutScreen(Fonts &fonts, Navigator &nav) : fonts_(fonts), nav_(nav) {
	rows_ = {
#if defined(PRISM_SWITCH)
		{ "Prism for Nintendo Switch", "", true },
		{ "Version", APP_VERSION },
		{ "Package", std::string("prism.nro · homebrew, preview 0.1") },
#else
		{ "Prism for PlayStation 4", "", true },
		{ "Version", APP_VERSION },
		{ "Package", std::string("prism-ps4-") + APP_VERSION + ".pkg · title PRSM00001" },
#endif
		// The date only: a clock in the binary makes two builds of the same
		// sources differ, and then a release checksum proves nothing.
		{ "Build", std::string(__DATE__) },
		{ "Maintainer", "kidseib · github.com/kidseib" },
		{ "Original upstream developer", "Navinas3460 (Catalog Stream, the project Prism grew from)" },
		{ "Contributors", "Navinas3460, kidseib and the contributors listed in the GitHub history" },
		{ "Licence", "GNU General Public License v3.0 (see LICENSE). Original copyright notices are kept." },
		{ "Built with", "", true },
		{ "Stremio", "stremio-core protocol and catalogs (MIT); Prism's own UI and player" },
		{ "SDL2 / OpenGL ES", "window, input and rendering (zlib licence)" },
		{ "FFmpeg 7.1", "decoding, demuxing and scaling (LGPL, static, only the parts used)" },
		{ "HarfBuzz 14.6 / FreeType", "text shaping and rasterisation (MIT / FreeType licence)" },
		{ "libcurl", "HTTP(S) transport (curl licence)" },
		{ "stb", "single-header image helpers (MIT / public domain)" },
		{ "Source and help", "", true },
		{ "GitHub", "github.com/kidseib/Stremio-PS4-ERROR" },
		{ "Diagnostics", "Sanitized snapshot: Settings → This profile → Export sanitized diagnostics. "
			"No tokens, URLs or add-on payloads are written." },
		{ "Failures counted", failure::summary().empty() ? std::string("none this run") : failure::summary() },
	};
}

#if !defined(PRISM_CONSOLE)
void AboutScreen::mouse_hover(int) {}

bool AboutScreen::mouse_click(int) { return false; } // read-only page

void AboutScreen::mouse_wheel(float delta) {
	if (delta == 0) return;
	scroll_ -= delta * S(70);
	scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, (float)rows_.size() * S(84) - (content_bottom() - content_top())));
}
#endif

void AboutScreen::update(double dt, uint32_t pressed) {
	if (pressed & platform::BUTTON_BACK) {
		nav_.pop();
		return;
	}
	if (pressed & platform::BUTTON_DOWN) scroll_ += S(70);
	if (pressed & platform::BUTTON_UP) scroll_ -= S(70);
	if (pressed & platform::BUTTON_OPTIONS) {
		const std::string snapshot = diagnostics::snapshot();
		toast_.show(snapshot.empty() ? "No diagnostics recorded this run" : "Diagnostics recorded; export it from This profile");
	}
	scroll_ = std::clamp(scroll_, 0.0f, std::max(0.0f, (float)rows_.size() * S(84) - (content_bottom() - content_top())));
	toast_.update((float)dt);
}

void AboutScreen::draw(Renderer &r) {
	r.rect(0, 0, W, H, theme::BASE_100);
	r.text(fonts_.page_header, "About & Credits", margin_x(), S(96), theme::BASE_CONTENT);
	r.text(fonts_.small, "Prism is an independent homebrew media center. It is not affiliated with Sony, Plex, Jellyfin, Emby or YouTube.",
			margin_x(), S(132), theme::BASE_CONTENT_MUTED);

	float y = content_top() - scroll_;
	for (const Row &row : rows_) {
		const float h = row.heading ? S(64) : S(84);
		if (y + h > content_top() - S(30) && y < content_bottom()) {
			if (row.heading) {
				r.text(fonts_.section, row.label, margin_x(), y + S(34), theme::PRIMARY);
			} else {
				r.rounded_rect(margin_x(), y + S(6), view_w(), S(70), theme::radius_box(), theme::BASE_200);
				r.text(fonts_.body, row.label, margin_x() + S(24), y + S(34), theme::BASE_CONTENT_MUTED);
				const std::string value = fonts_.small.ellipsize(row.value, view_w() - S(360));
				r.text(fonts_.small, value, margin_x() + S(330), y + S(38), theme::BASE_CONTENT);
			}
		}
		y += h;
	}

	toast_.draw(r, fonts_.body, W / 2, H - S(120));
}
