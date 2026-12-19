# Building Prism

This repository builds three things:

- the PS4 package (OpenOrbis homebrew);
- a desktop build of the same code, for development;
- a Nintendo Switch homebrew `.nro` (devkitA64, phase 1: draws, no video yet).

## PS4 package (Docker, recommended)

Requirements: Linux x86-64 with Docker or Podman, and an internet connection.

```sh
./build.sh ps4
```

The result is `build_ps4/prism-ps4-<version>.pkg`. The first run builds the
build image and FFmpeg, which takes about 10 minutes. FFmpeg is cached in
`ffmpeg_ps4/` and reused after that.

### Pinned versions

| Component | Version | Verified by |
|---|---|---|
| Base image | Ubuntu 24.04 (clang/lld/llvm 18, nasm) | apt |
| OpenOrbis PS4 toolchain | v0.5.4 `toolchain-llvm-18.tar.gz` | sha256 in `tools/docker/Dockerfile` |
| OpenSSL 1.1 (needed by PkgTool.Core) | `libssl1.1_1.1.1f-1ubuntu2.24` | sha256 in `tools/docker/Dockerfile` |
| FFmpeg | 7.1, LGPL, static, only the parts the app uses | sha256 in `tools/build_ffmpeg_ps4.sh` |
| HarfBuzz | 14.6.0, MIT, static, core only | sha256 in `tools/build_harfbuzz_ps4.sh` |

## PS4 package without Docker (Linux)

Requirements:

- **OpenOrbis toolchain:** v0.5.4 (`toolchain-llvm-18.tar.gz` from
  https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases). Set
  `OO_PS4_TOOLCHAIN` to its `PS4Toolchain` folder.
- **LLVM:** clang, lld and llvm (llvm-ar etc.), version 18 or newer.
- **Build tools:** `make`, `nasm`, `curl`.
- **OpenSSL 1.1 libraries:** needed by `PkgTool.Core`. On Arch, install
  `openssl-1.1`.

```sh
export OO_PS4_TOOLCHAIN=/path/to/OpenOrbis/PS4Toolchain
./build.sh ps4 --local
```

`tools/check_sources.py` runs in CI before both builds and fails if
`CMakeLists.txt` and `Makefile.ps4` disagree about a shared source file; run it
yourself after adding a `.cpp`.

This runs `tools/build_ffmpeg_ps4.sh` and `tools/build_harfbuzz_ps4.sh` once,
then `make -f Makefile.ps4`. It finishes by validating the package with the
toolchain's own `PkgTool.Core pkg_validate` and writing
`build_ps4/SHA256SUMS.txt`, so a broken package is never mistaken for a
release. `make -f Makefile.ps4 validate` repeats that on an existing build.

## Versions and releases

The version lives in `VERSION` (`major.minor.patch`). It's shown in
Settings, and the PS4 package's version is derived from it (`01.00` for
1.0.x).

**Version policy (enforced).** `make -f Makefile.ps4 check-version` — run by
`build.sh` and by the workflow — calls `tools/check_version.py`, which requires:

- `VERSION` is `MAJOR.MINOR.PATCH` and the package is
  `prism-ps4-<VERSION>.pkg`;
- APP_VER is `MM.mm` from MAJOR.MINOR, so a new MAJOR.MINOR is what makes the
  console accept a package as an update of `PRSM00001`;
- the new version is not older than the last line of
  `docs/releases/package-history.txt`; rebuilding the exact published version is
  allowed for a re-run, and a patch bump over it keeps the APP_VER and is
  reinstalled over the same title;
- `docs/releases/<version>.md` exists, because the workflow appends it to the
  release notes.

Append one line to `docs/releases/package-history.txt` for every published
package (`version  app_ver  filename  sha256`) and never edit a published line:
it is the record of a shipped asset.

GitHub Actions (`.github/workflows/build.yml`) is the release pipeline; it
runs on pushes to `main` and to agent branches (`freebuff/**`), on `ps4-alpha-*` and `ps4-beta-*` tags,
on pull requests (so any other temporary branch is checked before it lands)
and on manual dispatch. Every run builds the PS4 package inside the pinned
Docker image, validates it with `PkgTool.Core pkg_validate`, checks that
the title and content IDs are still `PRSM00001` and
`IV0000-PRSM00001_00-PRISMPS4CLIENT01` (and never Catalog Stream's
`CSTV12642`), and uploads the package and
`SHA256SUMS.txt` as the `prism-ps4-<version>` artifact (kept 90 days). It also
rejects a package whose `eboot.bin` contains the demo-session fixture strings,
so development data cannot ship. A
second job builds the desktop app and runs the unit tests. FFmpeg and HarfBuzz
are cached, so a warm run packages in a few minutes.

Work that only needs a testable build needs no tag: push to `main`, then
download the artifact from the run.

To publish a numbered prerelease, push a channel tag or dispatch the build on `main`. For example, the command for Alpha 1.2.1 was:

```sh
gh workflow run build.yml --ref main -f release_tag=ps4-alpha-1.2.1
```

Use the next unused public version. Beta numbering starts at `ps4-beta-1.0.1`. The PS4 install version still comes from `VERSION`. After validation, the workflow names the published file for its channel, generates its checksum, then downloads the asset and verifies it. Write release-specific notes in `docs/releases/<tag>.md`. The workflow uses the internal version's changelog when the tag has no notes.

### Screenshots

`.github/workflows/screenshots.yml` builds the developer app, runs it under
Xvfb with Mesa's software renderer, drives the tabs with `STREMIO_PS4_SCRIPT`
and uploads the PNGs as the `screenshots` artifact. It is manual only (Actions
→ Screenshots → Run workflow, or `gh workflow run screenshots.yml --ref main`).
GitHub only offers a workflow for manual dispatch once its file exists on the
default branch, which is `main`; the run renders whichever ref it is
dispatched with.

To release a stable version:

1. Update `VERSION`, add `docs/releases/<version>.md`, append the new line to
   `docs/releases/package-history.txt` after the package is published, then
   commit on `main`.
2. Tag the commit you want to release (the latest on `main`) and push the
   tag:

   ```sh
   git checkout main && git pull
   git tag v1.8.18
   git push origin v1.8.18
   ```

## Desktop build

Packages needed:

| Distribution | Packages |
|---|---|
| Arch | `cmake sdl2 mesa freetype2 harfbuzz curl ffmpeg` |
| Ubuntu | `cmake g++ pkg-config libsdl2-dev libgles-dev libfreetype-dev libharfbuzz-dev libcurl4-openssl-dev libavformat-dev libavcodec-dev libswscale-dev libswresample-dev libavutil-dev` |

```sh
./build.sh desktop
build/stremio_ps4
```

| Action | Keys |
|---|---|
| Move | Arrows |
| Select | Enter / Space |
| Back | Esc / Backspace |
| Switch tabs | Q / E (L1 / R1) |
| Add to / remove from library | T (△) |

The window size can be changed with `STREMIO_PS4_WINDOW=WxH`. Set
`STREMIO_PS4_DATA=<dir>` to use another data folder instead of
`~/.local/share/stremio_ps4`.

### Tests

```sh
./build.sh test
```

The unit tests (`tests/`) need no window, network or console, and run in CI
on every push. They cover:

- JSON, subtitle (SRT/WebVTT) and add-on model parsing.
- The SSE2 YUV → RGBA conversion, checked against the scalar reference.
- The torrent engine's building blocks: SHA-1 (RFC 3174 vectors), bencode
  and magnet links.
- The Stremio facade, run against a fake API and fake add-ons
  (`tests/fakes.cpp`): session, library and add-on sync, the board,
  new-episode notifications, Continue watching, search, signing out when the
  key is revoked, and the player's watch-progress rules.

`build/stremio_ps4_tests <name>` runs only the tests whose name contains
`<name>`; `TEST_VERBOSE=1` shows the app's log.

### Developer tools

`./build.sh desktop --dev`, or CMake with `-DSTREMIO_DEV=ON`, adds tools that
are never part of the PS4 package:

| Tool | How |
|---|---|
| Demo session: sample library, nothing written to any account | `STREMIO_PS4_DEMO=1` |
| Extra add-ons on top of the account's | `STREMIO_PS4_DEMO_ADDONS=<manifest-url>,…` |
| Scripted runs with screenshots | `STREMIO_PS4_SCRIPT="wait 300; r1; wait 30; shot /tmp/s.png; quit"` |
| An fps and draw-call counter | on by default in these builds |

Every desktop build also has `build/torrent_fetch`, which streams one file
of a magnet link through the torrent engine and reports the time to the file
list, the first byte, the speed and a seek's delay:

```sh
build/torrent_fetch 'magnet:?xt=urn:btih:…' [MiB to read] [seek fraction] [pace MB/s]
```

With a pace it reads no faster than a player would, so the engine's
readahead behaves as during playback.

## Switch build

The Switch build produces `build_switch/dist/prism.nro` and `build_switch/dist/assets/`.
It needs devkitPro with devkitA64, libnx and the SDL2, Mesa, FreeType, HarfBuzz,
libcurl, mbedTLS, zlib and libwebp portlibs:

```sh
./build.sh switch        # or: make -f Makefile.switch -j"$(nproc)"
```

CI (`.github/workflows/switch.yml`) builds it in the `devkitpro/devkita64` image
and uploads the SD card folder. Copy `prism.nro` and `assets/` to
`sdmc:/switch/prism/`. Start it with a title override (hold `R` on a game) for
about 3.2 GB of RAM; the Album's homebrew menu gives applet mode, about 425 MB.
[docs/SWITCH.md](docs/SWITCH.md) has the layout, the memory modes and what the
port still needs.

## Debugging on the console

- **App log:** `/data/prism_ps4.log`. Every line is flushed immediately, so it
  survives crashes.
- **Kernel log:** `nc <ps4-ip> 3232`, served by GoldHEN. Crash reports
  there show the exception, the thread name and the loaded system modules.
- **System libraries:** `curl -Q DECRYPT ftp://<ps4-ip>:2121/system/common/lib/X.sprx`
  downloads a system library decrypted, so you can read its imports.
- **Data folder:** `/data/prism_ps4/` holds the session, profiles, Jellyfin
  connections, the remembered subtitle and audio languages, and the video
  player choice from Settings (`player.cfg`). 1.6.1 and later keep it at mode
  `0700`; the legacy `/data/catalog_stream_ps4/` is only read once, during the
  first-launch copy.

[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) explains how the app is built
and the PS4 pitfalls it works around.

## Folder layout

| Path | Contents |
|---|---|
| `src/core` | Stremio logic: API, library, add-ons, player rules, access policy, JSON, subtitles |
| `src/providers` | Native Jellyfin client and the versioned connection store |
| `src/net` | HTTP (curl / libSceHttp), images, the byte sources video is read from (parallel range reader for HTTP) |
| `src/torrent` | Torrent engine: trackers, DHT, peer wire, piece picking, memory cache |
| `src/render` | OpenGL ES 2 renderer, FreeType fonts with fallbacks, HarfBuzz shaping, bidi |
| `src/ui` | Screens (sign-in, Home, Search, Library, Settings, details, player), theme tokens, shared components |
| `src/video` | Players: FFmpeg (default), AvPlayer (PS4 hardware), YUV conversion |
| `src/platform` | PS4 (Piglet, pad, kernel), desktop (SDL2) and Switch (SDL2 + GLES2, libnx) back-ends |
| `assets` | Inter fonts; Noto fonts for other scripts; `switch-icon.jpg` for the `.nro` |
| `sce_sys` | Package icon |
| `third_party/stb` | stb_image, stb_image_write |
| `third_party/harfbuzz` | HarfBuzz licence (the source is fetched by `tools/build_harfbuzz_ps4.sh`) |
| `third_party/fonttools` | fontTools licence (`tools/otf2ttf.py` is adapted from it) |
| `tests` | Unit tests, fake platform / HTTP layers |
| `tools` | FFmpeg and HarfBuzz build scripts, CJK font converter, Docker build image, `torrent_fetch` |
| `docs` | Architecture, design, roadmap, release notes and their history |

## Licences of bundled components

Prism itself is licensed under the GNU GPL v3.0 ([LICENSE](LICENSE)).

- **FFmpeg** is built as LGPL 2.1 (no GPL parts) and linked statically. The
  LGPL 2.1 is compatible with the GPL v3.0. Publishing the complete source
  of the app, as this repository does, also covers FFmpeg's relinking
  requirement. `tools/build_ffmpeg_ps4.sh` fetches FFmpeg's source.
- **HarfBuzz** ([harfbuzz.github.io](https://harfbuzz.github.io)): text
  shaping, linked statically. MIT ("Old MIT") licence, Copyright © the
  HarfBuzz authors (Behdad Esfahbod, Google, Red Hat and others; full list
  in `third_party/harfbuzz/COPYING`). `tools/build_harfbuzz_ps4.sh` fetches
  its source; desktop builds use the system library.
- **Inter fonts:** SIL Open Font License (`assets/fonts/Inter-LICENSE.txt`).
- **Noto fonts** ([notofonts](https://github.com/notofonts),
  [noto-cjk](https://github.com/notofonts/noto-cjk)): fallback fonts for
  Arabic, Hebrew, Indic, Thai, CJK and other scripts, unmodified except
  Noto Sans CJK, converted to TrueType outlines and stripped of unreachable
  glyphs by `tools/otf2ttf.py`, because the PS4's FreeType (2.5.1) can't
  render CFF fonts nor open a TrueType font of 65535 glyphs. SIL Open Font License,
  Copyright © The Noto Project Authors; Noto Sans CJK Copyright © 2014-2021
  Adobe (`assets/fonts/Noto-LICENSE.txt`).
- **fontTools** ([fonttools](https://github.com/fonttools/fonttools)):
  `tools/otf2ttf.py` is adapted from its `Snippets/otf2ttf.py`. MIT,
  Copyright © 2017 Just van Rossum (`third_party/fonttools/LICENSE`).
- **stb:** public domain / MIT.
- **stremio-core:** the library, add-on and player-progress logic in
  `src/core` is ported from [stremio-core](https://github.com/Stremio/stremio-core),
  MIT, Copyright © 2019 SmartCode OOD
  (`third_party/stremio-core/LICENSE.md`).


## Native provider tests

The Jellyfin client is covered twice:

- **Unit tests** (`tests/test_providers.cpp`, part of `ctest`): URL
  normalising, the connection store (round trip, atomic save, corrupt file,
  independent ids, rail filtering), API parsing and the exact request shapes.
- **Live HTTP test** (`jellyfin_live`) against a local mock server, exercising
  sign-in, rejection, libraries, paging, episodes, playback negotiation and
  progress over real libcurl:

      python3 tools/mock_jellyfin.py 8096 &
      python3 tools/mock_jellyfin.py 8097 --token other-token --name "Mock Two" &
      ./build/jellyfin_live http://127.0.0.1:8096 http://127.0.0.1:8097

  With the second URL the test also covers two independent servers: separate
  tokens, a token refused by the other server, and stable ids when both
  servers share a display name. CI runs this in the desktop job. The mock also stands in for a real server
  when rendering provider screenshots (`tools/demo_addon.py` for Stremio,
  `tools/mock_jellyfin.py` for Jellyfin).
