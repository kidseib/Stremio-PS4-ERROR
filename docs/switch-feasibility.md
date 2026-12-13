# Prism on a modded Nintendo Switch: feasibility study

Study only. No port work was started. Written from the code in this repo at
version 2.0.8 (48,145 lines under `src/`), read on 13 December 2026.

**Update, same day: phase 1 of this plan is built, and phase 2 has its first
seam.** The Switch build makes a prism.nro, the platform layer and the memory
profile exist, the assets are on the SD card, and a local H.264 file now plays
through the console's hardware decoder. What was done, what is proven and what
is next is in [SWITCH.md](SWITCH.md) and in `HANDOFF.md`. Audio output, network
video and the zero-copy frame path are still open.

**Two corrections to the brief, before the answers:**

1. **An NRO started from the homebrew menu (hbmenu) does not get 3.2 GB.** It
   runs as an *applet*: about **425 MB** of RAM, and a slow canvas. The ~3.2 GB
   application budget needs hbmenu started with a title override (hold R on a
   game) or an installed forwarder. This changes the memory answer completely.
2. **The Switch does have a hardware video decoder that FFmpeg can use.**
   devkitPro ships `switch-ffmpeg` 7.1 built with `--enable-libnx
   --enable-nvtegra` (averne's userspace NVDEC backend); NXMP, SwitchWave,
   Switchfin and Moonlight-Switch use it. So this is not "software only".

Everything below was checked by reading code; anything that needs the console is
marked **not checked on hardware**.

---

## 1. The shell: window, input, drawing, text, menus

What is there now:

- `src/platform/platform.h` is a small platform API: `init`, `poll`,
  `present`, `now`, `viewport`, `asset_path`, `data_dir`, `read_file`,
  `write_file`, `open_url`, `copy_text`, `exe_dir`, `install_package`.
- Three implementations: `platform_ps4.cpp` (Piglet + scePad),
  `platform_desktop.cpp` (SDL2 + OpenGL ES 2), `platform_windows.cpp`
  (SDL2 + ANGLE).
- Drawing: `src/render/renderer.cpp` batches quads into three programs and
  transforms vertices on the CPU. `src/platform/platform_desktop.cpp` compiles
  the three GLSL ES 1.00 shaders at run time; the PS4 loads Sony's
  precompiled `swordfish` binaries instead.
- Text: `src/render/font.cpp` — FreeType + HarfBuzz, one 1024×1024 glyph atlas,
  RTL via `src/render/bidi.cpp`.
- Input: logical buttons (`BUTTON_ACCEPT`, `BUTTON_BACK`, `TRIANGLE`, `SQUARE`,
  `OPTIONS`…) from a pad, an HDMI-CEC remote (PS4), or key/mouse (PC). No
  screen uses the mouse except through `platform::mouse()` on Windows.
- Menus are plain screens with a cursor and auto-repeat; `src/main.cpp` owns the
  loop and the repeat logic.

**Does it map onto SDL on Switch? Yes, nearly one to one.** devkitPro ships
`switch-sdl2` 2.28.5 (depends on `switch-mesa`), plus `switch-freetype` and
`switch-harfbuzz`, which are exactly the desktop dependency set named in
`CMakeLists.txt`. `switch-mesa` gives EGL + GLES 1/2/3 and desktop GL 4.3 on the
Tegra X1 through nouveau. So `platform_desktop.cpp` is the template: SDL window,
`SDL_GL_CreateContext`, GLES2 shaders, SDL game controller, SDL audio. New work
is mostly the details: `sdmc:/switch/prism/` paths, socket init, exit handling,
no macOS/PS4-only code. Two known risks: (a) Mesa 20.1 on Switch is slow per GL
call and has no shader cache, so program link costs 20–56 ms once at startup —
Prism only links three, so this is acceptable; (b) applet-mode canvas is slow, so
60 fps is **not checked on hardware**.

Verdict for part 1: **works, with a new `platform_switch.cpp`** (see part 6).

## 2. Video

How it is fetched and decoded today:

- `src/video/video_ffmpeg.cpp` is the default everywhere. Software decode on one
  thread, audio queue as the master clock, frames converted to RGBA (SSE2 path in
  `src/video/nv12.h` for I420/NV12/10-bit I420), uploaded with
  `glTexSubImage2D`. 6 frames buffered, 1 s of audio, RGBA rows padded to 32 px.
- Ordinary files/streams arrive through a custom `AVIOContext` over
  `src/net/byte_source.cpp` (range reads or the torrent engine). HLS
  (`.m3u8`) is the exception: FFmpeg's own HTTP/HLS reader is used with the
  provider's headers, a CA file and `reconnect`.
- `src/video/video_avplayer.cpp` is the PS4-only hardware backend
  (`sceAvPlayer`, MP4/H.264, direct memory, NV12 → RGBA on the CPU). It is off
  by default: `src/video/video_player.cpp` reads `player.cfg`.
- Limits are already console-shaped: `src/video/playback_limits.h` refuses
  above 1920×1088 and asks servers for 480/720/1080 H.264 + AAC.

**What would actually play on Switch:** H.264 (8-bit) and HEVC from NVDEC via
`--enable-nvtegra`; MP4/MKV/TS/AVI demuxers; HLS and DASH-from-HLS. NVDEC has
no H.264 10-bit and no HEVC 12-bit. The PS4's `MAX_WIDTH 2560` and 8 MB RGBA
frames do not need to change. Realistically: 720p and 1080p H.264 is fine,
1080p HEVC is fine in hardware, 1080p AV1 is not (dav1d software, `--enable-
libdav1d` — too slow for full motion), 4K is pointless on a 1080p output.

The catch: `video_ffmpeg.cpp` does not use hwaccel at all. It would need a
`hw_device_ctx` ("nvtegra"), `avcodec_get_hw_frames_parameters`, and a transfer
path from hardware NV12 frames into the existing RGBA texture (or a second YUV
shader). That is real work, not configuration.

Realistic outcome: **video with audio, both streaming and local files.** File
playback from the SD card is easy (`file:` protocol is enabled in
`switch-ffmpeg`). Audio-only also works and is trivial. Video-only (no audio
device) is worse: SDL audio is present, so this should not be needed.

## 3. Services

| Service | Verdict | Why |
|---|---|---|
| Jellyfin / Emby | **Works with changes** | Plain JSON API + token header (`src/providers/jellyfin.cpp`). Direct play is range HTTP; transcode is HLS, which `switch-ffmpeg` supports. Needs the NVDEC path for anything above 720p H.264. Quick Connect (`jellyfin_quick_connect_screen.cpp`) needs no browser. |
| Stremio add-ons | **Works with changes** | `link.stremio.com` code login + QR (`src/core/stremio.cpp`), add-on JSON, torrents via `src/torrent/` over plain POSIX sockets. The torrent cache (`system_profile::Values::torrent_cache_mb` = 160 MB) must shrink hard in applet mode. |
| YouTube | **Works with changes** | `src/providers/youtube.cpp` uses InnerTube with a visitor id and mobile/visionOS clients, and only keeps muxed H.264/AAC or HLS (`h264_mp4`, `aac_mp4`). No browser and no DRM are needed — the same route already works on the PS4. Account sign-in is Google's device flow (`youtube_account.cpp`) with a QR. |
| Plex | **Works with changes** | `src/providers/plex.cpp` uses the plex.tv PIN/`plex.tv/link` flow (`plex_link_screen.cpp`), Direct Play, and an HLS transcode URL. Needs the HLS path working; DRM is not involved for a personal server. |

One line each, as asked: Jellyfin works with changes; Stremio works with
changes; YouTube works with changes (no DRM stream, no browser); Plex works with
changes. **Nothing here is blocked by the missing browser engine.** What is
blocked is anything needing Widevine/PlayReady (Netflix, Prime, Disney+,
Spotify) — that is impossible and not in Prism anyway.

## 4. Memory and storage

The numbers Prism budgets today:

- `src/core/system_profile.h`: `art_cache_mb` 96 (posters), `torrent_cache_mb`
  160 in memory, `art_disk_mb` 96 on disk, `range_ahead_mb` 24, 4 range workers.
- `src/net/images.cpp`: 160 textures, ≤640 px wide, per-image cap 64 MB RGBA.
- `src/video/video_ffmpeg.cpp`: 8 RGBA frame buffers of 1080p ≈ 66 MB, plus
  FFmpeg's own decoder buffers.
- `src/render/font.cpp`: one 1024² atlas per face; assets are 23 MB, of which
  `NotoSansCJKsc-Medium.ttf` is 19 MB (opened lazily, see `load_fonts` in
  `src/main.cpp`).

**What does not fit: the applet-mode 425 MB.** 96 MB of posters + 66 MB of frames
+ 160 MB torrent cache + the Stremio JSON/board cache would blow it. In
application mode (~3.2 GB) all of it fits.

**What must change:** the profile must come from the switch runtime, not a PC
probe (`src/core/system_profile.cpp` has a PS4 branch that returns a fixed
profile — the Switch needs the same, sized by applet/application and by docked/
handheld). Suggested: art cache 24–32 MB, torrent in-memory cache 32 MB, 720p
frames in applet mode, and refuse playback with a clear line when the heap is
small instead of crashing.

**Storage:** all data already goes through `platform::data_dir()`; on Switch that
is `sdmc:/switch/prism/` (`session.json`, `connections.json`, `collections.json`,
`artwork-index.json`, `torrent-cache/`, `player.cfg`, `diagnostics.txt`,
`youtube_token_*.json`). SD card is FAT32/exFAT with no POSIX modes, so
`harden_data_dir()` (`platform.h`) has nothing to enforce — tokens are plain
files there, which must be said in the UI. Two things to avoid: do not put the
23 MB of fonts inside the NRO (an NRO is loaded whole into memory — keep assets
on the SD card beside it), and keep the NRO itself small.

## 5. Sign-in and updates

**Sign-in already works without a browser** — that is the PS4 design:

- Stremio: `start_link_login()` in `src/core/stremio.cpp` polls
  `link.stremio.com/api/v2/` with a 4-character code and reads a QR URL;
  `src/ui/login_screen.cpp` disables Open/Copy under `STREMIO_PS4` and shows the
  code. Switch is the same: `open_url`/`copy_text` return false.
- Plex: `plex_link_screen.cpp`, code + QR for `plex.tv/link`.
- Jellyfin: Quick Connect code + poll. Jellyfin/Emby password sign-in
  (`jellyfin::login`, `src/providers/jellyfin.cpp:514`) uses the on-screen
  keyboard, which Prism has (`keyboard_screen.cpp`). Plex uses a server token.
- YouTube: Google device flow + locally generated QR (`src/ui/qr_code.cpp`,
  `third_party/qrcodegen`).

So nothing needs a browser engine. A web applet exists through Atmosphère, but
it is fragile and not needed; do not plan on it.

**Updates for an NRO:** `src/core/update.cpp` asks the GitHub releases API,
matches an asset name per platform, downloads it, then calls
`install_package()`. On PS4 that returns false and says where the file is
(`update.h` says so plainly). On Switch the honest options are:

1. Best: download `prism-switch-<version>.nro` next to the app, then
   `envSetNextLoad()` + `exit()` so hbmenu chain-loads the new NRO (libnx API,
   same trick every hbmenu app uses).
2. Fallback: download and say "replace `sdmc:/switch/prism/prism.nro` and
   restart", exactly like the PS4 package today.
3. Never: overwrite the running NRO in place — the file is in use.

Homebrew-store style updates (a JSON index on GitHub) are also normal and would
fit `update.cpp` with one more asset rule.

## 6. What has to be rewritten

The shared 90% (UI, screens, models, providers, JSON, torrent engine, subtitles,
theme, bidi, access policy) is portable C++17 with no console-specific APIs.
What is not:

| Part | Why | Rough size |
|---|---|---|
| `src/platform/platform_switch.cpp` | New: SDL2 window + GLES2 context, libnx input, `sdmc:` paths, log file, socket init, exit | 4–6 days |
| Third source list + build (a `Makefile.nro` or a devkitPro CMake toolchain file) | `CMakeLists.txt` has two blocks (POSIX, WIN32); `Makefile.ps4` is a third | 1–2 days |
| Target macro cleanup | ~60 files test `STREMIO_PS4` for console-vs-PC behaviour. A `STREMIO_CONSOLE` split (or defining the console branch for Switch) is mechanical but touches everything | 2–3 days |
| Hardware decode in `video_ffmpeg.cpp` | New hwaccel path + NV12→texture, buffer ownership, seek/flush | 6–10 days |
| `video_avplayer.cpp` | Cannot be reused. Delete for this target | 0 |
| Torrent engine on Switch | `src/torrent/net.cpp` is POSIX sockets; likely compiles, needs stack and cache tuning | 2–3 days |
| HTTP | `src/net/http_curl.cpp` (libcurl) should build with `switch-curl`; needs socket init and TLS roots | 1–2 days |
| Memory profile + guarded failures | Fixed Switch profile, applet/application detection, lower caches | 2–3 days |
| Update + install for NRO | Asset rule, chain-load, wording | 1–2 days |
| On-console proving (audio sync, GL perf, NVDEC stability, suspend, dock/undock) | Needs hardware | 5–10 days, and it is where surprises live |

**Honest total: ~25–40 working days for a cut-down port that plays Jellyfin,
Plex, Stremio and YouTube at 720p/1080p H.264. Full parity (subtitles artifacts,
UI scale, every screen at 60 fps, torrents, updates) is a longer, unknown sum.**
Nothing in this list was tried on a console; the estimates are code reading, not
measurements.

## 7. Toolchain

- **Compiler and OS layer:** devkitPro `devkitA64` + `libnx` (`switch-dev`),
  Windows or Linux host, Docker image `devkitpro/devkita64`.
- **Libraries needed, all packaged:** `switch-sdl2`, `switch-mesa` (EGL +
  GLES2/GLES3), `switch-curl` (+ `switch-mbedtls`), `switch-freetype`,
  `switch-harfbuzz`, `switch-ffmpeg` (7.1, GPL, with `nvtegra`), `switch-zlib`,
  `switch-libwebp` if WebP art is wanted, `switch-libass` if ASS subtitles are
  wanted.
- **Graphics path:** SDL2 + EGL + GLES 2 through Mesa is the realistic path —
  it is the same code as the existing desktop renderer. deko3d is the fast path
  (NXMP uses it for 4K), but it means rewriting `renderer.cpp`, `font.cpp`
  batching and writing a shader toolchain. Do not start there.
- **Language and libraries fit:** C++17, no exceptions/RTTI tricks, no
  `std::filesystem` outside `platform_desktop.cpp` and `font.cpp`
  (`#if !defined(STREMIO_PS4)`), FreeType/HarfBuzz/libcurl/FFmpeg as on the PC.
  Prism is GPL-3.0 (`LICENSE`), and `switch-ffmpeg` is built `--enable-gpl`, so
  licences agree.
- Watch out for `src/platform/threads.h`: `threads::start()` ignores the requested
  stack size on every non-PS4 build. On Switch that matters — the decode and
  libcurl workers need a known stack.
- Output: a `prism.nro` (plus optional `prism.nsp` forwarder for application
  mode), signed nothing, started from hbmenu. Updates over SD or `nxlink`.

## 8. Verdict

- **Jellyfin:** worth it — works with changes; it is the best fit for this
  console.
- **Plex:** worth it — works with changes (Direct Play first, HLS transcode
  second).
- **Stremio add-ons:** worth it only if torrents are kept; they are the part
  that fights applet-mode memory.
- **YouTube:** works with changes, but it is the most fragile target: Google
  changes the InnerTube responses, not the port.
- **Overall:** **worth doing as a cut-down port, not as full parity.** The shell
  ports almost free (SDL2 + GLES2 + FreeType + HarfBuzz are all packaged for
  Switch); the cost and the risk are concentrated in hardware decode and in the
  applet-mode 425 MB. Before any rewrite, spend a day proving two things on real
  hardware: a 1080p H.264 stream decoded by `nvtegra` into a GLES2 texture at 60
  fps, and hbmenu applet mode surviving the app's own caches. If the first
  fails, the honest answer becomes "not worth it" for video, and only local
  files at 720p remain.

## What I could not check

- Anything on a real Switch: NVDEC through `nvtegra`, GLES2 frame rate through
  Mesa 20.1, SDL audio latency, sd card write speed, applet-mode heap in
  practice, dock/undock, suspend.
- Whether `switch-curl`'s TLS defaults trust the certificates that Stremio,
  Jellyfin, Plex and Google serve (PC builds use libcurl/WinHTTP/SceSsl
  respectively).
- `switch-ffmpeg`'s HLS behaviour against a real Jellyfin/Plex transcode, and
  whether its HTTP reader honours the `headers` option the way the PS4 build
  relies on.
