# Branches

Prism has two builds from one source tree: the PlayStation 4 package and the
Windows program. Each has its own branch, so work on one can never break the
other by accident. `main` holds both.

| Branch | What it is | Build it with |
| --- | --- | --- |
| `ps4` | PlayStation 4 work only. This is the console line. | `./build.sh ps4` (Docker or Podman), or `./build.sh ps4 --local` with a local toolchain. Both run `make -f Makefile.ps4`. |
| `pc` | PC work only. This is the Windows line. | `cmake -S . -B build-clean && cmake --build build-clean`, then run `build-clean/prism.exe`. |
| `main` | Both lines joined. Every screen is one source file that serves both builds. | Both of the above, from the same tree. |
| `windows-port` | The first Windows port, kept as it was. History only; do not build from it. | — |

## How to work

- Fix or change the console: commit on `ps4`.
- Fix or change the PC: commit on `pc`.
- Join them: merge `pc` into `main`, or `ps4` into `main`, on a throwaway
  branch first. Build the PC side there. Only move `main` when it builds and
  starts.
- Never rewrite or delete `ps4`, `pc` or `windows-port`. Every commit stays
  reachable.

## What each build uses

- Shared: everything under `src/core`, `src/providers`, `src/ui`, `src/net`,
  `src/torrent`, `src/video` and `src/render`, except the platform files.
- Console only: `src/platform/platform_ps4.cpp`, `Makefile.ps4`.
- PC only: `src/platform/platform_windows.cpp`, `src/video/video_player_windows.cpp`,
  `src/net/http_windows.cpp`, `src/torrent/net_windows.cpp`, and the `if(WIN32)`
  block in `CMakeLists.txt`.
- Code that only one build may run sits behind `#if defined(STREMIO_PS4)` or
  `#if defined(_WIN32)` / `#if !defined(STREMIO_PS4)`.
