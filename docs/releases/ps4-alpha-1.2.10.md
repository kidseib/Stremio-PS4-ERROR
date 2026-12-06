# Prism Alpha 1.2.10 (ps4-alpha-1.2.10), one media centre

[Download prism-ps4-alpha-1.2.10.pkg](https://github.com/kidseib/Stremio-PS4-ERROR/releases/download/ps4-alpha-1.2.10/prism-ps4-alpha-1.2.10.pkg)

Alpha 1.2.10 is the provider-unification release. Stremio, Jellyfin, Emby, Plex
and native YouTube now share the same cards, details, collections and playback
chooser. Stremio remains optional.

## Provider unification

- Plex and Emby join the native server pipeline through the shared server
  adapter. Connected services lists Stremio beside every Jellyfin, Emby and Plex
  server, each with its own credentials, label and rail shortcut.
- Home, Discover, Search, Library, Continue Watching, Watch Later, Favorites,
  Recently Added, details, seasons, episodes and the source picker merge every
  enabled provider. Stremio Board order, visibility and custom names are
  unchanged.
- Copies merge on IMDb, TMDB, TVDB, then a conservative title/year match.
  Library and View All now carry TVDB and series TVDB/TMDB ids, so shows with
  only TVDB metadata merge with their server episodes.
- Every entry point opens the universal Details screen. Play Best evaluates
  every eligible provider source; no provider is preferred by name.
- Provider removal leaves Prism collections intact. Reconnecting a source
  reattaches it to the saved title.

## Universal collection actions

- The Triangle menu is available on cards, Details and the server browser:
  Play Best, Watch Later, Favorites, Library, Remove from Continue Watching,
  Mark Watched/Unwatched, View Details and View All Sources.
- Collections are provider-independent and isolated by active Prism profile.
  Changes appear immediately and persist after restart.
- Jellyfin/Emby watched and favourite changes and Plex watched changes use the
  server APIs that support them. Plex favourites stay Prism-only because Plex
  has no equivalent per-user favourite flag.

## Playback

- Jellyfin, Emby and Plex negotiate direct play, compatible direct
  stream/remux, then server-side H.264/AAC transcoding over a real HLS
  transport. AV1 direct play is rejected; a clear error replaces a silent black
  screen when no playable route exists.
- Plex search now requests `includeGuids=1`, so IMDb, TMDB and TVDB matching
  works from the server. Plex resume clearing names the item key.
- YouTube playback now obtains a visitor id from `sw.js_data` and asks the
  visionOS, iOS and Android InnerTube clients in turn. HLS wins, then a muxed
  H.264/AAC copy. A video that offers only separate streams gets an explicit
  error instead of a dead player.

## Tests

Desktop host, not a console:

- 252 unit checks, 0 failed; `ctest` 2/2 passed.
- `jellyfin_live` against two mock servers: PASS, 0 failures, including sign-in,
  search, GUID lookup, episodes, playback negotiation and progress reporting.
- `youtube_live` against the real InnerTube service: PASS, returned a 720p HLS
  route with a visitor id.
- Desktop demo rendered the Search screen with the YouTube source chip under
  Xvfb; no crash or layout regression.
- No physical PS4 verification. The owner handles console testing.

## Remaining limitations

- Emby and Plex are covered by fixtures and the shared client tests, not by a
  real third-party server in this build.
- YouTube separate video/audio streams are not muxed; HLS or a muxed copy is
  required.
- Plex favourites remain Prism-only.
- The episode-list action menu targets the series for Details; the selected
  episode is the playback source, not a separate episode page.
- Kids Mode uses ratings and library allowlists, not per-title approvals.
- Sustained playback, decoder cleanup and controller focus still need physical
  console testing.

## Physical PS4 tests recommended

1. Connect one Jellyfin, one Emby and one Plex server. Confirm each appears once
   in Connected services and in the rail.
2. Open the same film from Stremio and from each server. Confirm one card, one
   Details screen and every source under View All Sources.
3. Press Triangle on a server card and add it to Watch Later. Restart and
   confirm the badge and collection entry survive.
4. Play a 1080p H.264/AAC file from each server. Seek, change audio and
   subtitles, back out, then play a second file. Confirm no black screen or
   pause and that progress reaches the correct server.
5. Open an AV1-only file. Confirm Prism refuses direct play and either
   transcode or reports a clear error.
6. Search YouTube, open a result and play it. Confirm video and audio start and
   that the error is readable when YouTube offers no muxed/HLS route.
