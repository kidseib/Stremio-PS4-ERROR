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

## Alpha 1.2.5 — provider-neutral Play Best

| ID | Sev | Subsystem | Status |
|---|---|---|---|
| PRISM-125-01 | S1 | Play Best | Fixed on desktop |
| PRISM-125-02 | S2 | Playback fallback | Fixed on desktop |

### PRISM-125-01 — Play Best favoured resume and add-on flags over reliability

- **Severity:** S1 (wrong source selected).
- **Subsystem:** `DetailsScreen`, `smart` selection.
- **Reproduction:** An identified Jellyfin copy was preferred whenever the
  Stremio stream was not marked Recommended, even if the server copy had no
  saved position and a healthier 1080p stream existed. Conversely, a saved
  server position beat every stream regardless of recent failures.
- **Root cause:** `media_resolver::prefer_native_playback()` encoded a fixed
  native-vs-swarm rule outside the scoring code. Resume and the add-on's
  Recommended flag were the first two signals, contrary to the owner-approved
  priority order.
- **Fix:** One `smart::Assessment` score now covers native and add-on sources.
  Identity (+25), compatibility, availability (+8/0/−8/−15), recent reliability
  (+6/−25), route (+10/+6/+3), resolution (+12/+8/+4/+2), resume (+8) and the
  advisory Recommended flag (+2) are combined. A recent failure cannot be
  rescued by resume or a recommendation. The obsolete resolver rule was
  removed.
- **Regression tests:** `play_best_identity_outranks_a_recommended_swarm_stream`,
  `play_best_reliability_outranks_resume_and_recommendation`,
  `play_best_route_and_resolution_are_ordered_after_reliability`.
- **Verification:** 231 unit checks, 0 failed; CTest 2/2; desktop build clean.
  Console confirmation pending.

### PRISM-125-02 — Native failure did not continue to an add-on source

- **Severity:** S2 (playback stops despite a healthy alternative).
- **Subsystem:** `DetailsScreen` native playback fallback.
- **Reproduction:** Play Best chose a server copy; the server refused
  negotiation and no second server existed, even though a compatible Stremio
  stream was listed. The screen stopped with "No other source".
- **Fix:** Play Best now builds one ranked plan across both source kinds. A
  native failure advances to the next identified server, then to the best
  credible add-on stream. A stream failure can fall back to an identified
  server once, without looping back.
- **Regression coverage:** the unified selector tests plus the existing
  provider and resolver suites; the UI path is compiled but not rendered in
  this environment.

### PRISM-125-03 — Details actions showed "Sources" three times

- **Severity:** S3 (misleading controls; Library and Watched were unreachable by label).
- **Subsystem:** `DetailsScreen::action_label`.
- **Reproduction:** Render the Details screen under Xvfb. The six-button row read
  `Play Best · Sources · Watch later · Favorite · Sources · Sources`. Pressing
  the last two still toggled Library and Watched, but the labels named the wrong
  action.
- **Root cause:** `action_label()` handled indices 0–3 and returned `"Sources"`
  for every other index.
- **Fix:** Indices 4 and 5 now return `Library`/`In Library` and
  `Mark watched`/`Mark unwatched`.
- **Evidence:** `shots/details-fixed.png`, rendered with Xvfb + Mesa llvmpipe at
  1920x1080. The screenshot harness now also captures Discover, Search,
  Search keyboard, Library and Settings with the correct back navigation.
- **Verification:** Desktop build; rendered inspection. No console claim.

### PRISM-125-04 — Favorites never reached the Jellyfin server

- **Severity:** S2 (the owner's favourite flag was Prism-only).
- **Subsystem:** `DetailsScreen`, `ProviderDetailsScreen`, card and Home quick menus.
- **Reproduction:** Connect a Jellyfin server, open a film, choose Favorite. Prism
  showed `In Favorites`; Jellyfin's own web UI still showed the film as not
  favourited. Removing it behaved the same way.
- **Root cause:** `jellyfin::set_played()` existed for watched state, but no
  equivalent favourite call existed and every Favorites action only wrote the
  Prism collection.
- **Fix:** Added `jellyfin::set_favorite()` using Jellyfin's documented
  `POST/DELETE /Users/{userId}/FavoriteItems/{itemId}` route. All four Favorites
  surfaces now update every matching native copy. Watch Later and Library remain
  Prism-only because Jellyfin has no equivalent per-item state.
- **Regression test:** `jellyfin_favorite_uses_the_users_favorite_route` checks
  the path, POST for add and DELETE for remove.
- **Verification:** 232 unit checks, 0 failed; desktop build clean. Live
  server/console confirmation pending.

### PRISM-125-05 — A title-only match focused Watch later, not Sources

- **Severity:** S3 (wrong control focused; the prompt said "Choose Servers").
- **Subsystem:** `DetailsScreen::try_native`.
- **Reproduction:** Resolve a title that has only a title/year server match. Play
  Best refuses to autoplay it and focuses the action row. The highlighted button
  was `Watch later` (index 2), so pressing Cross saved the title instead of
  opening the server list.
- **Root cause:** The focus index was written before the action row was
  reordered; `Sources` is index 1.
- **Fix:** Focus `Sources` (index 1) when confirmation is required.
- **Verification:** Desktop build; 232 unit checks green. Rendered path uses the
  same action row; no console claim.

### PRISM-125-06 — Universal Details dropped native routing when saving

- **Severity:** S1 (saved native titles could not reconnect after restart).
- **Subsystem:** `DetailsScreen` collections.
- **Reproduction:** Open a native-only title through the universal Details screen
  (no shared IMDb id), choose Watch later, Favorite or Mark watched, restart
  Prism, then open the saved collection. The entry had a title and poster but no
  provider or item id, so Prism could not reopen it on the server.
- **Root cause:** `toggle_collection()` and `toggle_watched()` built their own
  entry with only `target_.meta_id`; unlike card quick actions, they never copied
  the resolved native source's provider/item routing.
- **Fix:** One `DetailsScreen::collection_entry()` now includes the first
  identified native copy, so all three collection writes keep the same routing
  and membership key. Card entries also keep a native copy when a merged card has
  several sources.
- **Verification:** Desktop build; 232 unit checks green. Restart/reconnect on a
  real server and console still to be confirmed.

### PRISM-125-07 — Saved titles skipped the remembered certification

- **Severity:** S2 (Kids Mode could show a saved title whose certification was
  only known from its metadata cache).
- **Subsystem:** `LibraryScreen` saved collections.
- **Reproduction:** A Kids profile has an age limit and allows unrated content.
  A saved Stremio entry has an empty stored rating while its meta id has a cached
  `R` certification. The saved grid passed the empty value to
  `rating_allowed()`, which treated it as unrated and admitted it.
- **Fix:** The saved grid now uses
  `access_policy::effective_certification(meta_id, stored_rating)`, the same
  answer every other screen and the resolver use.
- **Verification:** Desktop build; 232 unit checks green. The existing
  certification-cache tests cover the fallback rule.

### PRISM-125-08 — Details lacked Remove from Continue Watching, and seven actions overflowed

- **Severity:** S2 (the universal Details page could not perform one of the
  required collection actions; the first seven-button layout ran off-screen).
- **Subsystem:** `DetailsScreen` action row.
- **Reproduction:** Open Details for a title with progress. The action row had no
  way to remove it from Continue watching. Adding a seventh button at the old
  widths pushed the last button past the right margin.
- **Fix:** Added `Remove progress`, which writes the profile's HiddenProgress
  entry for the same universal collection key. Shortened the action labels
  (`Watched` / `Unwatched`) and rebalanced widths so all seven buttons fit inside
  the 1920-wide content margin.
- **Verification:** Rendered at 1920x1080 under Xvfb; all seven buttons are
  visible, focus ring intact, Sources panel untouched. 232 unit checks green.

### PRISM-125-09 — Universal Library did not update Stremio's library

- **Severity:** S2 (collection parity; the universal Library button was Prism-only).
- **Subsystem:** Details, card quick menu and Home quick menu.
- **Reproduction:** With Stremio connected, choose Library on a Stremio title. The
  Prism collection changed, but Stremio's own library did not. Removing it had
  the same gap.
- **Fix:** The universal Library action now adds/removes the same title in
  Stremio's library when the title has a Stremio route (a native Stremio source or
  an IMDb id) and the account is signed in. Prism-only titles and a disconnected
  Stremio account still work without the sync.
- **Verification:** Desktop build; 232 unit checks green. Live account sync and
  console behavior still to be confirmed.

### PRISM-125-10 — Details footer advertised the wrong Triangle action

- **Severity:** S3 (misleading control hint).
- **Subsystem:** `DetailsScreen` footer hints.
- **Reproduction:** The footer showed `Triangle Remove from library`, but pressing
  Triangle calls `play_best()`. The hint named a collection action that the
  button never performed.
- **Fix:** The footer now reads `Triangle Play Best`, matching the handler.
- **Verification:** Rendered at 1920x1080; 232 unit checks green.

### PRISM-125-11 — View All cards had no Triangle quick actions

- **Severity:** S2 (a primary browse screen was outside the universal collection menu).
- **Subsystem:** `ViewAllScreen`.
- **Reproduction:** Open Continue Watching, Movies, Shows, Recently Added, Watch
  Later or Favorites through View All and press Triangle. The footer advertised
  `Actions`, but nothing opened.
- **Fix:** Triangle now opens the shared card quick menu. Choosing an action runs
  the same `card_actions::run` path used by Home, Discover, Library and Details,
  shows its toast, and rebuilds the grid. Watch Later and Favorites re-read the
  collection so a removed title disappears immediately.
- **Verification:** Rendered Continue Watching at 1920x1080, opened the menu, and
  chose `Add to Library`; the toast appeared and the screen stayed stable.

### PRISM-125-12 — Quick menus were positioned off-screen at 1920x1080

- **Severity:** S2 (right-hand menu content was clipped, including action labels).
- **Subsystem:** `ui::QuickMenu::draw`.
- **Reproduction:** At 1920x1080 with the UI scale above 1.0, the menu used
  `S(1920)` for the screen width and placed its right edge beyond the real
  framebuffer. `Remove from Continue Watching` was cut off.
- **Fix:** Position and centre the menu against the real 1920x1080 logical
  surface, not a scaled design size. This corrects every screen that uses the
  shared menu.
- **Verification:** Rendered the View All menu at 1920x1080; the panel and all
  eight labels fit inside the screen. 232 unit checks green.

### PRISM-125-13 — Library "All" was Stremio-only

- **Severity:** S2 (the unified Library did not show server content without opening a separate service page).
- **Subsystem:** `LibraryScreen`.
- **Reproduction:** Connect Jellyfin and Stremio, open Library → All. Only Stremio library entries appeared; Jellyfin movies and series were reachable only through the service shortcut. A signed-out console showed no server library at all.
- **Root cause:** The card branch was gated on `s.logged_in()` and iterated only `s.library()`. The server's `/Views` and `/Items` data was never requested by the Library screen.
- **Fix:** The first page of every permitted, browsable server view is fetched asynchronously and merged with Stremio's library through `unified::group`. Series entries keep a series identity even when they remember a resume episode, so a resumed Stremio series now merges with the same Jellyfin series. Stremio-only consoles, server-only consoles and both-provider consoles share one code path; server-only consoles also receive Movies and Series chips. Server and Stremio type filters use the same keys, and the A–Z sort applies to the merged set.
- **Verification:** Desktop render at 1920x1080 with the mock Jellyfin and demo add-on: `Dune: Part Two` and `The Bear` each show one card with `2 sources`, while Jellyfin-only catalogue entries remain listed. 232 unit checks and CTest 2/2 pass. Hardware verification remains pending.

### PRISM-125-14 — Jellyfin advertised 4K as a preferred direct copy

- **Severity:** S2 (a 4K-only library could offer no reliable route; the console tried to software-decode 4K instead of asking for 1080p).
- **Subsystem:** `jellyfin::fetch_playback`.
- **Evidence:** Switchfin's PS4 device profile caps height at 1080 and streaming bitrate at 8 Mbps (`app/src/activity/player_view.cpp`). Prism advertised 120 Mbps with no height condition.
- **Fix:** `MaxStreamingBitrate` is 12 Mbps and `CodecProfiles` now requires `Height <= 1080` for H.264/HEVC. The server can therefore return a 1080p HLS transcode for a 4K-only copy instead of only a direct route. Direct 1080p copies still win through the existing score.
- **Regression test:** `jellyfin_playback_profile_caps_ps4_to_1080p`.
- **Verification:** 233 checks, 0 failed. Hardware confirmation pending.

### PRISM-125-15 — Details actions ran off-screen at 130% UI scale

- **Severity:** S2 (the last universal collection action was unreachable by pointer and its label was clipped).
- **Subsystem:** `DetailsScreen::draw_actions`.
- **Reproduction:** Set Settings → Appearance → UI scale to 130%, open any title, and look at the seven-button action row. `Remove progress` started beyond the right content edge.
- **Root cause:** The row used fixed minimum widths and padding at the design scale; at 130% the total exceeded the 1920-wide content margin.
- **Fix:** The row now measures its labels, tightens padding and gaps when needed, then scales the widths proportionally to the available content width. Labels ellipsize only if they still cannot fit.
- **Verification:** Rendered Details at 100% and 130%; all seven actions (`Play Best`, `Sources`, `Watch later`, `Favorite`, `Library`, `Watched`, `Remove progress`) are on-screen at both scales. 292 unit checks and CTest 3/3 green.

### PRISM-125-16 — YouTube account footer fell below the screen at 130%

- **Severity:** S3 (status and controller hints were invisible; the signed-in list could overlap them).
- **Subsystem:** `YouTubeAccountScreen::draw`.
- **Reproduction:** Set UI scale to 130% and open the YouTube account page. The status line and `Square Guest search / Circle Back` hints were below 1080p, and a full signed-in list reached into their space.
- **Root cause:** Fixed 1080p baselines were multiplied by the UI scale, so `S(767)` and `S(825)` landed past the logical screen height.
- **Fix:** Status and footer baselines now anchor to the bottom edge (`1080 - S(170)` / `1080 - S(100)`), and the visible list row count is computed from the space above them. The selection scrolls the window.
- **Verification:** Rendered signed-out and signed-in states at 100% and 130%; status, page hints and footer remain visible. 292 unit checks and CTest 3/3 green.

### PRISM-125-17 — YouTube OAuth setup required an out-of-app file copy

- **Severity:** S2 (account linking could not be started from the console UI).
- **Subsystem:** `YouTubeAccountScreen`, `youtube_account::configured_client`.
- **Reproduction:** Open YouTube without `youtube_oauth_client.json` already in the data folder and press Cross. The screen fell back to guest search and said a developer-configured client was required.
- **Fix:** Cross now opens a two-step client ID/secret entry. `save_client()` writes `youtube_oauth_client.json` into the Prism data folder and the device flow starts immediately. The loader also accepts `installed`, `web` and flat JSON, trims whitespace, and can import the file from a USB root.
- **Verification:** 293 unit checks, 0 failed; CTest 3/3; rendered the account and client-ID screens at 130%; PS4 package build and validation passed.

### PRISM-125-18 — YouTube device login had no scannable handoff

- **Severity:** S3 (usability: the user had to type a long URL on a phone).
- **Subsystem:** `YouTubeAccountScreen`, `src/ui/qr_code.cpp`.
- **Reproduction:** Start Google device login. The screen showed only the verification URL and short code.
- **Fix:** Render a locally generated QR for `https://www.google.com/device?user_code=...`, cache it per device code, and keep the short code/expiry for manual entry. Vendored Nayuki `qrcodegen` (MIT).
- **Verification:** 295 unit checks, 0 failed; QR decoded from generated output and from rendered 100%/130% screenshots with `zbarimg`.

### PRISM-125-19 — YouTube still asked for an OAuth client before showing a QR

- **Severity:** S2 (fresh installs could not reach QR sign-in; the user had to create a Google Cloud client first).
- **Subsystem:** `youtube_account::configured_client`, `YouTubeAccountScreen`.
- **Reproduction:** Install 1.2.16 with no `youtube_oauth_client.json`, open YouTube and press Cross. The app asked for a client ID and secret instead of showing a QR.
- **Root cause:** `configured_client()` returned an empty client when no saved file or environment override existed, so `begin_setup()` always entered the client-entry path.
- **Fix:** Added the public PlayTubePS4 YouTube TV client as the built-in default. It uses YouTube's device endpoints and the scope Google allows for that client. Cross now starts the device flow immediately. `Options → Client` remains available for a custom client. Also fixed the TV token endpoint reporting `authorization_pending` with HTTP 200, which previously surfaced as "Google sign-in failed."
- **Verification:** Real Google device-code request issued; QR decoded from rendered 100% and 130% screenshots; 297 unit checks, 0 failed; CTest 3/3.
