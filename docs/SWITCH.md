# Prism on the Nintendo Switch

Prism builds for a modded Nintendo Switch as a homebrew `.nro`. It draws with
SDL2 and OpenGL ES 2.0, on the console's own screen and on a TV when docked.
The look, the screens, the settings and the data are the same as on the PS4 and
the desktop builds. Only the platform layer under them is new.

**Phase 1 is what exists today: the app builds and should draw. Nothing has run
on a real Switch yet.** Video is phase 2. See [What is next](#what-is-next).

## What works in phase 1

| Area | State |
|---|---|
| Build | `make -f Makefile.switch` makes `build_switch/dist/prism.nro` and `dist/assets/` |
| Window, input, audio device | New platform layer, `src/platform/platform_switch.cpp` (SDL2, GLES2, libnx) |
| Screens, theme, text, QR codes | Unchanged code, built for the console branch (`PRISM_CONSOLE`) |
| Settings, version, logins, cache | Kept under `data_dir()`; on the Switch that is `sdmc:/switch/prism/` |
| Posters | PNG and JPEG as on other builds, and WebP through libwebp |
| Text in Chinese, Japanese, Korean | Latin and other single-byte pages work; the multi-byte pages are logged as unsupported |
| Memory profile | Read at start from the applet type: applet ≈425 MB or application ≈3.2 GB |
| Video | Not in this phase. `src/video/video_player_switch.cpp` answers "not ready" |
| Torrent streaming | Built, but unusable until a decoder exists |

## Install on the SD card

Copy this layout to the root of the SD card:

```
sdmc:/switch/prism/prism.nro      the app
sdmc:/switch/prism/assets/        fonts and other large files
```

The assets are **not** inside the `.nro`. The whole `.nro` is loaded into memory
when it starts, so the fonts stay on the SD card and are read from
`sdmc:/switch/prism/assets/`. A missing `assets/` folder gives a default font
and a log line, not a crash.

The app writes its settings, cache and `prism.log` in `sdmc:/switch/prism/`.
That one folder is the whole install: delete it to reset Prism.

## Load it: applet mode against full memory

**Start it from the homebrew menu with a title override — hold `R` while you
start any installed game, and keep holding until hbmenu appears.** The homebrew
menu from the Album gives the app *applet mode*: about **425 MB** of RAM, and a
smaller share of the GPU. That is enough to draw and browse, but not enough for
video and a poster cache. A title override (or an installed forwarder) runs the
same `.nro` as an *application* with about **3.2 GB**.

Prism reads the mode at start, picks its profile from it, and shows the mode in
Settings and About. If the app feels tight, that line says which mode you are in.

## Build it

### With devkitPro's image (what CI does)

```sh
docker run --rm -v "$PWD:/src" -w /src devkitpro/devkita64:20260219 \
  make -f Makefile.switch -j"$(nproc)"
```

The image has devkitA64, libnx and the portlibs the build needs: SDL2, Mesa
EGL/GLESv2, FreeType, HarfBuzz, libcurl, mbedTLS, zlib and libwebp. Nothing else
is needed. `.github/workflows/switch.yml` runs exactly this on every push and
uploads `prism.nro` plus `assets/` as an artifact.

### With devkitPro installed

```sh
# once, with devkitPro's pacman:
#   pacman -S switch-dev switch-sdl2 switch-mesa switch-freetype \
#             switch-harfbuzz switch-curl switch-mbedtls switch-zlib switch-libwebp
export DEVKITPRO=/opt/devkitpro
./build.sh switch        # or: make -f Makefile.switch -j"$(nproc)"
```

The result is `build_switch/dist/prism.nro`, about 10.4 MiB, and
`build_switch/dist/assets/`, about 23 MiB (mostly the CJK font). The icon comes
from `assets/switch-icon.jpg`, made from the PS4 icon.

`Makefile.switch` lists its sources by hand, like `Makefile.ps4`, and
`tools/check_sources.py` fails when a shared source is missing from one of the
build files. CI runs that check before it compiles.

## How the Switch build differs

- `PRISM_SWITCH` marks the Switch; `PRISM_CONSOLE` marks a build with no
  desktop services (it replaced every `STREMIO_PS4` test in `src/ui/**` and
  `src/main.cpp`, so the screens have one console branch for both).
- No `<filesystem>`, no `iconv`, no `/proc`, no sockets outside libcurl and
  libnx: the Switch platform layer and `src/core/charset.cpp` provide what the
  newlib C library does not.
- Host names resolve through libnx; TLS is mbedTLS inside libcurl.
- `SystemProfile` is fixed per mode instead of measured. The Switch has a video
  decoder in hardware, so the big software-decode buffers are not needed, and
  the poster cache never takes memory from a video frame.

## Reference projects and their licences

Read before any code was written; nothing was copied from either, and phase 1
uses no code from them.

- [`thcolin/gamepad-media-center-aggregator`](https://github.com/thcolin/gamepad-media-center-aggregator)
  (GMCA) is **Apache License 2.0**. It allows use, change and redistribution,
  including in a GPL-3.0 project, as long as the licence and NOTICE are kept and
  changes are marked. It grants a patent licence. It is compatible with
  Prism's GPL-3.0.
- [`murat303/ytb-player`](https://github.com/murat303/ytb-player) is
  **GPL-3.0**, the same licence as Prism. Code may be taken with attribution.

Both were used for their patterns, not their code: the build setup, the applet
check, the memory profile, the mpv/FFmpeg decode path and the cookie sign-in are
described in [docs/switch-feasibility.md](switch-feasibility.md). Phase 2 will
decide, file by file, what is taken and under which licence.

## What is next

1. **Phase 2 — video.** FFmpeg for the Switch with the console's hardware
   decoder (`h264_nvmpi`/`drm` path used by the reference projects), the player
   screen on GLES2, and a seek buffer that fits applet mode. `video_player_switch.cpp`,
   `video_ffmpeg.cpp`, `byte_source.cpp` and `range_reader.cpp` join `Makefile.switch`.
2. **Phase 3 — Jellyfin.** Already in the code; needs a real server on the LAN
   and the auth screens checked at 1280x720 and 1920x1080.
3. **Phase 4 — Stremio and YouTube.** Addons, torrent streaming end to end, and
   YouTube sign-in by cookie from a browser over Wi-Fi (`ytb-player`'s method),
   which fits the Switch better than the PS4 QR login.
4. A forwarder NSP for full memory without the `R` trick: the tooling
   (`hacbrewpack`) needs the console's `prod.keys`, so it cannot be shipped —
   the user makes it locally.
5. A test on real hardware. Every claim in this file about drawing, input,
   fonts and memory is from the code, not from a console.
