# Building Prism on Windows

This builds the same Prism app with a Windows front end. The PS4 package is
not made on Windows; see [BUILDING.md](BUILDING.md) for that.

This is the first Windows build. It has the window, the UI, fonts, keyboard and
controller input, fullscreen and the data folder. Networking, playback and
torrents are not ported yet. Their seams return "not ready" (see below).

This build has been compiled and linked for Windows, but it has not yet been
run on a Windows machine. The list below describes what is wired, not a test
report.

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

What each part is for:

- **MSYS2 UCRT64** gives a 64-bit GCC toolchain and prebuilt libraries.
- **SDL2** creates the window and reads the keyboard and controller. MSYS2 now
  provides it as `sdl2-compat`, so `SDL3.dll` is needed at run time as well.
- **ANGLE** supplies OpenGL ES 2 on Windows. Windows has no native OpenGL ES.
  Its `libEGL.dll` and `libGLESv2.dll` are required at run time.
- **FreeType** and **HarfBuzz** draw and shape text; the app already uses them.
- **libiconv** converts old subtitle and metadata encodings; the app already
  uses it on Linux.

No FFmpeg or curl is needed for this first build.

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

Assets and the window icon are copied next to it automatically. CMake also
copies `libEGL.dll`, `libGLESv2.dll`, `SDL2.dll` and `SDL3.dll` when it can
find them. It does not copy FreeType, HarfBuzz, iconv or their dependencies.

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
- PNG and JPEG artwork decoding with stb.
- Fonts load through the Windows UTF-8 path layer, so a user name with
  non-ASCII characters does not break font loading.

## What returns "not ready"

- **Networking:** `src/net/http_windows.cpp` fails every request with
  "Networking is not ready on Windows yet." Sign-in, catalogs, add-ons and
  Jellyfin cannot work yet.
- **Playback:** `src/video/video_player_windows.cpp` reports "Video playback is
  not ready on Windows yet."
- **Torrents:** the torrent engine is not in the Windows target.
- **WebP artwork:** not decoded without FFmpeg; PNG and JPEG still load.
- **PS4-only features:** AvPlayer, the PS4 package, `/data`, suspend/close and
  the DualShock-specific code are not present.

These are honest failures, not hidden fallbacks. The next steps are a curl
backend with Schannel, the FFmpeg player, and a Winsock port of the torrent
engine.

## Notes

- ANGLE must be present. Without it, `init()` fails and writes to the log that
  `libEGL.dll` and `libGLESv2.dll` are required. There is no software renderer
  fallback, so no window is shown.
- The Windows build is not part of the PS4 build and does not change the
  console package.
- The CMake target is named `prism_win`; the output file is `prism.exe`.
