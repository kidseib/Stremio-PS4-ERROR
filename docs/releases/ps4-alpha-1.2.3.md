# Prism Alpha 1.2.3 (ps4-alpha-1.2.3), playback reliability and unified Play Best

[Download prism-ps4-alpha-1.2.3.pkg](https://github.com/kidseib/Stremio-PS4-ERROR/releases/download/ps4-alpha-1.2.3/prism-ps4-alpha-1.2.3.pkg)
(40,566,784 bytes, SHA256 `128637afdef64dedfdc07192bb2f4ff86b8ed2f34b311b0f09630f6c1c960976`).

Alpha 1.2.3 continues the unified media-centre work. A title is the same title
wherever it is met, and Play Best now makes one provider-neutral decision
instead of preferring Stremio or stopping when more than one server has the
same film.

## Playback

- Jellyfin HLS transcoding is a real transport now. FFmpeg fetches the playlist
  and segments itself over HTTP; the byte-range reader is only used for ordinary
  files. This is the route for AV1-only or incompatible-audio titles when the
  server offers a transcode and the FFmpeg player is selected.
- The FFmpeg backend accepts DTS, TrueHD, FLAC and Opus audio and converts it to
  PCM. The hardware player keeps its narrower pass-through list.
- Direct play and direct stream are still preferred. A failed copy falls back
  to another compatible copy of the same item, then to a server transcode, and
  progress is reported against the copy that is actually playing.
- AV1 is never sent to the hardware decoder. A title with no playable route
  gets a specific error naming the codec or the transcode limitation.
- At the end of an episode, the next episode reopens the universal Details
  screen with Play Best, so it can come from any provider. A server-only show
  keeps using its own episode order.
- Play Best: a saved position wins, then an add-on's own Recommended stream;
  otherwise an identified server copy beats an equally compatible swarm stream.
  Several identified servers no longer force a manual server choice.

## Unified identity and collections

- Cross-provider matching prefers a shared IMDb/TMDB/TVDB id, then a strict
  title, kind and release-year match. A title-year match is labelled and needs
  confirmation; unrelated content is not merged.
- Saved titles keep their shared id, so a title saved from one server is not
  duplicated by a second server and reconnects when a provider is removed and
  added again.
- Jellyfin lookups reject malformed and episode-shaped IMDb ids.

## Provider status by screen

| Screen | Stremio | Jellyfin |
|---|---|---|
| Home shelves | Merged | Merged |
| Discover | Stremio catalogs | Server libraries |
| Search | Merged results | Merged results |
| Library | Stremio library | Server libraries |
| Continue Watching | Merged | Merged |
| Watch Later / Favorites | Prism collections | Prism collections |
| Recently Added | Merged | Merged |
| Movie / series details | Universal | Universal |
| Seasons and episodes | Stremio order | Server order |
| Playback sources | Add-on streams | Direct, remux and HLS transcode |

Stremio and Jellyfin keep their own sidebar shortcuts for browsing. Prism runs
with zero, one or several providers; Stremio is not required.

## Tests

Desktop host, not a console:

- 225 unit checks, 0 failed; `ctest` 2/2 passed.
- New regression coverage: provider-neutral Play Best policy and ordered
  fallback sources that skip the failed copy and respect the hardware backend.
- `tools/check_sources.py` and `tools/check_version.py` pass.
- No rendered UI run in this environment (no X server) and no PS4 package build
  (no OpenOrbis toolchain). The GitHub Actions PS4 job builds and validates the
  package before publication.

## Remaining limitations

- Jellyfin HLS transcoding uses FFmpeg's HTTP stack. A server reachable only
  over HTTPS cannot serve its transcode playlist to this build; direct play
  still works, or use a plain-HTTP LAN address or reverse proxy.
- Hardware AV1 decoding remains unavailable; AV1 needs a server transcode.
- Cross-provider fallback after a source fails covers another copy on the same
  server, then a transcode. Returning to the source picker is still the route
  to a different provider.
- Real multi-server Jellyfin, mid-stream network recovery and sustained
  playback transitions are not verified on a PS4 in this pass.
- YouTube, Plex and Emby are not implemented. No new provider, paid dependency
  or hosting was added.

## Physical PS4 tests recommended

1. Play a Jellyfin H.264/AAC film direct, seek, pause, resume and exit.
2. Play an AV1-only Jellyfin title with the FFmpeg backend and server
   transcoding enabled; confirm HLS playback and seek.
3. Play a DTS film and confirm audio is present and in sync.
4. End an episode and confirm the next one starts from the best provider.
5. With two servers holding the same film, press Play Best and confirm it
   starts without asking which server.
6. Save, remove and re-add a server title; restart and confirm collections and
   progress survive.
