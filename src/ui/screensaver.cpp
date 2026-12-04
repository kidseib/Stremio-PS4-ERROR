#include "screensaver.h"

#include "../core/json.h"
#include "../core/stremio.h"
#include "../net/images.h"
#include "../platform/platform.h"
#include "../render/font.h"
#include "../render/renderer.h"
#include "screen.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace screensaver {
namespace {

std::string path() { return platform::data_dir() + "/screensaver.json"; }

float speed_factor(const Settings &s) {
	if (s.speed <= 0) return 0.5f;
	if (s.speed >= 2) return 1.7f;
	return 1.0f;
}

void overlay_dark(Renderer &r, const Settings &s, float extra) {
	const float alpha = std::clamp(1.0f - s.brightness / 100.0f + extra, 0.0f, 1.0f);
	if (alpha > 0.001f) r.rect(0, 0, 1920, 1080, theme::BASE_100.with_alpha(alpha));
}

void poster_at(Renderer &r, const std::string &url, float x, float y, float w, float h) {
	if (url.empty()) return;
	const Texture &t = images::get(url, {});
	if (t.valid()) r.image_cover(t, x, y, w, h, 0.92f);
}

} // namespace

Settings load() {
	Settings settings;
	std::string text;
	if (!platform::read_file(path(), text)) return settings;
	const Json root = Json::parse(text);
	if (!root.is_object()) return settings;
	const int mode = (int)root["mode"].as_int((int)settings.mode);
	settings.mode = (Mode)std::clamp(mode, 0, mode_count() - 1);
	const int timeout = (int)root["timeout_minutes"].as_int(settings.timeout_minutes);
	settings.timeout_minutes = timeout == 5 || timeout == 10 || timeout == 15 || timeout == 30 ? timeout : 10;
	settings.brightness = (int)std::clamp((int)root["brightness"].as_int(settings.brightness), 10, 60);
	settings.speed = (int)std::clamp((int)root["speed"].as_int(settings.speed), 0, 2);
	settings.clock = root["clock"].as_bool(settings.clock);
	settings.on_pause = root["on_pause"].as_bool(settings.on_pause);
	settings.dim = std::clamp((float)root["dim"].as_number(settings.dim), 0.3f, 0.95f);
	return settings;
}

bool save(const Settings &settings) {
	Json root = Json::object();
	root.set("version", 1);
	root.set("mode", (int)settings.mode);
	root.set("timeout_minutes", settings.timeout_minutes);
	root.set("brightness", settings.brightness);
	root.set("speed", settings.speed);
	root.set("clock", settings.clock);
	root.set("on_pause", settings.on_pause);
	root.set("dim", (double)settings.dim);
	return platform::write_file(path(), root.dump());
}

std::string clock_label() {
	const std::time_t now = std::time(nullptr);
	std::tm local{};
#if defined(_WIN32)
	if (localtime_s(&local, &now) != 0) return std::string();
#else
	if (!localtime_r(&now, &local)) return std::string();
#endif
	char text[16] = {};
	snprintf(text, sizeof(text), "%02d:%02d", local.tm_hour, local.tm_min);
	return text;
}

const std::vector<std::string> &posters() {
	static std::vector<std::string> list;
	static bool built = false;
	if (built) return list;
	built = true;
	Stremio &s = stremio();
	if (!s.logged_in()) return list;
	// A bounded, permitted set: the library's own posters, at most 16.
	size_t seen = 0;
	for (const LibraryItem *item : s.library("", Stremio::LibrarySort::LAST_WATCHED)) {
		const std::vector<std::string> images = item->poster_images();
		if (images.empty()) continue;
		list.push_back(images.front());
		if (++seen == 16) break;
	}
	return list;
}

void draw(Renderer &r, Fonts &fonts, const Settings &settings, double elapsed, float fade) {
	if (settings.mode == Mode::Disabled) return;
	Mode mode = settings.mode;
	if (mode == Mode::Shuffle) {
		const int cycle = (int)(elapsed / 20.0);
		const Mode rotation[3] = { Mode::PosterDrift, Mode::Cinema, Mode::Minimal };
		mode = rotation[((cycle % 3) + 3) % 3];
	}
	const std::vector<std::string> &art = posters();
	const float speed = speed_factor(settings);
	r.push(0, 0, 1.0f, fade);
	switch (mode) {
		case Mode::PosterDrift: {
			r.rect(0, 0, 1920, 1080, theme::BASE_100);
			if (art.empty()) {
				const float t = (float)elapsed * speed;
				for (int i = 0; i < 3; i++) {
					const float x = std::fmod(320.0f * i + t * (26.0f + 9.0f * i), 2300.0f) - 200.0f;
					const float y = 240.0f + 120.0f * i + std::sin(t * 0.35f + i) * 60.0f;
					r.rounded_rect(x, y, 300, 450, theme::radius_field(), theme::BASE_300.with_alpha(0.5f));
				}
			} else {
				for (size_t i = 0; i < art.size(); i++) {
					const float fi = (float)i;
					const float drift = (float)elapsed * speed * (10.0f + 4.0f * (fi - 0.5f * (float)art.size()));
					const float x = std::fmod(fi * 280.0f + drift, 2300.0f) - 220.0f;
					const float y = 180.0f + std::fmod(fi * 157.0f, 600.0f) + std::sin((float)elapsed * 0.25f * speed + fi) * 34.0f;
					poster_at(r, art[i], x, y, 300, 450);
				}
			}
			overlay_dark(r, settings, 0.0f);
			break;
		}
		case Mode::Cinema: {
			r.rect(0, 0, 1920, 1080, theme::BASE_100);
			if (art.empty()) {
				r.rounded_rect(0, 0, 1920, 1080, 0, theme::BASE_200);
			} else {
				const double slot = 14.0 / std::max(0.2f, speed);
				const size_t current = (size_t)(elapsed / slot) % art.size();
				const size_t next = (current + 1) % art.size();
				const float mix_t = (float)(std::fmod(elapsed, slot) / slot);
				const float pan = std::sin((float)elapsed * 0.08f * speed) * 30.0f;
				poster_at(r, art[current], -40.0f + pan, -40.0f, 2000, 1160);
				if (mix_t > 0.72f) {
					const float a = (mix_t - 0.72f) / 0.28f;
					r.push(0, 0, 1.0f, a);
					poster_at(r, art[next], -40.0f - pan, -40.0f, 2000, 1160);
					r.pop();
				}
			}
			overlay_dark(r, settings, 0.0f);
			break;
		}
		case Mode::Minimal: {
			r.rect(0, 0, 1920, 1080, theme::BASE_100);
			overlay_dark(r, settings, 0.0f);
			if (settings.clock) {
				const std::string time = clock_label();
				if (!time.empty()) {
					const float w = fonts.page_header.measure(time);
					r.text(fonts.page_header, time, (1920 - w) / 2, 540 + fonts.page_header.size() * 0.36f,
							theme::BASE_CONTENT.with_alpha(0.86f));
				}
			}
			break;
		}
		case Mode::Dim: {
			r.rect(0, 0, 1920, 1080, theme::BASE_100.with_alpha(std::clamp(settings.dim + (1.0f - settings.brightness / 100.0f) * 0.2f, 0.0f, 0.98f)));
			break;
		}
		case Mode::Black: {
			r.rect(0, 0, 1920, 1080, theme::BASE_100);
			break;
		}
		default: break;
	}
	r.pop();
}

} // namespace screensaver
