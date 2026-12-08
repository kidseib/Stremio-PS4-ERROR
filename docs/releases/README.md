# Release notes index

Every shipped preview has a note in this folder and a line in
[`package-history.txt`](package-history.txt). The history file is the
authoritative record of what was uploaded: version, APP_VER, filename and
SHA256. **Published notes and history lines are immutable.** Add a new file and
a new line; never rewrite an old one, and never move or delete a published tag
or package.

Releases are previews of a homebrew app. A version being listed as “current”
means it is the newest package, not that it has been verified on a console.
Per-release verification status is in each note and summarised in
[`../../HANDOFF.md`](../../HANDOFF.md).

## Status

| Version | Package | Status | Summary |
|---|---|---|---|
| 1.9.12 | `ps4-alpha-1.2.17` | **Current** | YouTube QR sign-in without OAuth setup, built-in TV client, account videos open shared Details; real device-code and QR checks, 297 local tests, validated package; no physical PS4 test. |
| 1.9.12 | `ps4-alpha-1.2.16` | **Rollback** | Scannable QR on YouTube device login; 295 local tests, validated package; no physical PS4 test. |
| 1.9.12 | `ps4-alpha-1.2.13` | **Rollback** | HD playback routing, autoplay and episode-order fixes, audio lifecycle, YouTube hub, isolation; 289 local tests, rendered playback and validated package; no physical PS4 test. |
| 1.9.11 | `ps4-alpha-1.2.12` | **Rollback** | Playback handoff, episode identity, screensaver and resume fixes. PS4 package and CI validated; physical console acceptance pending. |
| 1.9.10 | `ps4-alpha-1.2.11` | **Rollback** | Connection onboarding: Jellyfin Quick Connect and LAN discovery, Emby discovery, Plex short-code and token sign-in, service-aware default ports, and a Connected Services layout that keeps status and hints separate. Package built, validated and independently checksum-verified; no physical PS4 test |
| 1.9.9 | `ps4-alpha-1.2.10` | **Rollback** | Provider unification: Plex and Emby join Jellyfin, every screen merges Stremio and server copies by IMDb/TMDB/TVDB or strict title/year, universal Triangle actions reach the server browser, YouTube uses a visitor-aware InnerTube client, and Library/View All carry TVDB identities. Package built, validated and independently checksum-verified; no physical PS4 test |
| 1.9.8 | `ps4-alpha-1.2.9` | **Rollback** | Universal Triangle actions on the server browser and episode list; provider cards carry ids, resume, rating and overview into the shared model. Package built, validated and independently checksum-verified; no physical PS4 test |
| 1.9.7 | `ps4-alpha-1.2.8` | **Rollback** | Provider changes refresh Discover, duplicate copies carry a source count, server-only Details shows server metadata without a false add-on error, and merged watched state reaches Stremio. Package built, validated and independently checksum-verified; no physical PS4 test |
| 1.9.6 | `ps4-alpha-1.2.7` | **Rollback** | Discover blends server copies into Stremio catalogue cards with identity-aware deduplication and merged source lists; Mark Watched on a merged movie syncs both services. Package built, validated and independently checksum-verified; no physical PS4 test |
| 1.9.5 | `ps4-alpha-1.2.6` | **Rollback** | Universal quick actions on every View All screen and quick-menu bounds corrected for the 1920x1080 surface. Package built and validated in CI; no physical PS4 test |
| 1.9.4 | `ps4-alpha-1.2.5` | **Rollback** | Collection parity: Jellyfin favourite sync, Stremio Library sync, native routing kept in universal collections, remembered Kids certification, Details `Remove progress` and a seven-action row that fits 1920x1080. Package built and validated in CI; no physical PS4 test |
| 1.9.3 | `ps4-alpha-1.2.4` | **Rollback** | Playback reliability: verified HTTPS HLS through mbedTLS and a bundled CA list, 1080p/bitrate-aware Jellyfin copy ranking, black-picture detection that continues to another copy or provider, and cross-provider fallback after source exhaustion. Package built and validated in CI; no physical PS4 test |
| 1.9.2 | `ps4-1.9.2-preview.11` | **Rollback** | Operation Bug Hunt: certification crash/NC-17/all-ages fixes, Play Best library and format detection, audio master clock and resampler recovery, subtitle line breaks, server-only rating gate and profile-scoped confirmed mappings; phase 2 resume/seek, decoder backpressure, profile-picker and Board diagnostics; phase 3 profile switching tests, bounded certification retrieval for unrated Stremio items and Settings row bounds; phase 4 continuous 12-minute playback, short connection-loss recovery, interrupted-source end state, Board weight-source diagnostics and the 30-item Kids retrieval test |
| 1.9.1 | `ps4-1.9.1-preview.2` | **Rollback** | QA pass: playback measured against 1.9.0, Board-reset cache fix, Jellyfin backdrops on every path, monotonic screensavers, Library rows, Search Circle dismissal, genuine addition dates, four themes, server chip row. Preview 1 was superseded within the hour by this audited build |
| 1.9.0 | `ps4-1.9.0-preview.2` | **Rollback** | Independent media center: Stremio optional, four-row Home, resolution-first sources, availability-aware Play Best, native cinematic hero; Preview 2 fixes local profiles, DateCreated paging, sign-out rules and authenticated backdrops |
| 1.8.17 | `ps4-1.8.17-preview.1` | Superseded | Search/library policy closure: server search enforces library ids before merging, `OfficialRating`, HIDDEN Stremio stays searchable, native Home rows under an allowlist |
| 1.8.16 | `ps4-1.8.16-preview.1` | Superseded by 1.8.17 | Cached-row enforcement for Home collections and Library |
| 1.8.15 | `ps4-1.8.15-preview.1` | Superseded by 1.8.17 | Cached screens rebuild on policy changes; hub visibility and age filter |
| 1.8.14 | `ps4-1.8.14-preview.1` | Superseded by 1.8.17 | Stremio hub, provider-neutral Discover tiles, shared All sources, paged Jellyfin search |
| 1.8.13 | `ps4-1.8.13-preview.1` | Superseded | Watchdog fired state survives pause; rate-limited upload logs |
| 1.8.12 | `ps4-1.8.12-preview.1` | Superseded | Only verified texture uploads count as presented frames |
| 1.8.11 | `ps4-1.8.11-preview.1` | Superseded | Mid-playback stall detection from presented frames and clock progress |
| 1.8.10 | `ps4-1.8.10-preview.1` | Superseded | 8-second no-frame watchdog, error-time diagnostics export |
| 1.8.9 | `ps4-1.8.9-preview.1` | Superseded | Corrected black-picture hotfix: artwork epoch guard |
| 1.8.8 | `ps4-1.8.8-preview.1` | Superseded | Bounded artwork cache and playback lease (black-picture candidate fix) |
| 1.8.7 | `ps4-1.8.7-preview.1` | **Rollback (newest)** | No catalogue caps, provider-neutral Discover/Search, per-profile policy, screensaver preview |
| 1.8.6 | `ps4-1.8.6-preview.1` | Superseded | Every permitted library on Home, six screensaver modes |
| 1.8.5 | `ps4-1.8.5-preview.1` | **Do not use** | Home categories; start of the black-video regression |
| 1.8.4 | `ps4-1.8.4-preview.1` | **Rollback (last owner-confirmed playback)** | Native playback routing, bidirectional resolution, per-profile collections |
| 1.8.3 | `ps4-1.8.3-preview.1` | Superseded | Provider-neutral Play Best |
| 1.8.2 | `ps4-1.8.2-preview.1` | Superseded | One shared media resolver, unified Search/Library, About & Credits |
| 1.8.1 | `ps4-1.8.1-preview.1` | Superseded | Universal search, complete unification, Watch Later recovery |
| 1.8.0 | `ps4-1.8.0-preview.1` | Superseded | Selective unification, real PIN KDF, truthful failures |
| 1.7.0 | `ps4-1.7.0-preview.1` | Superseded | Jellyfin libraries, collapsible rail, per-profile controls, failure diagnostics |
| 1.6.3 | `ps4-1.6.3-preview.1` | Superseded | Credential-hygiene patch |
| 1.6.2 | `ps4-1.6.2-preview.1` | Superseded | Follow-up over 1.6.1: data-folder permissions and Options behaviour |
| 1.6.1 | `ps4-1.6.1-preview.1` | Superseded | Own data folder with one-time migration, new keyboard, Jellyfin session fix |
| 1.6.0 | `ps4-1.6.0-preview.1` | Superseded, known-bad | First package with title `PRSM00001`; Jellyfin device login succeeded but every library request was refused |
| 1.5.0 | `ps4-1.5.0-preview.2` | Superseded | Native Jellyfin and the Back fix (`preview.1` had Settings/rail defects) |
| 1.4.0 | `ps4-1.4.0-preview.2` | Superseded | Prism rebrand; accepted by the owner on GoldHEN 14.02 (`preview.1` had a red publish check) |
| 1.3.0 | `ps4-1.3.0-preview.1` | Superseded | Profile picker, cinematic Home, left rail |

Older Catalog Stream packages (1.2.0 Preview 1–3) predate Prism's own title and
are recorded in [`../HISTORY.md`](../HISTORY.md).

## Adding a release note

1. Create `docs/releases/<VERSION>.md` describing the change, what was verified,
   what was not, and the rollback target. CI appends it to the release body.
2. Set `VERSION` and run `python3 tools/check_version.py`.
3. Publish through `.github/workflows/build.yml` (tag or `release_tag`).
4. After the release succeeds, append the line to `package-history.txt` with the
   published filename and SHA256, and update the status table above.
