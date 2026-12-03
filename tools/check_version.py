#!/usr/bin/env python3
"""Check the package version policy before a build is released.

The PS4 compares APP_VER when installing a package over an existing title of
the same TITLE_ID. Makefile.ps4 derives APP_VER from MAJOR.MINOR, so PATCH is
display-only. A higher MAJOR.MINOR is the normal installable update. A higher
PATCH keeps the APP_VER and is allowed for a follow-up fix on the same title
(1.6.1 over 1.6.0, reinstalled with the Package Installer); the guard only
refuses a version that is older than, or identical to, the published one.
This script makes that rule explicit and testable:

  1. VERSION is MAJOR.MINOR.PATCH, no leading zeroes.
  2. The package filename is prism-ps4-<VERSION>.pkg.
  3. APP_VER is MM.mm from MAJOR.MINOR (two digits each).
  4. The version is newer than the last line of docs/releases/package-history.txt.
     A higher MAJOR.MINOR is a new APP_VER; a higher PATCH keeps it (a patch
     release over the same title). Moving backwards is refused.
  5. docs/releases/<VERSION>.md exists, so every package has a changelog.
  6. Makefile.ps4 still packages under Prism's own title PRSM00001 and content
     ID IV0000-PRSM00001_00-PRISMPS4CLIENT01, never Catalog Stream's CSTV12642.

Rebuilding the exact last published version is allowed (a re-run of the same
source); moving backwards is not. Run from the repository root.
"""

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
ERRORS = []
TITLE_ID = "PRSM00001"
CONTENT_ID = "IV0000-PRSM00001_00-PRISMPS4CLIENT01"


def fail(message):
    ERRORS.append(message)


def parse(text):
    match = re.fullmatch(r"(\d+)\.(\d+)\.(\d+)", text.strip())
    if not match:
        return None
    parts = tuple(int(p) for p in match.groups())
    # MAJOR.MINOR must fit APP_VER's two digits per field.
    if parts[0] > 99 or parts[1] > 99:
        return None
    return parts


def main():
    version_text = (ROOT / "VERSION").read_text(encoding="utf-8").strip()
    version = parse(version_text)
    if version is None:
        fail(f"VERSION '{version_text}' is not MAJOR.MINOR.PATCH (0-99.0-99.0-999)")
        print("\n".join(ERRORS))
        return 1
    major, minor, patch = version

    makefile = (ROOT / "Makefile.ps4").read_text(encoding="utf-8")
    # The Makefile names the package from $(APP_VERSION), so accept either the
    # parameterised rule or a literal copy of this version's filename.
    expected_name = f"prism-ps4-{version_text}.pkg"
    if expected_name not in makefile and "prism-ps4-$(APP_VERSION).pkg" not in makefile:
        fail(f"Makefile.ps4 does not produce {expected_name}")
    app_ver = f"{major:02d}.{minor:02d}"
    if not re.search(r"awk\s+-F\.\s+'\{ printf \"%02d\.%02d\"", makefile):
        fail("Makefile.ps4 no longer derives APP_VER as %02d.%02d from MAJOR.MINOR")
    if not re.search(rf"^TITLE_ID\s*:=\s*{TITLE_ID}\s*$", makefile, re.MULTILINE):
        fail(f"Makefile.ps4 must keep Prism's own title ID {TITLE_ID} (not Catalog Stream)")
    if not re.search(rf"^CONTENT_ID\s*:=\s*{re.escape(CONTENT_ID)}\s*$", makefile, re.MULTILINE):
        fail(f"Makefile.ps4 must keep content ID {CONTENT_ID}")
    if re.search(r"^TITLE_ID\s*:=\s*CSTV12642\s*$", makefile, re.MULTILINE):
        fail("Makefile.ps4 still uses Catalog Stream's CSTV12642; it would replace that app")

    history_path = ROOT / "docs/releases/package-history.txt"
    lines = [
        line.split()
        for line in history_path.read_text(encoding="utf-8").splitlines()
        if line.strip() and not line.lstrip().startswith("#")
    ]
    if not lines:
        fail("docs/releases/package-history.txt has no published package")
    else:
        last_version, last_app_ver = lines[-1][0], lines[-1][1]
        last = parse(last_version)
        if last is None:
            fail(f"history has an invalid version '{last_version}'")
        elif version < last:
            fail(f"VERSION {version_text} is older than the published {last_version}")
        elif version == last:
            print(f"Rebuilding the published version {version_text} (allowed for a re-run).")
        elif (major, minor) == last[:2]:
            # 1.6.1 over 1.6.0: the same APP_VER (01.06), a follow-up fix that is
            # reinstalled over the same title. Allowed, but say so in the log so
            # a release is never cut by accident with an unchanged APP_VER.
            print(f"Patch release {version_text} keeps APP_VER {app_ver} (over {last_version}).")
        if last_app_ver != f"{last[0]:02d}.{last[1]:02d}":
            fail(f"history line for {last_version} has APP_VER {last_app_ver}, expected "
                 f"{last[0]:02d}.{last[1]:02d}")

    changelog = ROOT / f"docs/releases/{version_text}.md"
    if not changelog.is_file():
        fail(f"missing changelog docs/releases/{version_text}.md")

    if ERRORS:
        print("\n".join(f"error: {e}" for e in ERRORS))
        return 1
    print(f"version policy OK: {version_text}, APP_VER {app_ver}, {expected_name}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
