# Catalog Stream development handoff

Repository: https://github.com/kidseib/Stremio-PS4-ERROR
Active branch: `develop`. `git rev-parse HEAD` on this branch gives the exact
current handoff commit. The latest shipped source checkpoint is
`aa3b926f5669feec1ea3e632038ed451c5a4a295` (Preview 2).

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

## In progress

The next checkpoint strengthens HTTP byte-range playback. The current
backends accept an HTTP 206 response based on its length without checking
its offset. Desktop ordinary downloads and playback use separate HTTP
paths. Cover malformed responses and legitimate range servers with local
fixtures. A live NoTorrent trace has not been supplied.

## Reproduce and publish

- Host build and tests: `./build.sh desktop && ctest --test-dir build --output-on-failure`.
  Dependencies and the lower-level build commands are in [BUILDING.md](BUILDING.md).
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
