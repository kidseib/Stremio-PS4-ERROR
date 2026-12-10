#!/usr/bin/env python3
"""Check that the desktop and PS4 builds compile the same shared sources.

`CMakeLists.txt` (desktop) and `Makefile.ps4` (PS4) keep separate source lists,
so a new shared `.cpp` can be added to one and silently break the other build.
CI runs this before either build. It fails when:

  1. a listed source does not exist;
  2. a tracked `src/**/*.cpp` is in neither list;
  3. a file that is not platform-specific appears in only one list.

Run from the repository root.
"""

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# Compiled by exactly one platform, or only for the PS4 hardware decoder.
PLATFORM_ONLY = {
    "src/net/http_curl.cpp",
    "src/net/http_ps4.cpp",
    "src/net/http_windows.cpp",
    "src/platform/platform_desktop.cpp",
    "src/platform/platform_ps4.cpp",
    "src/platform/platform_windows.cpp",
    "src/torrent/net_windows.cpp",
    "src/video/video_avplayer.cpp",
    "src/video/video_player_windows.cpp",
}

# Shared sources the default Windows target leaves out on purpose. The
# opt-in FFmpeg player (-DPRISM_WINDOWS_FFMPEG=ON) adds video_ffmpeg.cpp,
# range_reader.cpp and byte_source.cpp; -DPRISM_WINDOWS_TORRENT=ON adds the
# torrent engine (cache, dht, torrent_stream, trackers) and its byte source.
WINDOWS_OMIT = {
    "src/net/byte_source.cpp",
    "src/net/range_reader.cpp",
    "src/torrent/cache.cpp",
    "src/torrent/dht.cpp",
    "src/torrent/net.cpp",
    "src/torrent/torrent_stream.cpp",
    "src/torrent/trackers.cpp",
    "src/video/video_ffmpeg.cpp",
}


def cmake_sources(text):
    torrent = set(re.findall(r"(src/[\w/]+\.cpp)", text.split("set(TORRENT_SOURCES")[1].split(")")[0]))
    app = text.split("add_executable(stremio_ps4")[1].split(")")[0]
    sources = set(re.findall(r"(src/[\w/]+\.cpp)", app))
    if "${TORRENT_SOURCES}" in app:
        sources |= torrent
    return sources


def windows_sources(text):
    block = text.split("add_executable(prism_win")[1].split(")")[0]
    return set(re.findall(r"(src/[\w/]+\.cpp)", block))


def make_sources(text):
    block = text.split("\nSRCS", 1)[1].split("OBJS", 1)[0]
    return set(re.findall(r"(src/[\w/]+\.cpp)", block))


def main():
    errors = []
    cmake_text = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    desktop = cmake_sources(cmake_text)
    windows = windows_sources(cmake_text)
    ps4 = make_sources((ROOT / "Makefile.ps4").read_text(encoding="utf-8"))

    for name, listed in (("CMakeLists.txt", desktop), ("Makefile.ps4", ps4), ("CMakeLists.txt (Windows)", windows)):
        for src in sorted(listed):
            if not (ROOT / src).is_file():
                errors.append(f"{name} lists a missing file: {src}")

    try:
        tracked = subprocess.run(
            ["git", "ls-files", "src"], cwd=ROOT, capture_output=True, text=True, check=True
        ).stdout.split()
    except (OSError, subprocess.CalledProcessError) as error:
        print(f"error: git ls-files failed ({error}); run from a Git checkout")
        return 1
    tracked = {path for path in tracked if path.endswith(".cpp")}

    for src in sorted(tracked - desktop - ps4 - windows - PLATFORM_ONLY - WINDOWS_OMIT):
        errors.append(f"{src} is not built by any target")
    for src in sorted(tracked - PLATFORM_ONLY):
        if src in desktop and src not in ps4:
            errors.append(f"{src} is in CMakeLists.txt but not Makefile.ps4")
        elif src in ps4 and src not in desktop:
            errors.append(f"{src} is in Makefile.ps4 but not CMakeLists.txt")
    for src in sorted(tracked - PLATFORM_ONLY - WINDOWS_OMIT):
        if src not in windows:
            errors.append(f"{src} is shared but missing from the Windows target")

    if errors:
        print("\n".join(f"error: {e}" for e in errors))
        return 1
    print(
        f"source lists agree: {len(tracked)} tracked sources, "
        f"{len(desktop)} desktop, {len(ps4)} PS4, {len(windows)} Windows"
    )
    return 0


if __name__ == "__main__":
    sys.exit(main())
