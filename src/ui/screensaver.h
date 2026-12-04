// Cinematic screensavers (1.8.6).
//
// Only permitted, already-known artwork is used: posters from the signed-in
// Stremio library, fetched through the ordinary image cache. There is no trailer,
// no audio and no background request of its own, and nothing is stored beyond
// the small cache the app already keeps. Rendering is a handful of cached
// quads plus one clock, so it stays cheap on the console.
#pragma once

#include <string>
#include <vector>

struct Fonts;
class Renderer;

namespace screensaver {

enum class Mode { PosterDrift, Cinema, Minimal, Shuffle, Dim, Black, Disabled };

struct Settings {
	Mode mode = Mode::Shuffle; // Prism's default
	int timeout_minutes = 10;
	int brightness = 25; // percent of full black overlay's inverse
	int speed = 1;       // 0 slow, 1 normal, 2 fast
	bool clock = true;
	bool on_pause = true; // also start while a video is paused
	float dim = 0.75f;    // Dim mode's overlay
};

inline const char *mode_name(Mode mode) {
	switch (mode) {
		case Mode::PosterDrift: return "Poster Drift";
		case Mode::Cinema: return "Cinema";
		case Mode::Minimal: return "Minimal";
		case Mode::Shuffle: return "Shuffle";
		case Mode::Dim: return "Simple dimming";
		case Mode::Black: return "Black screen";
		case Mode::Disabled: return "Disabled";
	}
	return "Shuffle";
}
inline int mode_count() { return 7; }
Settings load();
bool save(const Settings &settings);

// Wall-clock label for the clock ("21:04"); empty when unavailable.
std::string clock_label();

// Cached permitted posters, at most 16. Built once and reused.
const std::vector<std::string> &posters();

// Draws the overlay at `elapsed` seconds since activation. `fade` is 0..1.
void draw(Renderer &r, Fonts &fonts, const Settings &settings, double elapsed, float fade);

} // namespace screensaver
