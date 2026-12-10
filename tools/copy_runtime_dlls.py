#!/usr/bin/env python3
"""Copy every runtime DLL the built program needs next to it.

    python tools/copy_runtime_dlls.py <prism.exe> <bin-dir> [<bin-dir> ...]

The list is read from the import tables, never written by hand, so it cannot go
stale: the program and every DLL already beside it are walked, their imports are
followed in turn, and each DLL that the toolchain provides is copied in. A
module that Windows itself supplies (present in System32 and not in the
toolchain) is left to Windows.

The step fails the build when an import cannot be found anywhere, so an output
folder that would show "libfoo.dll was not found" can never be shipped.
"""

import os
import shutil
import struct
import sys
from pathlib import Path

# Import directories in the PE optional header: the normal table and the
# delayed one. Delay-loaded DLLs are rare here, but missing one is exactly the
# fault this script exists to prevent.
IMPORT_DIRECTORY = 1
DELAY_DIRECTORY = 13


def read_imports(path):
    """The DLL names an executable or DLL imports. Empty list when unreadable."""
    try:
        data = Path(path).read_bytes()
    except OSError:
        return []
    if data[:2] != b"MZ":
        return []
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        return []
    coff = pe + 4
    sections_count = struct.unpack_from("<H", data, coff + 2)[0]
    optional_size = struct.unpack_from("<H", data, coff + 16)[0]
    optional = coff + 20
    magic = struct.unpack_from("<H", data, optional)[0]
    if magic == 0x20B:  # PE32+
        directory_count_at, directory_at = optional + 108, optional + 112
    elif magic == 0x10B:  # PE32
        directory_count_at, directory_at = optional + 92, optional + 96
    else:
        return []
    directory_count = struct.unpack_from("<I", data, directory_count_at)[0]

    sections = []
    table = optional + optional_size
    for i in range(sections_count):
        size_of, address, raw_size, raw_at = struct.unpack_from("<IIII", data, table + i * 40 + 8)
        sections.append((address, max(size_of, raw_size), raw_at))

    def file_offset(rva):
        for address, size, raw_at in sections:
            if address <= rva < address + size:
                return rva - address + raw_at
        return None

    names = []
    for index in (IMPORT_DIRECTORY, DELAY_DIRECTORY):
        if index >= directory_count:
            continue
        rva = struct.unpack_from("<I", data, directory_at + index * 8)[0]
        if rva == 0:
            continue
        at = file_offset(rva)
        if at is None:
            continue
        # IMAGE_IMPORT_DESCRIPTOR holds the name pointer at offset 12;
        # IMAGE_DELAYLOAD_DESCRIPTOR holds it at offset 4.
        name_at_offset = 12 if index == IMPORT_DIRECTORY else 4
        while at + 20 <= len(data):
            name_rva = struct.unpack_from("<I", data, at + name_at_offset)[0]
            if name_rva == 0:
                break
            name_at = file_offset(name_rva)
            if name_at is None:
                break
            end = data.find(b"\0", name_at)
            if end < 0:
                break
            names.append(data[name_at:end].decode("ascii", "replace"))
            at += 20
    return names


def system_dir():
    for variable in ("SystemRoot", "windir"):
        root = os.environ.get(variable)
        if root:
            return Path(root) / "System32"
    return Path("C:/Windows/System32")


def find_in(dirs, name):
    """The first copy of `name` in `dirs`, matched without case (as Windows does)."""
    for directory in dirs:
        candidate = Path(directory) / name
        if candidate.is_file():
            return candidate
        try:
            for entry in Path(directory).iterdir():
                if entry.name.lower() == name.lower() and entry.is_file():
                    return entry
        except OSError:
            continue
    return None


def main(argv):
    if len(argv) < 3:
        print("usage: copy_runtime_dlls.py <exe-or-folder> <bin-dir> [<bin-dir> ...]")
        return 2
    target = Path(argv[1])
    bin_dirs = [Path(d) for d in argv[2:] if Path(d).is_dir()]
    if not bin_dirs:
        print("copy_runtime_dlls: no toolchain bin folder among", argv[2:])
        return 2

    if target.is_dir():
        roots = sorted(p for p in target.iterdir() if p.suffix.lower() == ".exe")
    else:
        roots = [target]
    if not roots:
        print("copy_runtime_dlls: no executable to inspect in", target)
        return 2
    destination = roots[0].parent

    queue = list(roots)
    seen = set()
    copied, missing = [], []
    while queue:
        current = queue.pop()
        for name in read_imports(current):
            key = name.lower()
            if key in seen:
                continue
            seen.add(key)
            # API sets are descriptions Windows resolves itself.
            if key.startswith(("api-ms-win-", "ext-ms-")):
                continue
            beside = find_in([destination], name)
            if beside is None:
                source = find_in(bin_dirs, name)
                if source is None:
                    if find_in([system_dir()], name) is not None:
                        continue  # a Windows module; never copied
                    missing.append(name)
                    continue
                shutil.copy2(source, destination / source.name)
                copied.append(source.name)
                beside = destination / source.name
            queue.append(beside)

    if copied:
        print("copy_runtime_dlls: added", len(copied), "DLLs:", ", ".join(sorted(copied)))
    else:
        print("copy_runtime_dlls: every import was already beside the program")
    if missing:
        print("copy_runtime_dlls: MISSING (not in the toolchain or on Windows):", ", ".join(sorted(set(missing))))
        return 1
    total = len([p for p in destination.iterdir() if p.suffix.lower() == ".dll"])
    print("copy_runtime_dlls:", total, "DLLs in", destination)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
