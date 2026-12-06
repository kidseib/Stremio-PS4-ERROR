// Provider-neutral identity and capabilities.
//
// Jellyfin, Emby and Plex are the implemented server providers, but the app's
// navigation already treats a provider as data, not as a special case: a
// stable connection id, the provider's own account id, and a capability set.
//
// Nothing in this header changes how a provider is stored: no new file format,
// no rewrite of the connection store.
#pragma once

#include "connection_store.h"

#include <string>

namespace providers {

// What a provider can do for this app. A provider that cannot report progress
// simply lacks the bit, and the player will not try.
//
// Emby shares Jellyfin's API shape and is routed through the same client.
// Plex has its own JSON adapter mapped onto the shared item/source shapes.
// YouTube uses its own InnerTube client and is searched from the Search tab;
// it is not a stored connection, so it is not in the connection store.
enum Capability : unsigned {
	CAP_BROWSE = 1u << 0,   // libraries, items, artwork, pagination
	CAP_PLAY = 1u << 1,     // a directly playable source
	CAP_PROGRESS = 1u << 2, // watch position can be read and written
	CAP_UNIFIED = 1u << 3,  // safe to include in a merged library (1.8)
	CAP_SEARCH = 1u << 4,   // the provider can search its own catalogue
};

inline unsigned capabilities(Kind kind) {
	switch (kind) {
		case Kind::JELLYFIN:
		case Kind::EMBY:
		case Kind::PLEX:
			return CAP_BROWSE | CAP_PLAY | CAP_PROGRESS | CAP_UNIFIED | CAP_SEARCH;
		case Kind::STREMIO:
			return CAP_BROWSE | CAP_PLAY | CAP_PROGRESS | CAP_SEARCH;
		case Kind::YOUTUBE:
			return 0; // pipeline slot: no client in this build
	}
	return 0;
}

inline bool supports(const Connection &connection, Capability capability) {
	if (!connection.enabled) return false;
	if (!implemented(connection.kind)) return false;
	return (capabilities(connection.kind) & capability) != 0;
}

// A provider's own identity for one account: what a unified row will key on.
// Kept explicit so an id is never guessed from a display label.
struct Identity {
	Kind kind = Kind::JELLYFIN;
	std::string connection_id; // Prism's stable id for this server
	std::string account_id;    // provider's user id (Jellyfin User.Id)
};

inline Identity identity_of(const Connection &connection) {
	return Identity{ connection.kind, connection.id, connection.user_id };
}

} // namespace providers
