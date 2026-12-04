# Prism — unofficial Stremio client for PS4

<img src="sce_sys/icon0.png" alt="Prism icon" width="160">

Prism is an unofficial, native [Stremio](https://www.stremio.com) client for
jailbroken PlayStation 4 consoles. It is built for a TV and a DualShock 4, and
plays the streams from your Stremio add-ons — plus direct streams from your own
Jellyfin server — on the console itself, with no companion PC.

Prism grew out of Catalog Stream (upstream
[Navinas3460/Stremio-PS4](https://github.com/Navinas3460/Stremio-PS4), GPLv3).
From 1.6.0 it has its own console title, `PRSM00001`, so it installs beside
Catalog Stream and older builds. From 1.6.1 it owns `/data/prism_ps4/` and
copies the old session, profiles, Jellyfin connections and settings there once,
leaving the old folder untouched.

## Current preview

[**PS4 1.8.17 Preview 1**](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.8.17-preview.1)
— `prism-ps4-1.8.17.pkg`, title ID `PRSM00001`, APP_VER `01.08`,
40,304,640 bytes, SHA256
`44df33aff5b7f45b4d1d1d390efaaad7814b8577fa612d9e0a33c50e7317f318`.

This is the 1.8.13 player-recovery baseline plus the 1.8.14–1.8.17 integration
and policy work: a dedicated Stremio hub beside connected services,
provider-neutral Discover entry tiles, one shared **All sources** action,
progressive Jellyfin search, cached screens that react to profile-policy
changes, and server search that enforces profile library, service and age
rules. 1.8.15 and 1.8.16 are superseded by 1.8.17.

**Not confirmed on PS4 hardware.** Discover is still a Stremio catalog grid with
provider-neutral tiles rather than an aggregate native-library grid; the open
items are in [ROADMAP.md](docs/ROADMAP.md), and the playback situation is in
[HANDOFF.md](HANDOFF.md).

`develop` carries post-1.8.17 repository maintenance (documentation, build
hygiene, dead-code and brand-string cleanup). No newer package has been
published; download the release above, not a branch build.

## Screenshots

| | |
|---|---|
| ![Cinematic Home](docs/screenshots/home-hero.png) | ![Discover](docs/screenshots/discover.png) |
| Home: the focused title's backdrop, metadata and rows | Discover: any add-on catalogue as a poster grid |
| ![Details](docs/screenshots/details.png) | ![Ranked sources](docs/screenshots/sources.png) |
| Details: synopsis, seasons, episodes and actions | Every source, ranked and labelled with the reason |
| ![Search](docs/screenshots/search.png) | ![Library](docs/screenshots/library.png) |
| Search across your add-ons, with a visible state | Library: everything you saved, filtered and sorted |

More screens, including Jellyfin, profiles and screensavers, are in
[`docs/screenshots/`](docs/screenshots/). They are historical documentation,
not renders of every build; see [HANDOFF.md](HANDOFF.md) for what has been
verified.

## Features

- **Profile-first startup.** The app opens on “Who's watching?” with the
  profiles from your Stremio account. A locked profile asks for its four-digit
  PIN and is never skipped. *Remember last profile* (off by default) signs you
  in on launch; a locked profile still asks for the PIN. Per-profile access
  policy can block services, libraries, age ratings and unrated titles.
- **Cinematic Home.** The focused title's own backdrop fills the screen behind
  the rail, hero and rows, with cool scrims instead of a separate image panel.
  The hero carries its IMDb rating, year, runtime, genres, synopsis and watch
  progress, and folds to a glass title band as you browse deeper. Seven posters
  per row, per-row focus memory.
- **Play Best and ranked sources.** One action starts the best source this PS4
  can play, chosen from codec/container/audio support, resolution, transport,
  HDR and this profile's playback history. Every source is labelled **Best
  Match**, **Compatible**, **May Stutter**, **Unknown** or **Unsupported** with
  a short reason; only confidently unsupported ones are hidden, behind a
  visible count and a Show All toggle.
- **Liquid-glass theme.** Ink-navy canvas, translucent surfaces with lit edges,
  and cyan/violet light over the artwork, with larger type for a 10-foot view.
- **Left navigation rail.** Home, Discover, Search, Library and Settings, then a
  **CONNECTED** section with one shortcut per connected service, then your
  profile. Circle/B focuses and expands the rail without losing the selected
  card, the scroll position or the artwork behind it.
- **Native Jellyfin, no add-on or companion PC.** Settings → Connected services
  signs in to a Jellyfin server you own and lists its libraries, movies, series,
  artwork and episodes with resume positions. Playback uses a direct source
  negotiated with that server, in Prism's player, and reports progress to the
  server that was played. Multiple independent servers are supported, each with
  its own label, rail shortcut and credentials.
- **Provider-independent.** A Jellyfin connection never changes your Stremio
  account, Board, library or progress, and nothing is merged unless you ask.
- **Sign in with a QR code.** Scan it with a phone that is logged in to Stremio.
- **Home rows** from your add-on catalogues, following the active account's
  Board visibility, order and custom names, plus Continue watching with
  progress and new-episode badges.
- **Discover** browses any add-on catalogue as a poster grid, loading more as
  you scroll; □ opens type, catalogue and genre (or year) filters.
- **Search** across all your add-ons with an on-screen keyboard and a results
  panel that says where it is (typing, searching, or nothing found).
- **Library** shows everything you saved, filtered by type and sorted by
  recently watched, name or most watched; △ adds or removes a title.
- **Details** with description, seasons and episodes, and every stream your
  add-ons offer, filterable to one add-on at a time. Torrentio streams show
  size and seeders, coloured by how quickly they are likely to start.
- **Torrents play on the console itself**, with no streaming server or PC. A
  built-in engine downloads pieces in playback order into memory and shows
  peers and speed while loading. It never uploads or seeds.
- **Player:** MKV and MP4, H.264, HEVC (including 10-bit), AAC, AC3/E-AC3, DTS
  and more, decoded in software with FFmpeg at up to 1080p; embedded text and
  Blu-ray/DVD image subtitles or subtitle add-ons, grouped by language; audio
  track selection; Fit/Fill/Stretch/forced-aspect modes; remembered subtitle,
  audio and aspect choices; non-Latin subtitles shaped with HarfBuzz.
- **Adjustable UI scale** (80–130%) in Settings, applied as you change it.
- **Synced with your account:** progress is saved to your Stremio library so
  you can continue on any device.

## Requirements

- A PS4 or PS4 Pro running [GoldHEN](https://github.com/GoldHEN/GoldHEN).
  Originally developed and tested on a PS4 Slim with FW 11.02; the 1.8.x line
  still needs console re-verification (see [HANDOFF.md](HANDOFF.md)).
- A Stremio account with add-ons that provide **torrent streams** (e.g.
  Torrentio) or **direct (HTTP/HTTPS) streams** (e.g. a debrid service), or a
  Jellyfin server you can reach from the console.

## Installing

1. Download `prism-ps4-<version>.pkg` from the
   [releases](https://github.com/kidseib/Stremio-PS4-ERROR/releases), or
   [build it yourself](BUILDING.md). Check it
   against the `SHA256SUMS.txt` published with it.
2. Copy it to the console, for example with GoldHEN's FTP server, into
   `/data/pkg/`.
3. Install it with GoldHEN's Package Installer, then launch **Prism** from the
   home screen. It appears as its own title beside Catalog Stream.
4. Pick a profile, or scan the QR code if you are not signed in yet.

Keep the previous package on the console: if a build regresses, reinstall the
last one that worked. 1.8.7 and 1.8.4 are the recommended rollbacks; see
[HANDOFF.md](HANDOFF.md).

## Controls

| Button | Action |
|---|---|
| D-pad | Move |
| × | Select / play-pause |
| ○ | Back: dismiss a menu, pop a page, or focus the rail (never quits from the rail) |
| L1 / R1 | Previous / next tab; on details, the add-on filter; in Audio & subtitles, the subtitle language |
| ◀ ▶ (in the player) | Seek 10 s (presses add up) |
| ▲ (in the player) | Audio & subtitles |
| △ (in the player) | Aspect ratio |
| □ (in Discover) | Filters |
| □ (on Home) | Refresh Board preferences, add-ons and library |
| ◀ ▶ (on Settings' UI scale) | Smaller / larger; × resets to 100% |

## Limitations

- **Torrents are download-only:** the app never uploads or seeds. Pieces stay
  in memory (about 200 MB at most), not on disk, so going back more than a few
  seconds re-downloads. Torrents with few reachable peers can take 10–20 s to
  start.
- **Native Jellyfin is direct-play first.** Prism asks for a direct source and
  plays it; server transcoding/HLS is not routed through its byte reader, so a
  server that offers only a transcode says so instead of failing quietly.
- **Discover is not aggregated yet:** Jellyfin libraries appear as entry tiles,
  not merged catalog rows.
- **Search keeps loaded server pages in memory** and does not page Stremio
  add-on results.
- **Seeders and size only show for Torrentio.** Other add-ons show their own
  stream text without the badge.
- **YouTube and external links** are not supported; unplayable streams are
  listed but greyed out.
- **Subtitles:** styling (ASS colours, positions) is not kept; legacy encodings
  are converted using the subtitle's language.
- **Not hardware-verified:** see [HANDOFF.md](HANDOFF.md) for the open console
  checks, including the intermittent black-screen report.

What is planned next is in [ROADMAP.md](docs/ROADMAP.md).

## Building and project docs

`./build.sh ps4` builds the package reproducibly in Docker; `./build.sh desktop`
builds the development app. See [BUILDING.md](BUILDING.md) for both, the tests
and the bundled licences.

| Document | Contents |
|---|---|
| [HANDOFF.md](HANDOFF.md) | Current checkpoint, verified status, known bugs, next priorities |
| [ROADMAP.md](docs/ROADMAP.md) | Completed, partial and outstanding work |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Layers, video, torrents, network safety, PS4 pitfalls |
| [docs/HISTORY.md](docs/HISTORY.md) | Dated release-by-release development archive |
| [docs/releases/](docs/releases/README.md) | Release notes and package checksums |
| [docs/MAINTENANCE.md](docs/MAINTENANCE.md) | Repository-maintenance report and branch recommendations |

## Contributing

Bug reports and pull requests are welcome; see
[CONTRIBUTING.md](CONTRIBUTING.md).

## Credits

- **Catalog Stream / Stremio-PS4** by Navinas3460, the GPLv3 native PS4 client
  Prism grew from.
- **stremio-core** (MIT, © 2019 SmartCode OOD): the library, add-on and
  player-progress logic in `src/core` is ported from it.
- **FFmpeg** (LGPL 2.1), **HarfBuzz** (MIT), **Inter** and **Noto** fonts (SIL
  Open Font License), **stb** (public domain/MIT), **fontTools** (MIT, for the
  CJK font converter). Full notices are in
  [BUILDING.md](BUILDING.md#licences-of-bundled-components).
- **Stremio** for the public API and add-on protocol; **Jellyfin** for the
  server API; **GoldHEN** and **OpenOrbis** for the homebrew platform.

## License

Prism is free software, licensed under the
[GNU General Public License v3.0](LICENSE). Contributions are accepted under the
same licence.

## Disclaimer

This project is not affiliated with, endorsed or sponsored by Stremio (Smart
Code OOD), Jellyfin or Sony Interactive Entertainment. “Stremio” is a trademark
of Smart Code OOD; “PlayStation”, “PS4” and the PlayStation button symbols are
trademarks of Sony Interactive Entertainment Inc. They are used only to
describe what this app works with.

Prism is homebrew for jailbroken consoles. Running it is at your own risk. It
uses Stremio's public API and add-on protocol and does not host or provide any
content; what you watch comes from the add-ons and servers you configure.
