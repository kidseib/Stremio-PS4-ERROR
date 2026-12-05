
# Prism Alpha 1.2.2 (ps4-alpha-1.2.2), unified collections and playback fixes

[Download prism-ps4-alpha-1.2.2.pkg](https://github.com/kidseib/Stremio-PS4-ERROR/releases/download/ps4-alpha-1.2.2/prism-ps4-alpha-1.2.2.pkg)
(SHA256 `aff84130a69f8e5ab0ce0c9b325e38d08ad41bd0d55aec70ec6b1c71c717f07a`).

Alpha 1.2.2 makes Prism a single media center rather than a Stremio client with
server screens attached. A title is the same title wherever it is met: Home,
Discover, Search, Library, Watch Later, Favorites, catalog grids and Details all
show one merged entry with every compatible source.

## Universal actions

- Triangle opens the same action menu on Home, Search, Library, catalog grids
  and the Discover title view: Play Best, Watch Later, Favorites, Library,
  Remove from Continue Watching, Mark Watched/Unwatched, View Details and View
  All Sources.
- Each action reports its current state, and changes appear immediately across
  screens. Collections persist per Prism profile, independent of any provider
  account, and survive provider removal.
- Details gains Library and Mark watched alongside Play Best, Sources, Watch
  later and Favorite.
- Mark watched is mirrored to Stremio's library flag and Jellyfin's
  `PlayedItems` endpoint where those APIs support it. Prism's own record is
  kept when a service has no equivalent.
- Removing a saved title never deletes media from a server.

## Independent library

- Library now opens when Stremio is signed out or blocked. Watch later,
  Favorites and the new Library chip still work, and server browsing is
  unaffected.
- Prism collections use one per-profile store with separate Watch later,
  Favorites, Library, Watched and hidden-from-Continue-Watching lists.

## Playback

- A finished episode continues to the next one from its best available source,
  carrying series, season and episode context through the player.
- Unsupported audio codecs (for example DTS) are refused before playback
  instead of producing a silent film.
- The correct episode is opened from merged show cards, including when the card
  came from a server.
- Jellyfin playback still rejects AV1 and unsupported audio, and reports a
  clear reason when no compatible copy exists.

## Tests

Desktop host, not a console:

- 217 unit checks, 0 failed; `ctest` 2/2 passed.
- New regression coverage: Library, Watched and hidden-progress collections are
  independent, survive reload and stay isolated per profile.
- No PS4 hardware run. The owner performs console testing.

## Remaining limitations

- Server-side HLS transcoding is not implemented. Prism chooses direct play or
  a compatible remux/alternative source; it does not feed an HLS playlist to the
  byte-range reader. AV1-only titles therefore still cannot play.
- The action menu is not yet on every secondary screen (for example the source
  picker); the card surfaces above are covered.
- Real Jellyfin servers, mid-stream network recovery and long playback
  transitions remain unverified on hardware.
- No new providers, paid dependencies or hosting were added.
