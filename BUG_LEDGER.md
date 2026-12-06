# Prism bug ledger — Alpha 1.2.3

Severity: S1 blocks playback or plays wrong content; S2 major feature broken;
S3 degraded behaviour or edge case; S4 cosmetic.

| ID | Sev | Subsystem | Status |
|---|---|---|---|
| PRISM-123-01 | S2 | Media identity | Fixed |

## PRISM-123-01 — IMDb ids with suffixes accepted as exact ids

- **Severity:** S2.
- **Subsystem:** `media_resolver`, Details target construction.
- **Reproduction:** An episode or custom meta id shaped like `tt1234567:1:2`
  passes the current `rfind("tt", 0)` check. The resolver then queries the
  server for `Imdb.tt1234567:1:2`, which no server stores, so a title that does
  exist is reported as absent. The inverse risk is accepting a malformed id and
  marking the first server result `IDENTIFIED` without checking the returned
  item's id.
- **Root cause:** Id validity is a prefix check, not `tt` + digits, and the
  id-lookup result is not re-validated against the requested id.
- **Fix:** `media_resolver::valid_imdb_id` now requires `tt` plus 7-10 digits.
  Details only passes a validated id. Identifier lookups are re-checked: a
  returned item with a conflicting id is rejected, and an item without ids is
  accepted only on exact title + year and is marked `TITLE_ONLY`, not
  `IDENTIFIED`. The first agreeing item is chosen instead of the first item.
- **Regression test:** `resolver_accepts_only_a_bare_imdb_id` and
  `resolver_does_not_send_an_episode_meta_id_as_an_imdb_id`.
- **Verification:** 219 checks, 0 failed; desktop build clean.

### PRISM-123-02 — DTS/TrueHD copies refused as unplayable (S2, playback)

- **Symptom:** A Jellyfin movie whose only audio track is DTS, TrueHD, FLAC or
  Opus is rejected with "the PS4 cannot output" even though the default player
  is FFmpeg software decoding, which includes those decoders.
- **Root cause:** `audio_codec_playable()` was written for the optional
  sceAvPlayer backend but applied to every backend.
- **Fix:** The FFmpeg list accepts the decoders the console build includes.
  A separate hardware list (AAC/MP3/AC-3/E-AC-3) is used only when
  `backend=avplayer` is selected. Hardware video checks also require MP4/H.264.
- **Regression test:** DTS source is playable in software, not on hardware;
  TrueHD/DTS audio codec assertions.

### PRISM-123-03 — Jellyfin transcodes were never playable (S1, playback)

- **Symptom:** A source the server must transcode only produced "this player
  cannot open HLS yet". AV1-only titles had no route at all.
- **Root cause:** The player fed every network URL through a byte-range reader.
  An HLS playlist is a list of separate segment requests, so it cannot be read
  that way; no transcode profile was advertised either.
- **Fix:** PlaybackInfo now advertises an HLS/H.264/AAC transcode profile.
  `choose_source()` prefers DirectPlay, then DirectStream, then a transcode (not
  on the AvPlayer backend, which has no HLS reader). The FFmpeg player detects
  `.m3u8` and lets FFmpeg fetch the playlist and segments itself, passing the
  provider's auth headers. PS4 FFmpeg builds enable HTTP for this path.
- **Regression test:** `jellyfin_choose_source_prefers_direct_and_falls_back_to_hls`,
  `jellyfin_choose_source_transcodes_av1_and_incompatible_audio`.
- **Transport check:** generated a real HLS playlist/TS segment from the repo
  fixture, served it over HTTP requiring an auth header, and opened it with
  libavformat using the same `headers` option: 2 streams, 213 packets, segment
  request carried the header. This is a desktop transport check, not a PS4
  playback verification.

### PRISM-123-04 — Saved titles split by server and lost on removal (S2, collections)

- **Symptom:** The same movie saved on server A did not show as saved on
  server B; a saved server title disappeared from Library when its server was
  removed, even when a Stremio id could still open it.
- **Root cause:** `collections::same()` compared provider + item id before the
  shared external id. Home's `saved_entry()` also dropped `meta_id` for server
  entries, and Library hid a saved entry whose server was unavailable.
- **Fix:** A shared non-empty external id now identifies the same saved title
  across providers; adding it from another server re-points the entry at the
  live copy. Home keeps the external id on server entries, and Library keeps a
  title visible (without the dead server route) when it still has a Stremio id.
- **Regression test:** `collections_match_the_same_title_across_providers`.

### PRISM-123-05 — Jellyfin id lookup still accepted episode ids (S3, identity)

- **Symptom:** Defense in depth gap: the resolver validated ids, but
  `jellyfin::find_by_imdb()` itself only checked the "tt" prefix.
- **Fix:** The provider client now requires `tt` + 7-10 digits, matching the
  resolver. A malformed id makes no request.
- **Regression test:** `jellyfin_never_sends_an_episode_id_as_an_imdb_lookup`.

### PRISM-123-06 — Autoplay stayed on the server that just finished (S2, playback)

- **Symptom:** At the end of a Jellyfin episode, the next episode was only
  negotiated on that same server, even when a better copy or a Stremio source
  existed elsewhere. If that server had no playable copy, autoplay stopped.
- **Root cause:** `provider_play::play_next()` fetched the server's episode list
  and immediately negotiated the next item on the same connection. The card's
  shared series id was never carried into the player.
- **Fix:** `PlayerScreen::Args` now carries the series' shared meta id when the
  card had one. `play_next()` still uses the server's own episode order, then
  opens the universal Details screen for the next `S/E` with Play Best, so every
  eligible provider is evaluated. A server-only show keeps the old same-server
  path because it has no shared id to resolve.
- **Verification:** desktop build and full unit/CTest suite. The screen flow is
  compiled but not rendered in this environment (no X server); console test
  still required.

### PRISM-123-07 — Play Best asked the owner to choose a server, and defaulted to Stremio (S1, unified playback)

- **Symptom:** With the same film on two Jellyfin servers, Play Best stopped
  and said “2 servers have this. Choose Servers to pick one.” With one server
  and any compatible Stremio stream, Play Best always took the Stremio stream
  unless the server had a saved position, even when the server copy was the
  only known-identified one.
- **Root cause:** `DetailsScreen::try_native()` treated “more than one
  identified server” as uncertainty, and `prefer_native()` only chose a server
  when `resume_ticks > 0`. Both decisions lived in the UI, outside the
  provider-neutral resolver.
- **Fix:** Added `media_resolver::prefer_native_playback()`: a saved position
  wins, then an add-on’s own Recommended pick, otherwise an identified server
  copy beats an equally compatible swarm stream. Multiple identified servers
  now use the resolver’s order; only a title-year match still asks for
  confirmation. Every copy remains listed under Servers.
- **Verification:** `resolver_prefers_a_saved_position_then_the_addons_own_top_pick`
  (5 checks); full 225-check suite and both CTest fixtures. The rendered
  multi-server flow needs the owner’s console or a desktop display, which this
  environment does not provide.
