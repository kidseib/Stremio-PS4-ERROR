# Prism - Unofficial Stremio client

<img src="sce_sys/icon0.png" alt="Prism icon" width="160">

Prism is an unofficial, native [Stremio](https://www.stremio.com) client for
jailbroken PlayStation 4 consoles. It's designed for the TV and the
DualShock 4, and plays the streams from your Stremio add-ons on the console
itself.

It was called Catalog Stream until 1.4.0. Through 1.5.0 the package reused
Catalog Stream's console title, so installing it replaced that app. From 1.6.0
Prism has its own title, `PRSM00001`, and installs beside Catalog Stream and
older Prism builds. Through 1.6.0 it shared `/data/catalog_stream_ps4/`; from
1.6.1 it owns `/data/prism_ps4/` and copies your sign-in, profiles, Jellyfin
connections and settings there once on first launch, leaving the old folder
untouched.

## Current preview

[**PS4 1.7.0 Preview 1**](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.7.0-preview.1) —
`prism-ps4-1.7.0.pkg` (39,845,888 bytes), title ID `PRSM00001`, APP_VER `01.07`,
SHA256 `c7596247ae670526d20d80f97b29e0c717741535bc6be85b6895a3dc6f76325e` (built from `ad40394` by run [47262174016](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47262174016),
which validated the package, ran 114 unit and the live Jellyfin checks, and
re-checked the public download against that checksum). It fixes Jellyfin library discovery: mixed
`CollectionType` libraries were fetched and then dropped, so each server looked
like it only had its main category, and the rail swallowed L1/R1 before the
page could change library. Each server now has a Home with a real *Continue
watching* row and a *Recently added* row per library, chips with the server's
own library names, and a full grid from Options. The rail collapses to icons
while browsing and expands with labels when focused (Auto/Expanded/Collapsed in
Settings), with content bounds, columns and poster sizes following it.
Settings → **This profile** now hides or blocks destinations and services per
profile, enforces blocked ones, and guards the controls with a parent PIN that
is stored only as a fingerprint. Stream failures are classified (dead torrent vs
add-on vs peers vs decoder vs network) and the diagnostics snapshot carries the
stage counts.

[Provider home](docs/screenshots/provider-home.png) ·
[Library grid](docs/screenshots/provider-grid.png) ·
[Profile controls](docs/screenshots/profile-controls.png) ·
[Focused rail](docs/screenshots/rail-focused.png) ·
[130% scale](docs/screenshots/provider-home-130.png)

**1.7.0 has not run on a PS4 or a real Jellyfin server.** It is built and
validated in CI, and the desktop build runs these screens against the mock
server; the console checklist in the release notes is the honest next step. The
previous hardware result stands: 1.4.0 works on a real PS4 (GoldHEN 14.02), and
1.3.0 Preview 1 is the detailed tested rollback package.

The package is built and validated by GitHub Actions on every release. The
owner reports **1.4.0 works on a real PS4 on GoldHEN 14.02**; the detailed
console results below are from
[1.3.0 Preview 1](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.3.0-preview.1),
which remains the tested rollback package. The 1.6.0 Jellyfin failure was
reported from the owner's console, but 1.6.3 itself and the 1.6.0 home-screen
entry have not been checked on one.

Screens rendered from this source (demo session, not a mockup):
[Home](docs/screenshots/home-hero.png),
[scrolled Home](docs/screenshots/home-collapsed.png),
[details](docs/screenshots/details.png),
[ranked sources](docs/screenshots/sources.png),
[profile picker](docs/screenshots/profiles.png),
[search](docs/screenshots/search.png),
[library](docs/screenshots/library.png),
[settings](docs/screenshots/settings.png).

## Features

- **Profile-first startup:** the app opens on "Who's watching?" with the
  profiles from your Stremio account. A locked profile asks for its four-digit
  PIN and is never skipped. *Remember last profile* (off by default) can sign
  you in on launch; a locked profile still asks for the PIN.
- **Cinematic Home:** the focused title's own backdrop fills the whole screen
  behind the rail, hero and rows, with cool scrims instead of a separate image
  panel. The hero carries its IMDb rating, year, runtime, genres, two lines of
  synopsis and watch progress, and folds to a glass title band as you browse
  deeper. Seven posters per row, per-row focus memory.
- **Play Best and ranked sources:** one action starts the best source this PS4
  can actually play, chosen from codec/container/audio support, resolution,
  transport, HDR and this profile's own playback history. Every source is
  labelled **Best Match**, **Compatible**, **May Stutter**, **Unknown** or
  **Unsupported** with a short reason; only confidently unsupported ones are
  hidden, behind a visible count and a Show All toggle. If nothing is credible,
  Play Best says why and leaves the ranked list in focus rather than guessing.
- **Liquid-glass theme:** ink-navy canvas, translucent surfaces with lit edges,
  and cyan/violet light over the artwork, with larger type for a 10-foot view.
- **Left navigation rail:** Home, Discover, Search, Library and Settings, then
  a **CONNECTED** section with one shortcut per connected service, then your
  profile. Circle/B from any page focuses and expands the rail without losing
  the selected card, the scroll position or the artwork behind it.
- **Native Jellyfin (no add-on, no companion PC):** Settings → Connected
  services signs in to a Jellyfin server you already own and lists its
  libraries, movies and series, their artwork and episodes with resume
  positions. Playing uses a direct source negotiated with that server, in
  Prism's own player, and reports watch progress back to the server that was
  played. Multiple independent servers are supported: one stable connection
  each, with its own label, rail shortcut and credentials.
- **Provider-independent:** a Jellyfin connection never changes your Stremio
  account, Board, library or progress, and nothing is merged or aggregated
  unless you ask for it (unification is not in this release).
- **No Stremio account needed for Jellyfin:** the sign-in screen offers
  *Connect a media server* — add a Jellyfin server, press Cross on it and
  browse and play its libraries. Back returns to the connection list. A full
  local-profile system with per-profile preferences is not in this release.
- **Sign in with a QR code:** scan it with a phone that's logged in to
  Stremio. No typing on the TV.
- **Home:**
  - Continue watching, with progress and new-episode badges.
  - Rows from your add-on catalogues.
  - Reads the active Stremio user's Board visibility, order, and custom names when available.
- **Discover:** browse any add-on catalogue as a poster grid, loading more
  titles as you scroll. □ opens the filters: type, catalogue and genre (or
  year).
- **Search** across all your add-ons, with an on-screen keyboard and a results
  panel that says where you are (typing, searching, or nothing found).
- **Library:** everything in your Stremio library as a poster grid, filtered
  by type and sorted by recently watched, name or most watched. Add or
  remove titles from their details page with △.
- **Details:** description, seasons and episodes, and every stream your
  add-ons offer, with a filter to show one add-on's streams at a time.
  Torrent streams from Torrentio show their size and seeders, coloured by
  how quickly they are likely to start (green 15+, amber 5–14, red under 5).
- **Torrent streams play on the console itself,** with no streaming server
  or PC. A built-in engine downloads the pieces in playback order into
  memory, and shows its progress (peers, speed) while loading.
- **Player:**
  - Plays MKV and MP4, H.264, HEVC (including 10-bit), AAC, AC3/E-AC3, DTS
    and more. Decoding is done in software with FFmpeg, and it handles
    1080p.
  - Subtitles embedded in the video (text and Blu-ray/DVD image subtitles)
    or from subtitle add-ons such as OpenSubtitles, grouped into one tab
    per language.
  - Audio track selection.
  - Aspect ratio modes: Fit, Fill (crops to fill the screen), Stretch, and
    forced 16:9, 4:3 or 21:9.
  - Remembers your subtitle and audio languages and the aspect ratio.
- **Adjustable UI scale** (80–130%) in Settings, applied as you change it.
- **Synced with your account:** watch progress is saved to your Stremio
  library, so you can continue on any device.

See [Preview 2 testing and diagnostics](docs/PREVIEW_2.md) for Board sync,
profile selection, playback ratings and the separate PS4 installation.

## Requirements

- A PS4 or PS4 Pro running [GoldHEN](https://github.com/GoldHEN/GoldHEN).
  Tested on a PS4 Slim with FW 11.02.
- A Stremio account with add-ons that provide **torrent streams** (e.g.
  Torrentio) or **direct (HTTP/HTTPS) streams** (e.g. a debrid service).

## Installing

1. Download `prism-ps4-<version>.pkg` from the
   [releases](../../releases), or [build it yourself](BUILDING.md). Check it
   against the `SHA256SUMS.txt` published with it.
2. Copy it to the console, for example with GoldHEN's FTP server, into
   `/data/pkg/`.
3. Install it with GoldHEN's Package Installer, then launch **Prism** from the
   home screen. From 1.6.0 it appears as its own title beside Catalog Stream.
4. Pick a profile, or scan the QR code if you are not signed in yet.

## Controls

| Button | Action |
|---|---|
| D-pad | Move |
| × | Select / play-pause |
| ○ | Back: dismiss a menu, pop a page, or focus the rail (never quits from the rail) |
| L1 / R1 | Previous / next tab (Home, Discover, Search, Library, Settings); on a details page, the add-on filter; in Audio & subtitles, the subtitle language |
| ◀ ▶ (in the player) | Seek 10 s (presses add up) |
| ▲ (in the player) | Audio & subtitles |
| △ (in the player) | Aspect ratio |
| □ (in Discover) | Filters |
| □ (on Home) | Refresh Board preferences, add-ons, and library |
| ◀ ▶ (on Settings' UI scale) | Smaller / larger; × resets to 100% |

## Limitations

- **Torrents are download-only:** the app never uploads or seeds. Pieces
  are kept in memory (about 200 MB at most), not on disk, so going back
  more than a few seconds, or to a part watched long ago, downloads it
  again. Torrents with few reachable peers can take 10–20 s to start.
- **Native Jellyfin is direct-play first.** Prism asks the server for a direct
  source and plays it; server transcoding / HLS is not routed through its byte
  reader yet, so a server that offers only a transcode says so instead of
  quietly failing. Provider search, favourites and unified views are not in
  this release.
- **Seeders and size only show for Torrentio.** The app reads them from the
  stats line Torrentio adds to each stream; streams from other add-ons show
  their own text, without the badge.
- **YouTube and external links** aren't supported. Streams that can't be
  played are listed but greyed out.
- **Non-Latin subtitles** (Arabic, Hebrew, Persian, Chinese, Japanese,
  Korean, Hindi and other Indic scripts, Thai...) are drawn with bundled Noto
  fonts and shaped with HarfBuzz. Files in legacy encodings are converted
  using the subtitle's language. Styling (ASS colours, positions) isn't kept.

What's planned next is in [docs/ROADMAP.md](docs/ROADMAP.md).

## Building

See [BUILDING.md](BUILDING.md). `./build.sh ps4` builds the package
reproducibly in Docker. The technical background is in
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Contributing

Bug reports and pull requests are welcome; see
[CONTRIBUTING.md](CONTRIBUTING.md).

## License

Stremio PS4 is free software, licensed under the
[GNU General Public License v3.0](LICENSE). It bundles FFmpeg (LGPL 2.1),
HarfBuzz (MIT), the Inter and Noto fonts (SIL Open Font License) and stb
(public domain), and parts of
its logic are ported from stremio-core (MIT, © 2019 SmartCode OOD); see
[BUILDING.md](BUILDING.md#licences-of-bundled-components).

## Disclaimer

This project is not affiliated with, endorsed or sponsored by Stremio (Smart
Code OOD) or Sony Interactive Entertainment. "Stremio" is a trademark of
Smart Code OOD; "PlayStation", "PS4" and the PlayStation button symbols are
trademarks of Sony Interactive Entertainment Inc. They are used only to
describe what this app works with.

Stremio PS4 is homebrew for jailbroken consoles. Running it is at your own
risk. It uses Stremio's public API and add-on protocol, and it doesn't host
or provide any content. What you watch comes from the add-ons you install.
