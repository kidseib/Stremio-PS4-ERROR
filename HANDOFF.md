# Catalog Stream development handoff

Repository: https://github.com/kidseib/Stremio-PS4-ERROR
Active branch: `develop`. `git rev-parse HEAD` on this branch is the exact
current handoff commit.

Latest shipped package: [ps4-1.3.0-preview.1](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.3.0-preview.1),
built from `6217ae3bde41df252c70c776b29d48cdcfdbbaf7` by GitHub Actions run
[47048657525](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47048657525),
validated with `PkgTool.Core pkg_validate`, and published with a checksum that
was re-verified against the public download.

## Rollback

Every one of these is installable and keeps its package; do not delete them.

- **ps4-1.3.0-preview.1** — 39,452,672 bytes, SHA256
  `5e2093c47d2993d725acf9f48a1c9a9b3eb09f5590b67fc7f9ecd76b5adec359`. New
  profile picker, rail and Home. Not yet tested on a console.
- [PS4 1.2.0 Preview 1](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.2.0-preview.1),
  source `c643c8b7e648d313fb7414060151e4bc5aa7b9fe`, is the last build with
  explicit GoldHEN 14.02 results. Installation, startup, auth, more than 16
  catalogs, scrolling, general playback, and restart passed.
- [Preview 2](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.2.0-preview.2),
  source `aa3b926f5669feec1ea3e632038ed451c5a4a295`, independent title ID
  `CSTV12642` and data directory `/data/catalog_stream_ps4/`.
- [Preview 3](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.2.0-preview.3),
  source `9dc338b20ed68d0fa14482f10c77ba58b63dd326`, validated PKG with the
  HTTP range hardening below.
- `v1.3.0` is the 1.3.0 *source* checkpoint only; it has no package and is
  superseded by `ps4-1.3.0-preview.1`.

## Cloud build and release pipeline

This is the part that was broken and is now fixed. **Why nothing had ever
been built:** `.github/workflows/build.yml` only listened to pushes to `main`,
`v*` tags and pull requests. All development happens on `develop`, so every
commit there produced no workflow run at all — the repository had zero runs
until 2026-12-03, which is why 1.3.0 shipped as source only. Actions itself was
enabled and unrestricted; the trigger list was the whole problem.

The workflow now:

- builds on pushes to `main`, `develop` and `freebuff/**`, on `v*` tags, on
  pull requests, and on manual dispatch;
- gives every run two jobs: the PS4 package (inside the pinned Docker image:
  Ubuntu 24.04, LLVM 18, OpenOrbis 0.5.4, OpenSSL 1.1 for PkgTool.Core) and
  the desktop build plus unit tests;
- caches FFmpeg and HarfBuzz, so a warm package run takes about three minutes
  (a cold one about four);
- validates the package with the toolchain's own `PkgTool.Core pkg_validate`,
  greps `param.sfo` for `CSTV12642` and
  `IV0000-CSTV12642_00-CATALOGSTREAMPS4`, writes `SHA256SUMS.txt`, and uploads
  both as the `stremio-ps4-<version>` artifact (90 days);
- on a tag or a dispatch with `release_tag`, publishes a release with the
  package, the checksum and the main screenshots, then downloads the published
  package and checks its SHA256 against the built file. A release that exists
  therefore has a verified asset.
- appends the changelog from `docs/releases/<version>.md` to the release notes.

Visual evidence is a separate manual workflow, `.github/workflows/screenshots.yml`:
it builds the developer app, drives it through the tabs under Xvfb with Mesa and
uploads `screenshots` as an artifact. Start it from the Actions tab, or
`gh workflow run screenshots.yml --ref develop`. Note that GitHub only lists a
workflow for dispatch when the file exists on the **default branch**, which is
why that one file is also on `main`; the run still renders the ref it is
dispatched with. Downloads of the artifact need a token (the connector's
artifact download works).

Publish a preview without touching a console or a local toolchain:

```sh
gh workflow run build.yml --ref develop \
  -f version=1.3.0 -f release_tag=ps4-1.3.0-preview.1 -f prerelease=true
```

or use the API (this is what the connector does):

```sh
curl -X POST -H "Authorization: Bearer $TOKEN" \
  https://api.github.com/repos/kidseib/Stremio-PS4-ERROR/actions/workflows/build.yml/dispatches \
  -d '{"ref":"develop","inputs":{"version":"1.3.0","release_tag":"ps4-1.3.0-preview.1","prerelease":"true"}}'
```

A `v*` tag publishes a stable release named after the tag. Branches that only
need a testable build need no tag: push, then download the run's artifact.

Building without Docker on a Linux host (what this development host does):

```sh
export OO_PS4_TOOLCHAIN=/path/PS4Toolchain      # pinned v0.5.4, llvm-18 asset
./build.sh ps4 --local                         # builds, validates, hashes
```

`./build.sh ps4` (both paths) now ends with `make -f Makefile.ps4 validate`:
`PkgTool.Core pkg_validate` plus `build_ps4/SHA256SUMS.txt`. A package that
fails validation never reaches a release. On a host with no root, LLVM 18,
nasm and the OpenOrbis tarball can be unpacked into a prefix and used the same
way; that is how the local package on this host was produced.

## 1.3.0 UI milestone: profile picker, cinematic Home, left rail

Packaged as `ps4-1.3.0-preview.1`. This is a visual and interaction rework; no
network, auth or playback behaviour changed except the WebP decode fix below.
Nothing here has run on a PS4 yet.

- **P1 profile-first startup.** `src/ui/profile_screen.*`: "Who's watching?"
  with the account's real Stremio profile names, a tinted initial per profile,
  the in-use dot, a PIN badge and a four-digit keypad for locked profiles. A
  locked profile is never bypassed: a failed PIN keeps the user on the picker
  with the error and a retry. `startup_profile_pending()` holds the app on the
  picker until a profile switch succeeds. Reachable from the rail profile
  block and Settings → "Switch profile".
- **P2 navigation.** The bottom tab bar is a left rail (`tab_bar.*`, class name
  kept): brand, Home/Discover/Search/Library/Settings with an accent bar and
  focus fill, and a profile block that opens the picker. All tabs lay
  themselves out with `tabs::content_left()/content_right()/content_bottom()`.
- **P2 Home.** `home_screen.*` builds a hero from the focused card's metadata
  (backdrop, IMDb badge, `2008–2013 · 49m · Crime, Drama, Thriller`, two-line
  synopsis, watch progress) that folds to a slim title band with an opaque
  backdrop; eight poster columns, compact captions, per-row focus memory, rows
  scrolling under the header band, hero metadata fetched once per title and
  retried once after add-ons load.
- **Remember last profile (default off).** Settings toggles
  `profile-prefs.json` beside the session. When on, launch signs straight in to
  the last profile; a locked profile is only preselected, so its PIN is still
  asked; a deleted profile falls back to the picker. Signing out forgets the
  profile but keeps the preference.
- **P3 details pass.** IMDb rating and `year · runtime · genres` on the details
  page, and a "No playable sources" panel instead of a bare line.
- **Heap-corruption fix.** `src/net/images.cpp` passed the packed width as
  `sws_scale`'s stride, writing past the last row of decoded WebP posters. It
  now decodes into a 64-byte-aligned padded stride and repacks. Before the fix
  the app aborted in `images::update()` (`free(): invalid next size`).

## Post-release checkpoint: Search empty states

`src/ui/search_screen.*` now draws a panel in the results column when there is
nothing to list — "Search your catalogs" before typing, an animated
"Searching…" while the debounce is still running or catalogs are answering, and
"No results" with the query and what to try next. Previously the results column
was blank and a single muted line sat above nothing.

Verified: `47049262251` (`1b54368`) is green — PS4 package built, validated and
uploaded, desktop build plus unit tests passed. The `Screenshots` workflow
rendered the real screen (`docs/screenshots/search.png`, and
`docs/screenshots/search-results.png` for a query with hits). **Not** in
`ps4-1.3.0-preview.1`: bump `VERSION` (1.3.1) before cutting the next package so
PS4 treats it as an update of the same title ID.

## Preview 3 range hardening (unchanged in 1.3.0)

- Both HTTP backends validate each 206 response against the requested byte
  offset and reject ambiguous response headers. The player retries short reads
  and checks the resource size before caching a block. Authenticated API POST
  requests do not follow redirects; public GET redirects still work.
- 66 host tests, including five range parser/reader regressions. The libcurl
  loopback test covers normal playback redirects, exact and mismatched offsets,
  ignored ranges, denied responses and POST redirect containment:
  `c++ -std=c++17 tests/http_transport_fixture.cpp src/net/{http_curl,urls}.cpp $(curl-config --cflags --libs) -o /tmp/catalog-http-test && python3 tests/http_transport_fixture.py /tmp/catalog-http-test`.

## Reproduce and publish

- Desktop build and tests: `./build.sh desktop && ctest --test-dir build --output-on-failure`.
  Dependencies are in [BUILDING.md](BUILDING.md). The CI `desktop` job does
  exactly this on every run.
- PS4 package: `./build.sh ps4` (Docker) or
  `OO_PS4_TOOLCHAIN=… ./build.sh ps4 --local`. Both validate and hash the
  package. See "Cloud build and release pipeline" above for publishing.
- Update this file and push each stable checkpoint. Keep unfinished work
  explicit. Do not record assumed hardware results.

## Next work (not started)

- **Search result row titles.** Rows in Search are labelled with the catalog's
  own name ("Popular - Movie"), so a search result looks like a board row. They
  should name the add-on that answered (or say "Search results").
- **Home hero spacing.** At 1080p the `S2 · E5 · 27 min left` line sits very
  close under the two-line synopsis. Worth a few pixels when the hero is next
  touched.
- **NoTorrent 404 / `0x80951D78`.** Untouched since Preview 3; needs a console
  trace or a diagnostics export, not a guess.
- **Compatibility labels.** Audit that every `smart::Rating` reads honestly on a
  10-foot screen before the next release notes claim anything about filtering.

## Remaining console validation

Nothing in 1.3.0 has been run on a console. Unverified: the picker against a
real account (names, avatars, a locked profile and its PIN, Kids restrictions),
remember-last-profile staying off by default, the rail on a controller
(left/right hand-off to content, L1/R1 still switching tabs), the Home hero
following focus and collapsing, and frame rate with eight posters per row at
1080p.

Compare desktop Board hide, rename, reorder, Square refresh, restart and
profile isolation. Verify NoTorrent and startup/seek performance against
Preview 1. For an anomaly, capture the step, HTTP status or exact on-screen
error, and export `/data/catalog_stream_ps4/diagnostics.txt`. Native Kids
profile restrictions and inactivity re-locking are unverified.

For the next playback checkpoint, compare the same NoTorrent title/source
between Preview 2 and Preview 3, then repeat on a known-good source. A 200
response to a nonzero seek indicates a provider that ignores ranges; a 403 or
429 is authorization or rate limiting. Keep Preview 1 as the last explicitly
tested rollback package.
