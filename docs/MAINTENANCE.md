# Repository maintenance report — 4–5 December 2026

The 4 December pass tidied the repository on `kidseib/Stremio-PS4-ERROR`:
no feature, UI redesign, provider or playback change, no version bump and **no
new release**, from baseline `854b7fe` (`develop`) with 1.8.17 Preview 1
published. The branch consolidation that followed on 5 December is recorded
under [Branch consolidation](#branch-consolidation-5-december-2026); everything
from **Starting inventory** down describes the 4 December checkpoint.

## Branch consolidation (5 December 2026)

`main` is the only permanent development branch and the repository default;
the `release-assets/*` heads are immutable asset stores, not places to work.
Release tags are the version checkpoints and the rollback points;
`docs/releases/README.md` maps every tag to its package.

| Ref | State | Policy |
|---|---|---|
| `main` | authoritative, green CI | Develop here |
| `release-assets/ps4-1.2.0-preview.1/.2/.3` | asset-only commits holding the 1.2.0 packages | **Keep** — those release notes download them by commit SHA |
| `develop`, `board-sync`, `preview-2`, `prism-1.7.0` | retired 5 December 2026; each tip kept as a tag of the same name | Do not recreate as branches |

`develop` was merged into `main` (`cca5bb6`) with the old `main` and `develop`
as parents; the merged tree is identical to `5289bbd`, so no source, build or
test behaviour changed. Nothing was rebased or force-pushed. The two conflicts
were resolved toward `develop`: `VERSION`, where 1.9.1 supersedes the old
`main`'s 1.1.0, and `screenshots.yml`, where the current workflow — the
eight-screen canonical set from a loopback demo add-on, the profile picker and
its PIN sheet, one render per ref — supersedes the seven-shot first copy added
to `main` for manual dispatch. All four retired branches were deleted only
after their tips were tagged: `develop` (`5289bbd`) by this merge, the other
three because they were already contained in it. Those tags keep the
`blob/<branch>/...` links in the 1.2.0 release notes working, with tips
`board-sync` (`c643c8b`), `preview-2` (`aa3b926`) and `prism-1.7.0`
(`237736b`).

A temporary branch is allowed only for work that cannot go straight to `main`;
it must be opened as a pull request, merged, and deleted afterwards.

## Starting inventory

| Item | Value |
|---|---|
| Working tree | 66 MB (`du -sh .`) |
| Tracked files | 318 |
| `docs/screenshots/` | 41 MB, 61 PNGs |
| `assets/` | 23 MB, 25 font files (Noto CJK is 19 MB) |
| Untracked or ignored files | none — the checkout was already clean |
| `.git` | a worktree pointer to shared storage; GitHub reports the repository as 147,740 KB |
| Branches, 4 Dec inventory | 8 (`develop`, `main`, `preview-2`, `prism-1.7.0`, `board-sync`, three `release-assets/*`) |
| Tags | every package tag from `ps4-1.2.0-preview.3` to `ps4-1.8.17-preview.1`, plus the source-only `v1.3.0` |
| Workflows | 2 (`build.yml`, `screenshots.yml`) |
| Last CI on `develop` | run 47337039026 at `854b7fe`: success |

The checkout had no build directories, object files, duplicate packages, logs or
downloaded archives, so there was nothing disposable to delete outside version
control. The reclaimable space was tracked junk and unused documentation assets.

Dependencies were left untouched: FFmpeg 7.1 and HarfBuzz 14.6.0 are fetched by
sha256-pinned scripts, the OpenOrbis toolchain and OpenSSL 1.1 are pinned in
`tools/docker/Dockerfile`, and the bundled fonts/stb/fontTools licences stay in
`assets/` and `third_party/`. No dependency, lockfile or toolchain version was
changed. There are no credential files in the tree: CI uses repository secrets,
and `.env`/`.env.*` are now ignored so a local key cannot be committed by
accident. Outside the checkout, only disposable build scratch under `/tmp` was
used; no credential, environment file or secret was read, printed or written.

## Removed

Sixteen tracked files, **12,679,398 bytes** (12.7 MB):

| File | Bytes | Why |
|---|---:|---|
| `docs/screenshots/back-home-return.png` | 2,222,433 | Unreferenced |
| `docs/screenshots/unified-off.png` | 2,092,033 | Unreferenced |
| `docs/screenshots/rail-focused.png` | 2,040,320 | Unreferenced |
| `docs/screenshots/baseline-home.png` | 1,795,342 | Unreferenced |
| `docs/screenshots/save-actions-184.png` | 1,446,491 | Unreferenced |
| `docs/screenshots/provider-details-184.png` | 1,460,840 | Unreferenced |
| `docs/screenshots/stremio-from-server-184.png` | 200,494 | Unreferenced |
| `docs/screenshots/provider-home-130.png` | 195,210 | Unreferenced |
| `docs/screenshots/provider-home.png` | 189,669 | Unreferenced |
| `docs/screenshots/watch-later-184.png` | 189,864 | Unreferenced |
| `docs/screenshots/unified-home.png` | 179,111 | Unreferenced |
| `docs/screenshots/profile-controls.png` | 170,098 | Unreferenced |
| `docs/screenshots/provider-grid.png` | 165,146 | Unreferenced |
| `docs/screenshots/profile-policy-187.png` | 165,475 | Unreferenced |
| `docs/screenshots/jellyfin-episodes.png` | 147,426 | Unreferenced |
| `tools/__pycache__/mock_jellyfin.cpython-312.pyc` | 19,446 | Generated bytecode accidentally committed |

“Unreferenced” was checked against every Markdown file, workflow, text file and
the release-screenshot list in `build.yml`: no document, release body or CI step
names them. The six largest account for 11.1 MB of the saving. All sixteen remain
in Git history (`git checkout 854b7fe -- <path>` restores one), so removing them
shrinks the checkout, not the repository's historical objects.

**After:** working tree **54 MB**, so 12.7 MB were reclaimed (about 19% of the
checkout at this checkpoint). The only large content left is required: the Noto CJK font (19 MB,
bundled into the package) and the referenced screenshots (28 MB).

## Repository consolidation

### Code

The desktop build was compiled with warnings visible. It had exactly three, all
real:

- `src/main.cpp` — unused `in_player` local removed.
- `src/ui/display_settings_screen.cpp` — unused `hints_text` string removed.
- `src/ui/provider_screen.cpp` — signed/unsigned comparison made explicit with
  `static_cast<size_t>(limit)`; same result, no behaviour change.

One genuine duplicate utility existed: three percent-encoders, two of them
byte-identical (`torrent/magnet.cpp:url_encode` and
`providers/jellyfin.cpp:percent_encode`) and one a superset
(`models::uri_encode`). They now share `urls::encode_component` and
`urls::encode_unreserved` in `src/net/urls.{h,cpp}`, each keeping its original
character set:

- `encode_component` keeps `A-Z a-z 0-9 - _ . ! ~ * ' ( )` (the stremio-core
  `URI_COMPONENT_ENCODE_SET`).
- `encode_unreserved` keeps `A-Z a-z 0-9 - _ . ~` (RFC 3986 unreserved).

The existing `models_uri_encode`, magnet construction and Jellyfin `SearchTerm`
tests all still pass unchanged, and new cases in `tests/test_urls.cpp` pin both
character sets directly, including high bytes. The encoder tests ASCII
explicitly instead of using locale-dependent `isalnum()`, so a future
`setlocale()` cannot start letting bytes ≥ 0x80 through an escape. The one observable edge-case difference is an
embedded NUL byte, which the shared helper encodes as `%00` where the old
`models` copy passed it through; a NUL cannot occur in these URLs, so no
request changes. No build-list, header dependency or link change was needed.

Stale product strings were corrected without touching identity or behaviour:
the startup log line, the stderr/log prefix (`[catalog_stream_ps4]` → `[prism]`),
the desktop window title, the `diagnostics.txt` header and the top-of-file
comment in `main.cpp`. The PS4 title ID, content ID, `/data/prism_ps4/`, the log
path and the one-time migration from `/data/catalog_stream_ps4/` are unchanged.
Catalog Stream remains credited as the upstream project in the About screen and
in `docs/HISTORY.md`.

### Ignore rules

`.gitignore` grew from four entries to cover the actual regeneration paths:
`build/`, `build_ps4/`, `ffmpeg_ps4/`, `harfbuzz_ps4/`, `dist/`, CMake leftovers,
`*.pkg`/`*.gp4`/`SHA256SUMS.txt`, Python caches, `.demo-data/`,
`.demo-profiles/`, `shots/`, logs, and editor/OS noise.

### Documentation

- `HANDOFF.md`: 960 lines of dated release log replaced by a current-state
  handoff — checkpoint, current/rollback packages, verified versus unverified
  status, architecture invariants, known bugs (including the black-screen
  timeline and candidate fixes), next priorities and working rules.
- `docs/HISTORY.md` (new): the dated release-by-release sections moved out of
  the old handoff, preserving the historical record.
- `docs/ROADMAP.md`: milestone timeline replaced by one authoritative
  Completed / Partial / Outstanding list, plus the hardware checklist and
  explicit non-goals. Stale “Release 1.0 / tag v1.0.0” instructions removed;
  unfinished items (aggregate Discover, search paging, collection sync, season
  picker, next-episode card, `--test` builds, NoTorrent) retained.
- `README.md`: Prism-first product page with the current download, a screenshot
  table, install steps, features, limitations, credits and licence; historical
  rename detail shortened and linked to `docs/HISTORY.md`.
- `docs/releases/README.md` (new): index of every note with current/rollback/
  superseded status and the immutable-record policy.
- `BUILDING.md`: title, `/data/prism_ps4.log` and `/data/prism_ps4/` corrected,
  `src/providers` added to the folder map, version-policy wording matched to
  `tools/check_version.py`, release steps moved from `main` to `develop` (and
  back to `main` on 5 December, when it became the only development branch).
- `CONTRIBUTING.md`, `docs/ARCHITECTURE.md`, `docs/DESIGN.md`: Prism naming and
  current data paths; ARCHITECTURE gained an identity/storage section.
- `docs/BOARD_SYNC.md`: marked historical like `docs/PREVIEW_2.md`.

## GitHub organization

Repository metadata was updated from the generic “Stremio for the PS4” to a
Prism-specific description and topics; the repository name itself was left
alone because renaming it would break published release URLs and every existing
link.

### Branches

Branch state is kept in [Branch consolidation](#branch-consolidation-5-december-2026)
at the top of this report, which is newer than this checkpoint.

### Tags and releases

Nothing was moved or replaced. The package current at this checkpoint (1.8.17),
the recommended rollbacks (1.8.7 and 1.8.4), the intermediate 1.8.14–1.8.16
builds and the older previews all remain downloadable;
`docs/releases/README.md` says which is which. `package-history.txt` is still
the authoritative checksum record.

## CI review

- **Two workflows, no duplication of work.** `build.yml` is the gate (PS4
  package in the pinned image, desktop build, unit tests, live Jellyfin checks,
  and a publish job that only runs after both jobs pass and re-downloads the
  asset). `screenshots.yml` is a manual visual-evidence tool. They share apt
  package lists but run different jobs, so no consolidation was warranted.
- **Triggers are deliberate.** `build.yml` builds `main`, agent branches
  (`freebuff/**`) and `v*` tags, and runs on pull requests so any other
  temporary branch is checked before it lands. `develop` was the one trigger
  removed with the consolidation, because the branch it named no longer exists.
- **Changes made:** `screenshots.yml` now has a per-ref concurrency group, so
  two manual runs on the same ref queue instead of repeating the same 45-minute
  Xvfb/Mesa render in parallel. Both `build.yml` jobs now run
  `tools/check_sources.py` before building, which fails if the desktop and PS4
  source lists disagree about a shared file. Nothing else changed; the release
  gate, pinned toolchain, caches and checksum verification are intact.
- **Version policy:** `tools/check_version.py` passes on the unchanged 1.8.17
  tree (`Rebuilding the published version … allowed for a re-run`), so a
  maintenance push does not turn `main` red.

## Verification

All commands were run in this checkout after the changes:

| Check | Command | Result |
|---|---|---|
| Configure | `cmake -S . -B /tmp/maint-dev -DCMAKE_BUILD_TYPE=RelWithDebInfo` | success |
| Desktop build | `cmake --build /tmp/maint-dev -j2` | success, **0 warnings** |
| Unit tests | `/tmp/maint-dev/stremio_ps4_tests` | **161 tests, 0 failed** |
| CTest suite | `ctest --test-dir /tmp/maint-dev --output-on-failure` | **2/2 passed** (unit + HTTP transport fixture) |
| Live Jellyfin | two `mock_jellyfin.py` servers on 18096/18097, then `jellyfin_live` | **PASS, 0 failures** |
| Version policy | `python3 tools/check_version.py` | OK: 1.8.17, APP_VER 01.08 |
| Published asset | downloaded `prism-ps4-1.8.17.pkg` + `SHA256SUMS.txt`, `sha256sum -c` | **OK**, 40,304,640 bytes |
| CI on the pushed tree | run [47386484715](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47386484715) in this series | **success**: PS4 package built, `pkg_validate`d, metadata-checked and uploaded as an artifact; desktop build, unit tests, live Jellyfin and dev build passed; publish skipped. Each later push runs the same pipeline; the latest green Build run on the current branch is the current evidence. |

**Not run locally:** a PS4 package build (no Docker/Podman or OpenOrbis
toolchain) and any rendered UI check (no X server/Xvfb/EGL device). CI supplied
the package build and validation above; the local checks cover the desktop
build, tests and live Jellyfin client. Neither the CI artifact nor the published
1.8.17 package has been run on a console.

## Remaining risks

- **The tree is ahead of the published binary.** The changes are string,
  dead-code and encoder-refactor only; CI built and validated a test package,
  but nothing was published, so the next release is still a normal release with
  its own notes and full CI.
- **Git history keeps the removed blobs.** The checkout is smaller; the
  repository's object database and GitHub's reported size are not. Only a
  history rewrite would change that, and that is explicitly out of scope.
- **Hardware verification is still missing**, including the intermittent black
  screen. This pass did not attempt to fix playback and did not confirm it.
- **Release facts are repeated** in the README download block, the HANDOFF table
  and the release index. That is convenient for readers but must be updated
  together; `package-history.txt` remains the authoritative record.
- **Two build files still list sources separately.** `tools/check_sources.py`
  now runs in both CI jobs and fails if a shared source is missing from either
  list, a listed file does not exist, or a tracked `src/**/*.cpp` is built
  nowhere. The lists agree today (the intentional differences are the platform
  backends, AvPlayer and the torrent sources CMake groups in
  `TORRENT_SOURCES`). Generating one list would remove the duplication entirely,
  but rewriting both build files in a pass that cannot exercise the PS4
  toolchain locally was judged unsafe; the guard closes the silent-breakage
  risk without changing packaging.

## Reproduce

Build and test commands are in [BUILDING.md](../BUILDING.md) and the
[HANDOFF working rules](../HANDOFF.md#working-rules); the preflight is
`python3 tools/check_sources.py` followed by
`python3 tools/check_version.py`.
