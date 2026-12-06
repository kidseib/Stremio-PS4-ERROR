# Roadmap

One authoritative status list for Prism, as of the 1.9.8 / Alpha 1.2.9 release
(6 December 2026). Nothing here is promised. Dated release notes live in
[`releases/`](releases/README.md); the long-form development log is
[`HISTORY.md`](HISTORY.md). Development happens on `main`, the only development
branch; every shipped checkpoint is a release tag, and `releases/README.md`
says which package each tag carries.

## Completed

- **Actions everywhere (1.9.8 / Alpha 1.2.9):** the server browser and episode
  list use the same universal Triangle menu as every other screen. Provider
  cards carry IMDb/provider/item/library ids, rating, resume position and
  overview into the shared model, so collections, watched and favourite sync
  and universal Details work there without special cases. Refresh moved to
  Square. 236 unit checks pass; rendered server home and Details at 1920x1080,
  saved a title and played a mock H.264 copy. No physical PS4 test.

- **Discover blending (1.9.6–1.9.7 / Alpha 1.2.7–1.2.8):** native server titles
  and Stremio catalogue entries share one Discover grid. Server copies merge by
  IMDb, TMDB or TVDB id first, then exact title/type/year; a merged card carries
  every server source and a source-count badge. Provider changes refresh the
  grid, and provider-scoped keys keep equal local ids apart. Server-only Details
  shows server metadata without a false add-on error. Mark Watched on a merged
  movie syncs Stremio and every server. 236 unit checks pass; Discover and
  Details rendered at 1920x1080, and a mock H.264 copy played through the range
  reader. No physical PS4 test.

- **Playback reliability (1.9.3 / Alpha 1.2.4):** FFmpeg now has mbedTLS,
  HTTPS and a bundled CA list, so Jellyfin HLS transcoding works over verified
  TLS; the CA file moved to `assets/misc/` so the packer includes it. Direct
  Jellyfin copies are ranked by method, resolution, codec and bitrate, preferring
  a reliable 1080p H.264 copy over a 4K HEVC remux. The eight-second
  black-picture watchdog and a failed source now continue to another copy and
  then another provider. The console title is `Prism - Media Center`; identity
  and data folder are unchanged. 229 unit checks pass, the PS4 package built and
  validated in CI, and the published download matched its SHA256. No physical
  PS4 test.

- **Unified collections and actions (Alpha 1.2.2):** one Triangle action menu on
  Home, Search, Library, catalog grids and Discover; Prism-owned Watch later,
  Favorites, Library, Watched and hidden-progress lists, isolated per profile and
  persisted across restarts; watched state mirrored to Stremio and Jellyfin
  where supported; Library usable without Stremio. Next-episode autoplay uses
  the next episode's best source, unsupported audio is refused, and merged show
  cards open the correct episode. 217 unit checks pass. HLS transcoding and
  physical PS4 verification remain outstanding.

- **Bug hunt phase 3 (1.9.2):** the demo profile picker actually switches and
  demo profiles have separate Board order, hidden rows and names; real-account
  switching is covered by A > B > A, restart and stale-response tests. Kids
  Mode fetches a bounded set of missing certifications for Stremio library
  items and caches them (unknown still blocked). Settings rows bound both label
  and value at 130 % scale. Ten-minute looped H.264/HEVC endurance runs measure
  stalls, gaps and RSS; no new black screen reproduced. Library is rendered.
  See [QA.md](QA.md).
- **Quality control (1.9.1):** playback measured against 1.9.0 and 1.8.17 before
  changing anything (a real 70-second stream through the FFmpeg player, with
  frame time, stalls, clock drift and RSS); background catalogue, Board and
  artwork work suspended for the whole playback lease; Play Best remembers
  recent failures and refuses when every source just failed; a read-only player
  statistics overlay for hardware evidence. The reported bugs are fixed:
  Jellyfin wide artwork on every browse path, wall-clock screensavers gated on
  a paused player, Library header rows and chip windowing, Search Circle
  dismissal that keeps the query, Recently Added on genuine creation dates, and
  Stock/Light/Dark/Purple Nebula themes with persisted tokens. A Board answer
  now replaces stale cached rows instead of being merged into them, so a second
  account cannot inherit the first account's ordering. The server screen scrolls
  its category chips by whole chips, so focused categories stay visible. Unit
  coverage grew to 182 checks including theme contrast, chip windowing and
  artwork requests. See [QA.md](QA.md).
- **Independent services (1.9.0):** Stremio is optional. Home opens with only a
  Jellyfin connection; Settings → Connected services lists Stremio beside every
  server; signing out of one service never removes another. Prism's settings,
  access rules and collections use a local profile key when there is no Stremio
  session and keep existing Stremio-profile data unchanged when there is.
- **Four-row Home (1.9.0):** exactly Continue Watching, Watch Later, Favorites
  and Recently Added, in that order; empty rows and their View all cards are
  hidden; each row can be disabled per profile; add-on catalogs follow with
  their existing order and visibility. Recently Added uses real source dates,
  newest first and deduplicated. Native-only titles open their service's
  details page, which reaches the shared All sources resolver.
- **Resolution-first sources (1.9.0):** All / 4K / 1080p / 720p / 480p / Other
  is the primary source filter, with the add-on filter on L1/R1. Ranking adds
  known availability: unknown swarm data is neutral, a dead swarm is never
  auto-launched, and a healthy alternative is preferred over a one-seeder
  torrent.
- **Cinematic native Home (1.9.0):** server cards carry their own wide
  backdrop, synopsis and resume state into the hero instead of issuing an empty
  Stremio metadata request.
- **Client and account (1.0–1.2):** Stremio sign-in with a QR code, account
  session, library, add-on catalogs, Board order/hide/rename, search across
  add-ons, Continue watching and watch-progress sync.
- **Own console identity (1.6.0–1.6.1):** title `PRSM00001`, content ID
  `IV0000-PRSM00001_00-PRISMPS4CLIENT01`, installs beside Catalog Stream;
  owns `/data/prism_ps4/` and copies the old session, profiles, Jellyfin
  connections and settings once, leaving `/data/catalog_stream_ps4/` untouched.
- **Prism UI (1.3–1.7):** left navigation rail, cinematic Home with hero and
  per-row focus memory, profile picker with PIN and “remember last profile”,
  details page, Discover poster grid with filters, Library type/sort filters,
  adjustable UI scale, Settings → About & Credits, six animated screensaver
  modes with preview and focus-preserving wake.
- **Native Jellyfin (1.5):** no add-on or companion PC; sign-in, multiple
  independent servers with their own rail shortcuts and credentials,
  libraries, movies, series, episodes, artwork, direct-play negotiation and
  progress reporting to the server that was played.
- **One resolver and provider-neutral Play Best (1.8.2–1.8.4):** a shared
  media resolver on every screen, legacy custom-ID recovery with
  title/type/year matching, persisted confirmed mappings, ranked sources with
  Best Match / Compatible / May Stutter / Unknown / Unsupported labels, and
  native playback routing in both directions.
- **Home across providers (1.8.5–1.8.6):** Prism-owned categories that merge
  confident duplicates, bounded progressive pages so permitted libraries are
  not artificially capped, and focus motion.
- **Per-profile access policy (1.8.7, 1.8.15–1.8.17):** service, age, unrated
  and library rules with PIN protection; Home, Discover, Search, Library,
  View All, collections, alternate sources and cached rows all fail closed
  after a policy edit; local Stremio ratings and native certifications are
  checked; server search enforces library ids before merging.
- **Discover and service entry points (1.8.14):** provider-neutral entry
  tiles, a non-empty blocked-profile page, one shared **All sources** action
  from service details, and cursor-paged Jellyfin search with Load more.
- **Playback recovery (1.8.8–1.8.13), code-complete:** bounded artwork cache
  and playback lease, artwork epoch guard, 8-second no-frame watchdog driven by
  verified presented frames and clock progress, failure recovery to the next
  ranked source, and sanitized diagnostics. **Not hardware-confirmed.**
- **Repository and release engineering:** reproducible pinned Docker PS4 build,
  `pkg_validate` gate, title/content-ID checks, demo-fixture leak check,
  checksummed preview releases, a desktop build with unit tests and live
  Jellyfin checks, a manual screenshot workflow, and a version policy that
  refuses unshippable APP_VERs.

## Partial

- **Discover aggregation.** Discover merges each server's latest titles into
  the Stremio poster grid with identity-aware deduplication. It does not yet
  page every server library into the grid or expose a combined sort across
  providers; the full library remains on the server shortcut.
- **Shared details contract.** Every entry point reaches the same resolver and
  Play Best, and service details offers **All sources**, but the details page
  itself is still per-entry-point rather than one shared page by default.
- **Search completeness.** Jellyfin results page with a cursor and merge with
  Stremio results under the policy filter; Stremio add-on paging (`skip`) is
  not implemented, and the resident merged result list grows with each page.
- **Access policy verification.** The fail-closed rules are unit-tested, a
  bounded meta fetch can rate Stremio library items, and the policy fingerprint
  rebuilds cached screens; PIN/Kids enforcement and every cached path have not
  been checked against a real account on a console, and Jellyfin
  episode-level rating inheritance is still unproven.
- **Black-screen recovery.** Candidate fixes are in the code (see
  `../HANDOFF.md`); no console run has confirmed them.
- **Collections and seasons.** Per-profile Watch later/Favorites carry ratings
  and provenance and obey the policy; they are Prism-owned and survive provider
  sign-out, but there is no native collection sync, no season picker above the
  episode list, and no “next episode in 10 s” card (the model already finds the
  next video).
- **Profiles without Stremio.** The no-Stremio case uses one local Prism
  profile. Creating, renaming or PIN-locking additional local profiles is not
  yet exposed; when signed in, the picker still shows the Stremio account's
  roster.
- **Torrent engine.** Download-only, memory-bounded and console-safe, but TCP
  only: no µTP, protocol encryption, IPv6 or remembered peers.
- **Native Jellyfin playback.** Direct play, compatible remux and HTTPS HLS
  transcoding are routed; AV1 and unsupported audio are refused before opening
  the player. HLS seek, track switching and sustained console playback still
  need physical verification.

## Outstanding

In rough priority order:

1. **Hardware confirmation of the black-screen fixes** on the titles that were
   black, with `/data/prism_ps4/diagnostics.txt`; publish findings either way.
2. **Page native libraries into Discover**, with a combined sort across
   providers, keeping the neutral entry tiles.
3. **Bound resident search memory** (a window, or page the merged list) without
   reintroducing a content cap.
4. **Stremio add-on search paging** where the add-on exposes `skip`.
5. **Native collection synchronisation** and a **season picker**; then the
   next-episode card that uses `MetaItem::next_video`.
6. **NoTorrent 404 / `0x80951D78`**: needs a console trace or diagnostics
   export, not a guess.
7. **Compatibility labels:** audit `smart::Rating` claims against real
   providers on a console before calling the filtering reliable.
9. **Test builds with a separate title** (`./build.sh ps4 --test N`) so
   development packages install beside the release.
10. **Polish:** on-disk artwork cache so posters appear instantly at launch;
    subtitle size, offset and background settings; rating/genres/runtime/cast
    extras on details.
11. **Torrent reach:** µTP (BEP 29), MSE/PE encryption, IPv6, remembered peers.

## Hardware verification still required

Nothing below has been observed on a PS4 for the 1.9.x line:

- install, launch and update over `PRSM00001`; the first-launch copy from
  `/data/catalog_stream_ps4/`;
- the profile picker against a real account: names, locked profile and PIN,
  Kids restrictions, “remember last profile” staying off by default;
- controller flow: rail focus/hand-off, D-pad reachability, L1/R1 tab
  switching, Back semantics, frame rate with seven posters per row at 1080p;
- policy blocking on cached Home/Discover/Search/Library/View All screens and
  in collections, after editing the policy on another device;
- the previously black titles, including a mid-playback stall and a source
  that never presents a frame; diagnostics export;
- two real Jellyfin servers, including one that refuses the other's token,
  direct-play negotiation, resume and progress;
- screensaver activation, wake on input, preview, and no interruption of
  playback;
- resume, next-episode progress and native collection rows on a large account.

## Not scheduled

- Any provider beyond Stremio, Jellyfin, Emby, Plex and native YouTube.
- A second audio input for YouTube separate streams (tracked as next work).
- Any hosted service, new paid provider or companion PC requirement.
- Torrent seeding or on-disk piece storage.
