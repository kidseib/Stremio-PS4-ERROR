# Catalog Stream development handoff

Repository: https://github.com/kidseib/Stremio-PS4-ERROR
Active branch: `develop`. `git rev-parse HEAD` on this branch gives the exact
current handoff commit. The latest shipped source checkpoint is
`9dc338b20ed68d0fa14482f10c77ba58b63dd326` (Preview 3).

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

## Current milestone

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
