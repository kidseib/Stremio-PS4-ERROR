// Board preferences for the development demo profiles.
//
// The demo session exists so the desktop build can show a real Home without an
// account. Before this helper, every demo profile shared the owner's manifest
// order because switch_profile returned early in demo mode; a screenshot could
// not tell a working profile switch from a broken one. These weights are pure
// data so the ordering, hiding and rename rules are unit-testable, and the
// rendered harness can compare Home across an A > B > A switch.
#pragma once

#include "json.h"

#include <string>

namespace profile_board {

// True for a demo roster id that has its own Board preferences.
inline bool demo_profile(const std::string &profile_id) {
	return profile_id == "demo-owner" || profile_id == "demo-alex" || profile_id == "demo-kids";
}

// `catalogs` is the manifest catalog count for the demo add-on. Weight ids are
// one-based, a negative id hides that catalog, and an array carries a custom
// row name (the same format the real account's premiumPrefs use).
//
//   demo-owner  manifest order, nothing hidden, no renames.
//   demo-alex   reverse order, catalog 1 hidden, last catalog renamed.
//   demo-kids   only catalog 1 visible, every other catalog hidden.
inline Json demo_weights(size_t catalogs, const std::string &profile_id) {
	Json weights = Json::array();
	if (catalogs == 0) return weights;
	if (profile_id == "demo-alex") {
		for (size_t i = catalogs; i > 0; --i) {
			if (i == 1) {
				weights.push(Json(-(int)i)); // hidden
			} else if (i == catalogs) {
				weights.push(Json::Array{ Json((int)i), Json(std::string("Alex Picks")) });
			} else {
				weights.push(Json((int)i));
			}
		}
		return weights;
	}
	if (profile_id == "demo-kids") {
		weights.push(Json(1));
		for (size_t i = 2; i <= catalogs; ++i) weights.push(Json(-(int)i));
		return weights;
	}
	for (size_t i = 1; i <= catalogs; ++i) weights.push(Json((int)i));
	return weights;
}

} // namespace profile_board
