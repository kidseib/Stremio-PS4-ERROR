# Catalog Stream development handoff

Repository: https://github.com/kidseib/Stremio-PS4-ERROR
Active branch: `develop`. `git rev-parse HEAD` on this branch gives the exact
current handoff commit. The latest shipped source checkpoint is
`9dc338b20ed68d0fa14482f10c77ba58b63dd326` (Preview 3). The 1.3.0 UI work is
tagged `v1.3.0` (`32306ff`); no PS4 package has been built for it yet.

## Rollback

- [PS4 1.2.0 Preview 1](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.2.0-preview.1),
  source `c643c8b7e648d313fb7414060151e4bc5aa7b9fe`, is the last build with
  explicit GoldHEN 14.02 results. Installation, startup, auth, more than 16
  catalogs, scrolling, general playback, and restart passed. Board
  customization was unverified and some playback/NoTorrent failed.
- [Preview 2](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.2.0-preview.2),
  source `aa3b926f5669feec1ea3e632038ed451c5a4a295`, uses independent title
  ID `CSTV12642` and data directory `/data/catalog_stream_ps4/`. The user
  reported it seemed to work. Detailed console results are still pending.
  Preserve both release tags and their package/checksum links.

## Shipped

Preview 2 applies profile Board weights with per-row diagnostics, bounded
progressive loading, cache status and export, profile switching, and Smart
Stream Selection with optional fallback. OpenOrbis validated the PKG, the
public download SHA256 matched, and 61 host tests passed.
[Console checks and diagnostic export](docs/PREVIEW_2.md).

## 1.3.0 UI milestone: profile picker, cinematic Home, left rail

This is the first checkpoint of the mission's P1/P2 UI work. It is a visual
and interaction rework only; no network, auth or playback behaviour changed
except the WebP decode fix below. Nothing here has run on a PS4 yet.

- **P1 profile-first startup.** New `src/ui/profile_screen.*`: "Who's
  watching?" with the account's real Stremio profile names, a distinct
  tinted initial per profile, the in-use profile dot, a PIN badge, and a
  four-digit keypad for locked profiles. A locked profile is never bypassed:
  a failed authentication keeps the user on the picker with the error and a
  retry/back choice; `startup_profile_pending()` keeps the app on the picker
  until a profile switch succeeds. The picker is also reachable from the rail
  profile block and Settings → "Switch profile" (new first row).
- **P2 navigation.** The bottom tab bar is now a left rail (`tab_bar.*`,
  class name kept): brand, Home/Discover/Search/Library/Settings with an
  accent bar and focus fill, and a profile block that opens the picker. All
  tabs use `tabs::content_left()/content_right()/content_bottom()` instead of
  the old fixed margins.
- **P2 Home.** `home_screen.*` was rewritten: a hero panel built from the
  focused card's own metadata (backdrop, IMDb badge, `2008–2013 · 49m ·
  Crime, Drama, Thriller`, two-line synopsis, watch progress) that folds to a
  slim title band with an opaque backdrop as focus moves deeper into the
  rows; 8-column poster rows with compact captions, per-row focus memory and
  rows scrolled under the header band. `Card` gained `backdrop`, and
  `MetaItem` gained `released`, `genres`, `runtime`, `imdb_rating` and
  `info_line()`; hero metadata is fetched once per focused title, debounced
  0.22 s, with one retry after add-ons load.
- **Remember last profile (default off).** Settings → "Remember last
  profile" toggles a stored preference (`profile-prefs.json` beside the
  session). When on, launch signs straight in to the last profile; a locked
  profile is only preselected, so its PIN is still asked, and a profile that
  no longer exists falls back to the picker. Signing out forgets the profile
  but keeps the preference. The switch itself still uses AuthenticateProfile.
- **P3 details pass.** The details page now shows the title's IMDb rating and
  `year · runtime · genres` (from the new `MetaItem` fields), and replaces the
  bare "No streams returned by your add-ons" line with a panel that says what
  happened and what to try next.
- **Heap-corruption fix.** `src/net/images.cpp` wrote past the last row of
  decoded WebP posters because `sws_scale` was given the packed width as its
  stride. It now decodes into a 64-byte-aligned padded stride and repacks.
  Before the fix the app aborted in `images::update()` (`free(): invalid next
  size`); 600 frames at 1920x1080 with posters and screenshots now run clean.
- Screenshots in [docs/screenshots](docs/screenshots) were rendered headlessly
  from the real screens (Xvfb + Mesa llvmpipe): `home-hero.png`,
  `home-collapsed.png`, `discover.png`, `search.png`, `library.png`,
  `settings.png`, `details.png`, `profiles.png`, `profile-pin.png`, and
  `baseline-home.png` for comparison. The picker screenshots use the `STREMIO_PS4_DEMO_PROFILES`
  dev-only roster, because the headless host has no Stremio account. That
  fixture is compiled only into `STREMIO_DEV` desktop builds.
- **Release status.** Tag `v1.3.0` exists at `32306ff` and the prerelease
  "PS4 1.3.0 Preview 1 — source checkpoint" is published without an asset:
  this host has no OpenOrbis toolchain, and GitHub Actions reports no workflow
  runs for the repository, so no PKG could be produced or verified here. Build
  with `./build.sh ps4`, validate with `PkgTool.Core pkg_validate`, then attach
  the package to that release (or publish `ps4-1.3.0-preview.1` per the notes
  below) before asking the owner to test.
- Host: app builds, 66 tests pass. Verified by screenshot: hero metadata and
  progress, panel collapse, rail focus, Discover/Library/Settings layout,
  picker layout and PIN sheet. Not yet verified anywhere: real account
  profiles, a real PIN, Kids restrictions, console rendering of the rail and
  hero, controller feel, and performance on PS4.

## Preview 3 range hardening

- Both HTTP backends now validate each 206 response against the requested
  byte offset and reject ambiguous response headers. The player retries
  short reads and checks the resource size before caching a block. It
  discards HTTP error bodies and avoids downloading a full response to a
  nonzero seek that the server ignored.
- Authenticated API POST requests do not follow redirects. Public GET
  redirects still work.
- 66 host tests passed, including five range parser/reader regressions.
  The libcurl loopback test passed normal playback redirects, exact and
  mismatched offsets, ignored ranges, denied responses, and POST redirect
  containment. Run it through CTest with Python 3 installed, or directly:
  `c++ -std=c++17 tests/http_transport_fixture.cpp src/net/{http_curl,urls}.cpp $(curl-config --cflags --libs) -o /tmp/catalog-http-test && python3 tests/http_transport_fixture.py /tmp/catalog-http-test`.
- [Preview 3](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.2.0-preview.3)
  is published. The exact source commit is `9dc338b20ed68d0fa14482f10c77ba58b63dd326`.
  OpenOrbis validated the package and confirmed title ID `CSTV12642`.
  The public download matched SHA256
  `25adaba60a30b6b48c47362e784f1f20071555eb55af6675f957449ab06cef5c`.
  Package and checksum are pinned to asset commit
  `3ea47af11e24f5c90f7e445ba26c2f243287dc90` because live release uploads
  still returned 401. A live NoTorrent trace has not been supplied.

## Reproduce and publish

- Host build and tests: `./build.sh desktop && ctest --test-dir build --output-on-failure`.
  Dependencies are in [BUILDING.md](BUILDING.md). On a shell with only g++,
  the HarfBuzz headers from the PS4 dependency build, and the host HarfBuzz
  runtime, reproduce the 66-test run with:
  ```sh
  g++ -std=c++17 -O1 -pthread -Iharfbuzz_ps4/install/include/harfbuzz \
    -o /tmp/catalog-stream-tests tests/main.cpp tests/fakes.cpp tests/test_*.cpp \
    src/core/{charset,diagnostics,json,models,stremio,stream_selection,subtitles}.cpp \
    src/render/bidi.cpp src/net/{urls,range_reader}.cpp \
    src/torrent/{bencode,magnet,sha1}.cpp -l:libharfbuzz.so.0
  /tmp/catalog-stream-tests
  ```
- PS4 build: `./build.sh ps4`, or `OO_PS4_TOOLCHAIN=/path/to/PS4Toolchain ./build.sh ps4 --local`.
  Use the pinned OpenOrbis 0.5.4/LLVM 18 toolchain. Validate with
  `"$OO_PS4_TOOLCHAIN/bin/linux/PkgTool.Core" pkg_validate <pkg>` and generate
  `SHA256SUMS.txt` with `sha256sum <pkg> > SHA256SUMS.txt`.
- Publish a new `ps4-1.2.0-preview.N` prerelease targeting the tested commit.
  The connector can create releases and push commits, but
  `uploads.github.com` returned 401. If it remains blocked, place the
  package/checksum on a separate `release-assets/ps4-1.2.0-preview.N`
  branch and link both immutable raw URLs from the prerelease. Download the
  public package and check its hash before publishing.
- Update this file and push each stable checkpoint. Keep unfinished work
  explicit. Do not record assumed hardware results.

## Remaining console validation

New in this checkpoint and unverified on hardware: the picker on a real
account (names, avatars, a locked profile and its PIN, Kids restrictions), the
remember-last-profile preference staying off by default, the rail on a
controller (left/right hand-off to content, L1/R1 still switching tabs), the
Home hero following the focus, its collapse, and frame rate with eight
posters per row at 1080p.

Compare desktop Board hide, rename, reorder, Square refresh, restart and
profile isolation. Verify NoTorrent and startup/seek performance against
Preview 1. For an anomaly, capture the step, HTTP status or exact on-screen
error, and export `/data/catalog_stream_ps4/diagnostics.txt`. Native Kids
profile restrictions and inactivity re-locking are unverified.

For the next playback checkpoint, compare the same NoTorrent title/source
between Preview 2 and Preview 3, then repeat on a known-good source. A 200
response to a nonzero seek indicates a provider that ignores ranges. A 403
or 429 should be investigated as provider authorization or rate limiting.
Invalid or changing Content-Range feeds should be reproduced locally
before changing the reader. Keep Preview 1 as the last explicitly tested
rollback package.
