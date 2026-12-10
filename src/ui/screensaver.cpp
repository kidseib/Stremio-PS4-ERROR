#include "screensaver.h"

#include "../core/json.h"
#include "../core/access_policy.h"
#include "../core/profile_controls.h"
#include "../core/stremio.h"
#include "../providers/provider_client.h"
#include "../providers/connection_store.h"
#include "../providers/jellyfin.h"
#include "../providers/provider.h"
#include "../core/unified.h"
#include "../net/artwork.h"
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
	if (alpha > 0.001f) r.rect(0, 0, theme::canvas_w(), theme::canvas_h(), rgb(0x000000, alpha));
}

void poster_at(Renderer &r, const Art &art, float x, float y, float w, float h) {
	if (art.url.empty()) return;
	const Texture &t = images::get(art.url, art.headers);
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

std::vector<Art> &posters_mutable() {
	static std::vector<Art> list;
	return list;
}

const std::vector<Art> &posters() {
	std::vector<Art> &list = posters_mutable();
	static bool built = false, asked_providers = false;
	static std::string pool_profile;
	static int pool_gen = 0;
	const profile_controls::Settings &live = profile_controls::current();
	std::string profile = access_policy::fingerprint(live);
	for (const auto &c : providers::store().all()) {
		if (unified::included(c, live)) profile += "|" + c.id + "|" + c.user_id;
	}
	if (pool_profile != profile) { // a profile switch or policy edit must not leak artwork
		pool_profile = profile;
		++pool_gen; // provider answers from the old policy are discarded
		list.clear();
		built = false;
		asked_providers = false;
	}
	if (built) return list;
	built = true;
	const profile_controls::Settings policy = profile_controls::current();
	Stremio &s = stremio();
	// A bounded, permitted set: at most 16, and a blocked service contributes
	// nothing, so blocked artwork can never appear in the screensaver.
	if (s.logged_in() && access_policy::stremio_allowed(policy)) {
		for (const LibraryItem *item : s.library("", Stremio::LibrarySort::LAST_WATCHED)) {
			if (!access_policy::rating_allowed(policy, access_policy::effective_certification(item->id, item->certification))) continue;
			const std::vector<std::string> images = artwork::chain(item->id, item->type, item->name,
					item->poster_images(), item->landscape_images(), item->logo_images());
			if (images.empty()) continue;
			list.push_back({ images.front(), {} });
			// Leave room for every provider's artwork: the Stremio library alone
			// could otherwise fill the bounded pool and the other sources would
			// never be represented.
			if (list.size() == 10) break;
		}
	}
	if (list.size() < 16 && !asked_providers) {
		asked_providers = true;
		const int gen = pool_gen;
		for (const providers::Connection &connection : providers::store().all()) {
			if (!providers::supports(connection, providers::CAP_BROWSE) || !unified::included(connection, policy))
				continue;
			provider_client::fetch_latest(connection, "", 8,
					[connection, policy, gen](bool ok, std::vector<jellyfin::Item> &items, const std::string &) {
						if (!ok || gen != pool_gen) return; // policy changed while loading
						std::vector<Art> &pool = posters_mutable();
						for (const jellyfin::Item &item : items) {
							if (!access_policy::library_id_allowed(policy, connection.id, item.library_id)) continue;
							if (item.image_tag.empty()) continue;
							if (!access_policy::rating_allowed(policy, item.official_rating)) continue;
							if (pool.size() >= 16) break;
							pool.push_back({ provider_client::artwork_url(connection, item.id, item.image_tag, 720,
															 false, connection.id),
									provider_client::auth_headers(connection) });
						}
					});
		}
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
	static const std::vector<Art> empty;
	const std::vector<Art> &all = mode == Mode::PosterDrift || mode == Mode::Cinema ? posters() : empty;
	// A slide exists only once its picture is ready. A URL that fails (a dead
	// poster) is skipped instead of leaving an empty frame; with nothing ready
	// the mode's own placeholder shapes are drawn.
	std::vector<Art> ready;
	ready.reserve(all.size());
	for (const Art &art : all) {
		if (images::get(art.url, art.headers).valid()) ready.push_back(art);
	}
	const std::vector<Art> &art = ready;
	const float speed = speed_factor(settings);
	r.push(0, 0, 1.0f, fade);
	switch (mode) {
		case Mode::PosterDrift: {
			r.rect(0, 0, theme::canvas_w(), theme::canvas_h(), theme::BASE_100);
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
			r.rect(0, 0, theme::canvas_w(), theme::canvas_h(), theme::BASE_100);
			if (art.empty()) {
				r.rounded_rect(0, 0, theme::canvas_w(), theme::canvas_h(), 0, theme::BASE_200);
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
			r.rect(0, 0, theme::canvas_w(), theme::canvas_h(), theme::BASE_100);
			overlay_dark(r, settings, 0.0f);
			if (settings.clock) {
				const std::string time = clock_label();
				if (!time.empty()) {
					const float w = fonts.page_header.measure(time);
					r.text(fonts.page_header, time, (theme::canvas_w() - w) / 2, theme::canvas_h() / 2 + fonts.page_header.size() * 0.36f,
							theme::BASE_CONTENT.with_alpha(0.86f));
				}
			}
			break;
		}
		case Mode::Dim: {
			r.rect(0, 0, theme::canvas_w(), theme::canvas_h(), rgb(0x000000, std::clamp(settings.dim + (1.0f - settings.brightness / 100.0f) * 0.2f, 0.0f, 0.98f)));
			break;
		}
		case Mode::Black: {
			r.rect(0, 0, theme::canvas_w(), theme::canvas_h(), rgb(0x000000));
			break;
		}
		default: break;
	}
	r.pop();
}

namespace {
bool g_preview = false;
} // namespace

void request_preview() { g_preview = true; }
bool take_preview() {
	const bool wanted = g_preview;
	g_preview = false;
	return wanted;
}

} // namespace screensaver
