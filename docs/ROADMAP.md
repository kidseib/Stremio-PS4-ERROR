# Roadmap

Plans for Stremio PS4 after the first release, roughly in priority order.
Nothing here is promised.

## Current milestone

- **1.8.2 (preview):** one shared media resolver on every screen, legacy
  custom-ID recovery with strict title/type/year matching and resume transfer,
  unified Search "Best matches" and Library Continue, sanitized per-attempt
  diagnostics, and Settings → About & Credits. Not hardware-verified; see the
  release notes checklist.
- **1.8.3 (preview):** provider-neutral Play Best (a saved native position
  outranks a non-Recommended add-on stream; Recommended still wins; ambiguous
  matches still ask).
- **1.8.4 (preview):** native playback routing fixed and demonstrated; resolution
  both ways with persisted confirmed mappings; per-profile Watch later/Favorites
  for every provider; NoTorrent name misclassification fixed.
- **1.8.5 (preview):** Home rebuilt into Prism categories across providers,
  matching and merging confident duplicates; access policy is the only
  inclusion gate; focused-tile motion.
- **1.8.6 (preview):** all Details actions show focus; every permitted library on
  Home through bounded progressive pages; Display & Screensaver with six animated
  modes, persisted defaults, focus-preserving wake and no playback interruption.
- **1.8.7 (preview):** no artificial catalogue caps through per-library paging and
  View all; provider-neutral Discover and complete merged Search; one source list
  and shared Play Best; per-profile service/age/unrated/library policy with PIN;
  provider artwork and Preview in the screensaver.
- **1.8.8/1.8.9 (preview, hotfix):** PS4 black-picture playback fix. The unified Home
  artwork cache is now byte-bounded (96 MB, 640 px wide), the player releases
  all artwork textures before allocating its frame and suspends artwork uploads
  for the whole session, and texture allocations/upload probes check and log GL
  errors. Desktop H.264 (native Jellyfin and Stremio) and HEVC playback shown;
  1.8.9 adds an epoch guard for artwork requests that outlive a player session;
  console confirmation still required.
- **1.8.10/1.8.11 (preview, hotfix):** playback failure recovery. 1.8.10 adds
  an 8-second no-frame watchdog, error-time diagnostics export and AvPlayer
  video-track reporting; 1.8.11 drives it from a presented-frame count and
  requires clock progress, so a picture that freezes after its first frame is
  caught too. 1.8.12 counts only verified texture uploads and records numeric
  codec evidence in the export. 1.8.13 keeps the fired state across a pause and
  rate-limits repeated upload-failure logs. Console confirmation still required.
- **1.8.14 (preview):** dedicated Stremio hub beside connected services;
  provider-neutral Discover entry tiles and a non-empty blocked-profile page;
  one shared All sources action from service details; Jellyfin search cursors
  with Load more, so results are no longer capped at 60. Console playback
  confirmation and rendered visual checks remain pending.
- **1.8.15 (preview):** cached Home/Discover/Search/Library/View All screens
  rebuild when a profile's access policy changes; the hub shortcut follows
  Stremio visibility, and hub catalog rows apply the age filter. Console
  confirmation and rendered checks still pending. Superseded by 1.8.16.
- **1.8.16 (preview):** cached-row enforcement for Home collections and
  Library; Search carries native certifications and skips blocked services
  before merging. Superseded by 1.8.17, which adds the missing library check.
- **1.8.17 (preview):** server search now enforces library ids on first page,
  Load more and cached rows; the Jellyfin request asks for `OfficialRating`;
  HIDDEN Stremio remains searchable; Home keeps permitted native rows under
  an allowlist; Library checks local Stremio ratings. **Published** as
  `ps4-1.8.17-preview.1` from `b89ee73`, run 47335392085, 40,304,640 bytes,
  SHA256 `44df33af…f318`; console confirmation and rendered checks still
  pending.
- **Next in 1.8:** aggregate native-library content inside Discover (not only
  entry tiles), Stremio add-on search paging where an add-on exposes `skip`,
  native collection synchronisation, a season picker, and completing the
  still-unstarted connectivity and download work. Plex/Emby are not scheduled
  here. NoTorrent still needs a console diagnostics export.

## Release 1.0

- **Hardware check of the rename:** the app tile shows the new icon and name,
  and an existing session in `/data/stremio_tv/` moves to
  `/data/stremio_ps4/`, so users stay signed in after updating.
- **Tag v1.0.0.** CI builds the package and attaches it to the GitHub
  release.
- **Test builds from this repo:** `./build.sh ps4 --test N` with a separate
  title and content ID, so test packages install next to the release one. It
  replaces the older development copy that test builds still come from.

## Features

### Up next

When an episode ends, show a "Next episode in 10 s" card with Play and Cancel,
then start the next episode. `MetaItem::next_video` already finds it, and
the player already moves the library item to it after the credits. The new
parts are the card and finding the next episode's streams again, preferring
the same add-on and quality.

### Discover tab

Stremio's catalogue browser: pick a type, a catalogue and its filters (genre,
year, ...), then page through a poster grid. Home only shows the first items
of each catalogue, so most titles can only be reached by searching today.
`Catalog` already parses which extras a catalogue supports (`genre`, `skip`,
...); the genre options themselves still need parsing.

### Subtitle settings

Size, a timing offset for out-of-sync subtitles (± 0.25 s steps from the
player menu), and a background behind the text. These are remembered like
the subtitle language.

### Remove from Continue watching

Stremio's "dismiss" action for titles the user has stopped watching: reset
the item's progress and push it to the library, as stremio-core's
`RewindLibraryItem` does.

## Polish

### Image cache on disk

Keep downloaded artwork (shrunk, as already done for textures) in the data
folder, so Home and Library show posters instantly on launch instead of
downloading them every time.

### Details page extras

Rating, genres, runtime and cast, from fields add-ons already return in
their meta responses.

## Torrent engine

Torrents play through the built-in engine (docs/ARCHITECTURE.md#torrents).
What would make it reach more peers:

- **µTP (BEP 29):** many peers prefer it, and some routers only let it
  through. Today the engine speaks TCP only.
- **Protocol encryption (MSE/PE),** for peers and networks that require it.
- **IPv6** peers, trackers and DHT.
- **Remember good peers** per torrent for the next play, to start faster in
  small swarms.
