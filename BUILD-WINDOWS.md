# Building Prism on Windows

This builds the same Prism app with a Windows front end. The PS4 package is
not made on Windows; see [BUILDING.md](BUILDING.md) for that.

This build has the window, the UI, fonts, keyboard and controller input,
fullscreen, the data folder and a WinHTTP network stack. Playback is a stub by
default; an optional build uses the FFmpeg player this project already has. A
second option adds the torrent engine through a new Winsock layer. That layer
compiles and links, but a real swarm is not tested yet.

The window and UI have been run on a Windows 10/11 machine. The network code
has been cross-built but not yet run on Windows; the lists below describe what
is wired, not a test report. The FFmpeg player and the torrent layer have not
been run from this environment.

## Tools to install

Install 64-bit Windows 10 or 11 and [MSYS2](https://www.msys2.org/). Open the
**MSYS2 UCRT64** terminal (not MINGW64, not MSYS) and run:

```sh
pacman -Syu
```

Close the terminal, open **MSYS2 UCRT64** again, then:

```sh
pacman -S --needed \
  git \
  mingw-w64-ucrt-x86_64-toolchain \
  mingw-w64-ucrt-x86_64-cmake \
  mingw-w64-ucrt-x86_64-ninja \
  mingw-w64-ucrt-x86_64-pkgconf \
  mingw-w64-ucrt-x86_64-SDL2 \
  mingw-w64-ucrt-x86_64-angleproject \
  mingw-w64-ucrt-x86_64-freetype \
  mingw-w64-ucrt-x86_64-harfbuzz \
  mingw-w64-ucrt-x86_64-libiconv
```

For the optional FFmpeg player, also install:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-ffmpeg
```

What each part is for:

- **MSYS2 UCRT64** gives a 64-bit GCC toolchain and prebuilt libraries.
- **SDL2** creates the window and reads the keyboard and controller. MSYS2 now
  provides it as `sdl2-compat`, so `SDL3.dll` is needed at run time as well.
- **ANGLE** supplies OpenGL ES 2 on Windows. Windows has no native OpenGL ES.
  Its `libEGL.dll` and `libGLESv2.dll` are required at run time.
- **FreeType** and **HarfBuzz** draw and shape text; the app already uses them.
- **libiconv** converts old subtitle and metadata encodings; the app already
  uses it on Linux.
- **FFmpeg** (optional) supplies the five libraries for the
  `PRISM_WINDOWS_FFMPEG=ON` player. The default build does not use it.

The default build needs no FFmpeg or curl. WinHTTP is part of Windows. The
torrent engine needs no package either: it uses Winsock 2 (`ws2_32`), which is
part of Windows.

The local HTTP self-test needs Python 3 (the `python3` in the UCRT64 terminal):

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-python
```

If CMake does not find Python 3, it skips the test and still builds the app.

## Build

From the repository root, in the **MSYS2 UCRT64** terminal:

```sh
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build-win
```

The executable is:

```text
build-win/prism.exe
```

The self-test executable is `build-win/prism_http_test.exe`. With the torrent
option, `build-win/prism_torrent_test.exe` is built too.

Assets and the window icon are copied next to it automatically. CMake also
copies `libEGL.dll`, `libGLESv2.dll`, `SDL2.dll` and `SDL3.dll` when it can
find them. It does not copy FreeType, HarfBuzz, iconv or their dependencies.

## Installer (Setup.exe)

`installer/build_installer.ps1` copies `prism.exe`, every DLL next to it, the
`assets` folder and the icon into a staging folder, then compiles
`installer/Prism.iss` with Inno Setup 6. It writes
`Prism-Setup-<VERSION>.exe` to the output folder and removes the staging folder
afterwards. The version comes from `VERSION`, never from the script.

Inno Setup 6 is free (https://jrsoftware.org/isdl.php). The script finds it in
`F:\AI\prism\innosetup`, then in the usual install folders; for a portable copy
no setup and no registry entry is made:

```sh
innosetup-6.7.4.exe /PORTABLE=1 /VERYSILENT /CURRENTUSER /DIR=F:\AI\prism\innosetup
```

Build it:

```sh
powershell -NoProfile -ExecutionPolicy Bypass -File installer/build_installer.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File installer/build_installer.ps1 `
  -BuildDir F:\AI\prism\build-win -OutDir E:\prism-dist
```

What the installer does:

- One wizard: welcome, folder, tasks, install, finish.
- The folder page has **Browse**. The default is `C:\Program Files\Prism`; the
  chosen folder is remembered in the registry and reused on an update, and the
  uninstaller removes the files from that same folder.
- Copies the program, all its DLLs and `assets`. Start menu shortcut always,
  desktop shortcut by default (a tick box).
- Listed in **Add or remove programs** as Prism with its version.
- Installs over an older copy in place: same AppId, same folder, one entry.
- The person's data is `%LOCALAPPDATA%\Prism` (session, settings, profiles,
  artwork cache). Setup never writes there and the uninstaller never removes
  it, so a reinstall or an update keeps the sign-in.
- Needs nothing installed first, and leaves no files in `%TEMP%`.

The zip (`prism-windows-<VERSION>.zip`) is still built for people who want the
portable copy.

## FFmpeg player (optional)

The existing desktop FFmpeg player is added to the Windows target when
`PRISM_WINDOWS_FFMPEG` is `ON`. It is `OFF` by default, so a build without
FFmpeg keeps working and uses the "not ready" stub.

```sh
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DPRISM_WINDOWS_FFMPEG=ON
cmake --build build-win
```

With `ON`, CMake finds the five FFmpeg pkg-config modules (`libavformat`,
`libavcodec`, `libswscale`, `libswresample`, `libavutil`), links them and copies
their DLLs next to `prism.exe`. It stops with an error if a DLL is missing.
The five DLLs have other dependencies (x264, zstd and so on); run from the
**MSYS2 UCRT64** terminal, or use `ldd` to copy them for an Explorer launch.

What works in this build:

- Software video decode through FFmpeg: MP4/MKV, H.264/HEVC and the formats
  the desktop player already plays.
- Audio through SDL2, with the existing player's timing and track selection.
- HTTP(S) sources through the existing range reader, and local paths through
  FFmpeg's file I/O.
- Seek, progress, buffering, errors, embedded subtitles and audio/subtitle
  tracks use the shared player code. The UI is unchanged.

Limits:

- Magnet and torrent links need the torrent option below. The FFmpeg-only
  build does not play them.
- Decode is software only; 4K HEVC can be slow. HDR is converted to 8-bit
  RGBA by the shared player.
- Artwork uses stb (PNG/JPEG) when FFmpeg is absent. With FFmpeg, WebP posters
decode through FFmpeg too (Metahub serves many newer posters as WebP).

## Torrent engine (optional, stage 1)

`PRISM_WINDOWS_TORRENT=ON` adds `src/torrent` to the Windows target through a
new Winsock layer, `src/torrent/net_windows.cpp`. It also turns the FFmpeg
player on, because magnets are played by that player:

```sh
cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DPRISM_WINDOWS_FFMPEG=ON -DPRISM_WINDOWS_TORRENT=ON
cmake --build build-win
```

With `ON`, `PRISM_NO_TORRENT` is not defined, so magnet links go to
`TorrentStream` instead of failing as unsupported. Asking for the engine also
sets `PRISM_WINDOWS_FFMPEG=ON`, so the FFmpeg packages above are required.
With `OFF` (the default), the Windows build is unchanged.

Stage 1 covers the network layer: socket create and close, non-blocking
connect, send/recv, `WSAPoll`, DNS through `getaddrinfo`, and the Winsock error
mapping. The engine's own logic is unchanged. DHT, tracker announces and a real
peer transfer are not verified yet.

The test needs no swarm and no internet:

```sh
ctest --test-dir build-win -R torrent_win_local --output-on-failure
```

It parses a known magnet, computes the info-hash of a known `.torrent`,
resolves `localhost`, and sends bytes over a loopback TCP connection.

## Start-up profile

At start Prism reads the machine and picks `low`, `balanced`, `high` or `max`
(`system_profile::choose`, `src/core/system_profile.cpp`). The values size the
FFmpeg player, the HTTP range reader, the torrent engine and the caches.

| Profile | Decode threads | AVIO buffer | Range workers / ahead | Torrent peers | Torrent read-ahead | Torrent cache | Art cache | Metadata entries | Probes | Art on disk |
|---|---|---|---|---|---|---|---|---|---|---|
| low | 1 | 128 KiB | 2 / 12 MiB | 15 | 24-64 MiB | 96 MiB | 64 MiB | 256 | 1 | 48 MiB |
| balanced | 2 | 256 KiB | 4 / 24 MiB | 30 | 40-112 MiB | 160 MiB | 96 MiB | 512 | 2 | 96 MiB |
| high | 4 | 512 KiB | 6 / 36 MiB | 50 | 64-160 MiB | 256 MiB | 160 MiB | 1024 | 3 | 192 MiB |
| max | 0 (FFmpeg) | 1024 KiB | 8 / 48 MiB | 80 | 96-224 MiB | 384 MiB | 256 MiB | 2048 | 4 | 384 MiB |
| PS4 (fixed) | 5 | 256 KiB | 4 / 24 MiB | 50 | 40-112 MiB | 160 MiB | 96 MiB | unlimited | 0 | 64 MiB |

`low` is 2 cores or less, or under 4 GB of RAM. `max` needs 12 or more cores,
32 GB or more and an SSD. `high` needs 8 or more cores and 16 GB. Anything
else is `balanced`. The PS4 skips detection and keeps the values it measured.

Readings, each with its cost in the log:

- **CPU**: `GetNativeSystemInfo` for logical cores, registry `~MHz` for speed.
- **RAM**: `GlobalMemoryStatusEx` for total and free.
- **GPU**: DXGI adapter name and dedicated memory; no extra process or file.
- **Disk**: volume seek-penalty query (`IOCTL_STORAGE_QUERY_PROPERTY`), with a
  physical-drive fallback, on a worker thread capped at 120 ms.
- **Windows**: registry product name, display version and build; build 22000
  and later is shown as Windows 11.

The disk wait is the only slow part; the whole check is logged as
`profiler: total <ms> -> <profile>` and normally finishes in a few tens of
milliseconds. An unreadable machine gets `balanced` and a log line; it never
crashes.

Play Best checks up to the profile's probe count of direct HTTP links with a
HEAD request (2.5 s cap). A link that fails never starts; if every checked
link fails, the ranked list appears instead. HTTP 405/501 (HEAD unsupported)
is not a failure. The PS4 probes nothing, as before.

Settings → **Performance** shows the chosen line, e.g.
`balanced: 6 cores, 32 GB, NVIDIA GeForce RTX 3080`, with the reason. Its five
choices (decode threads, read-ahead, art cache, probes, torrent peers) are
saved in `performance.json` and override the profile at every start. **Use the
profile again** clears them. The PS4 does not show the row.

## Missing artwork

See `docs/ARTWORK.md` for the per-screen table and the test counts. Every
screen resolves a picture through one shared module,
`src/net/artwork.cpp`, which both the PC and the PS4 build compile. A missing
picture falls back in this order:

1. the item's own poster, at the sizes the source offers, largest first
   (Jellyfin `maxWidth` 960 then 480; Metahub large, medium, small);
2. its logo, then its background, when there is no usable poster;
3. the same id, as another add-on answered it (every meta answer is filed by
   id, so an item whose own add-on has no art can use another add-on's);
4. a saved picture file whose name matches the title;
5. a generated tile: up to two initials on a colour that is stable for the
   title. Never a black box, never a broken image.

Pictures load off the main loop: HTTP workers decode and shrink them, and the
main thread uploads at most two textures per frame, so a list keeps scrolling
while its art arrives. Every downloaded picture is saved in the app's data
folder as `art-<hash>.<ext>` with an index in `artwork-index.json`; the folder
is capped by the profile's art-on-disk value, oldest files removed first. A
picture found on disk is read on one small worker thread and is never
requested again. The log reports the numbers:

```
art: first picture 0.42 s after the first request
art: 22 pictures ready (22 from disk, 2 downloaded), 2 failed, 39 saved on disk
```

## Test

The profile test (`profile_win_local`) feeds fake hardware numbers and needs no
machine or network. The artwork fallbacks, the id memory and the disk cache
have their own unit tests (`artwork_*`) in the shared test runner:

```sh
ctest --test-dir build-win -R profile_win_local --output-on-failure
ctest --test-dir build-win --output-on-failure      # includes artwork_*
```

This is a headless self-test: it starts local Python servers, then checks
HTTP GET/POST, custom headers, same-origin and cross-origin redirects,
response limits, byte ranges, a refused connection and a bad certificate. It
needs no account and no internet. The bad-certificate case uses
`tests/fixtures/http_test_cert.pem`, a self-signed local certificate.

For a successful trusted HTTPS handshake, add one fixed public URL (needs
internet):

```sh
PRISM_HTTP_TEST_PUBLIC=1 ctest --test-dir build-win --output-on-failure
```

That extra check fetches `https://example.com/` and expects a 200 response.

The FFmpeg player has no headless test in this pass. It uses the desktop player
code, but it has not been run on Windows here; test it with a real stream and
audio device in the app.

The torrent test (`torrent_win_local`) runs only when `PRISM_WINDOWS_TORRENT`
is `ON`. It needs no Python and no network.

## Run

Run `prism.exe` from the **MSYS2 UCRT64** terminal:

```sh
./build-win/prism.exe
```

The terminal puts the remaining DLLs on the search path. To run the folder from
Explorer, copy every non-system DLL that `ldd build-win/prism.exe` lists from
`C:\msys64\ucrt64\bin` beside `prism.exe`.

The executable is a window-only program, not a console program. The log is
`%LOCALAPPDATA%\Prism\prism_windows.log`. User data (session, settings,
connections) is in the same folder. Set `PRISM_DATA_DIR` to use another folder.

## Controls

| Action | Keys |
|---|---|
| Move | Arrow keys |
| Select | Enter / Space |
| Back | Esc / Backspace |
| Switch tabs | Q / E (Page Up / Page Down) |
| Secondary action | T |
| Menus / filters | F |
| Options / submit | F10 |
| Fullscreen | F11 or Alt+Enter |
| Type in a text field | Normal keyboard; Enter submits, Backspace deletes |

A game controller works when Windows detects it.

## What is wired today

- Window, resize, letterboxed 1920x1080 layout, `F11` fullscreen.
- The shared UI: Home, Discover, Search, Library, details, Settings, profiles
  and the keyboard screens.
- Physical typing in the search and Jellyfin text fields, with UTF-8-safe
  backspace and caret movement.
- Keyboard and controller navigation.
- Local files, settings, logs and the `%LOCALAPPDATA%\Prism` data folder.
- PNG and JPEG artwork decoding with stb; with FFmpeg, WebP posters decode
  through the same image path.
- Fonts load through the Windows UTF-8 path layer, so a user name with
  non-ASCII characters does not break font loading.
- HTTP and HTTPS GET and POST through WinHTTP, with custom headers,
  redirects, timeouts and byte ranges.
- HTTPS uses Schannel and the Windows certificate store. The system proxy
  settings, including PAC/WPAD, are used automatically.
- Sign-in, catalogs, add-ons, Stremio profiles and Jellyfin use that stack.
- With `-DPRISM_WINDOWS_FFMPEG=ON`, software playback through the shared FFmpeg
  player: HTTP(S) and local paths, SDL2 audio, seek/progress, tracks and
  embedded subtitles. The UI is unchanged.
- With `-DPRISM_WINDOWS_TORRENT=ON` and the FFmpeg player, the torrent engine
  is compiled and linked through Winsock. Only the local test exists; DHT,
  trackers and peer transfers are not measured yet.

## What returns "not ready"

- **Playback in the default build:** `src/video/video_player_windows.cpp`
  reports "Video playback is not ready on Windows yet." Build with
  `-DPRISM_WINDOWS_FFMPEG=ON` to replace it with the FFmpeg player. The stub
  stays for builds without FFmpeg.
- **Torrents:** the default build leaves the engine out. With
  `-DPRISM_WINDOWS_TORRENT=ON` (and FFmpeg) it is compiled and linked, but DHT,
  trackers and real peer transfers are not verified yet. Treat magnet playback
  as experimental.
- **WebP artwork:** not decoded in the default build, which has no FFmpeg.
  PNG and JPEG still load. With `-DPRISM_WINDOWS_FFMPEG=ON`, FFmpeg decodes
  WebP posters through the existing image path.
- **PS4-only features:** AvPlayer, the PS4 package, `/data`, suspend/close and
  the DualShock-specific code are not present.

These are honest failures, not hidden fallbacks. Playback is available in the
optional FFmpeg build, and the torrent engine is in the stage-1 option.

## How CI builds it (2.0.9)

Before 2.0.9 no build machine made a Windows installer: 2.0.0 to 2.0.8 were
published with the PS4 package only, and a Setup.exe existed only when someone
built one by hand. The `windows` job in `.github/workflows/build.yml` now does
the same steps on `windows-latest`, from the same commit as the other jobs:

1. **Libraries.** MSYS2 UCRT64 with `mingw-w64-ucrt-x86_64-toolchain`, `cmake`,
   `ninja`, `pkgconf`, `SDL2` (this is `sdl2-compat`, so `SDL3` comes with it),
   `angleproject` (`libEGL.dll`, `libGLESv2.dll`), `freetype`, `harfbuzz`,
   `libiconv`, `ffmpeg` and `python`. FFmpeg is required because
   `PRISM_WINDOWS_TORRENT` is `ON` by default and that turns the FFmpeg player
   on. `actions/cache` keeps `D:/msys64/var/cache/pacman/pkg`, so a re-run does
   not download them again.
2. **Build.** `cmake -S . -B build-win -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo`
   then `cmake --build build-win`. The post-build steps copy `assets`,
   `icon0.png` and every DLL the import tables need (`tools/copy_runtime_dlls.py`)
   next to `prism.exe`.
3. **Checks.** `prism.exe` exists, its VersionInfo is the `VERSION` value, and
   the SDL2, SDL3, ANGLE and five FFmpeg DLLs are beside it. A build that would
   fail to start on the owner's PC stops here, not after publishing.
4. **Installer.** Inno Setup 6 from Chocolatey, then the repository's own
   `installer/build_installer.ps1` (it stages `prism.exe`, every DLL, `assets`
   and the icon) and `installer/Prism.iss`. The script's "not on C:" rule is
   turned off with `-AllowSystemDrive`, because a runner's only writable disk is
   C:. The result is `dist/Prism-Setup-<VERSION>.exe`, uploaded as the artifact
   `prism-windows-<VERSION>`.
5. **Release.** The `release` job downloads that artifact into `dist`, runs
   `tools/require_windows_installer.sh`, publishes the installer beside the pkg,
   writes both files into `SHA256SUMS.txt`, and downloads both back to check
   them. A tag release with no installer in `dist` fails instead of publishing.

Nothing on this page changed for a local build: the same script and the same
`.iss` produce the same Setup.exe by hand.

## Notes

- ANGLE must be present. Without it, `init()` fails and writes to the log that
  `libEGL.dll` and `libGLESv2.dll` are required. There is no software renderer
  fallback, so no window is shown.
- The Windows build is not part of the PS4 build and does not change the
  console package.
- The CMake target is named `prism_win`; the output file is `prism.exe`.
- The test target is named `prism_win_http_test`; the output file is
  `prism_http_test.exe`.
- `PRISM_WINDOWS_FFMPEG` is `OFF` by default. With `ON`, CMake requires the
  five FFmpeg pkg-config modules and copies their DLLs next to `prism.exe`.
- `PRISM_WINDOWS_TORRENT` is `OFF` by default and turns
  `PRISM_WINDOWS_FFMPEG` on. With `ON`, CMake links `ws2_32` and adds the four
  engine sources and their byte source. The test target is
  `prism_win_torrent_test`; the output file is `prism_torrent_test.exe`.
- `STREMIO_NO_IMAGE_FFMPEG` is defined only when FFmpeg is absent, so the
  default build keeps stb and the FFmpeg build decodes WebP posters.
- WinHTTP validates certificates against the Windows store. No certificate
  setting is changed and no check is skipped.
- A proxy that is set to intercept `127.0.0.1` can make the local self-test
  fail. The app still uses the same Windows proxy setting.
