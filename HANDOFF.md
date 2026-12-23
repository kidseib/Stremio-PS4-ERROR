# Prism development handoff

Prism is an independent, native media centre for jailbroken PS4 consoles. One
C++17 codebase builds the PS4 package (OpenOrbis, Piglet, FFmpeg) and a desktop
build (SDL2) used only for development and regression testing.

- **Repository:** https://github.com/kidseib/Stremio-PS4-ERROR
- **Branches:** `main` is the default published-source branch; `dev` is the ongoing integration branch. Release tags remain immutable.
- **Checkpoint:** the commit that adds this file. `git log -1` is authoritative;
  this document intentionally does not repeat a SHA that goes stale.
- **Current package:** 1.9.12 (Alpha 1.2.17) — see below.
- **Master engineering plan:** [docs/MASTER_PLAN.md](docs/MASTER_PLAN.md).
- **Long-form release history:** [docs/HISTORY.md](docs/HISTORY.md).
- **Next providers:** [docs/PROVIDER_PIPELINE.md](docs/PROVIDER_PIPELINE.md).
- **Release index and checksums:** [docs/releases/README.md](docs/releases/README.md),
  [docs/releases/package-history.txt](docs/releases/package-history.txt).

## Repository consolidation (8 December 2026)

The owner requested exactly two permanent branches: `main` for published
source, `dev` for development. Integrate and validate changes on `dev`;
promote accepted code to `main` by fast-forward or merge, never force-push.
A branch push builds but does not publish. Release tags and explicit release
dispatch are the publishing inputs; existing tags are never moved. Before retiring the older asset-only branches, preserve the exact commits by
archival tags so historical package links remain reachable.

## Current package and rollback

| Role | Tag | Package | Size | SHA256 |
|---|---|---|---|---|
| Current alpha | `ps4-alpha-1.2.17` | `prism-ps4-alpha-1.2.17.pkg` | 42,860,544 | `0423f2254f4e6d5221ec5333aa64672fb1133ea61e585e9055b3246d2def7df7` |
| Rollback alpha | `ps4-alpha-1.2.16` | `prism-ps4-alpha-1.2.16.pkg` | 42,860,544 | `7f5f1d9f02e72773cebc36724a526b9489bbf5dd8b7e9a2cc1010ff57420ccdd` |
| Rollback alpha | `ps4-alpha-1.2.15` | `prism-ps4-alpha-1.2.15.pkg` | 42,205,184 | `f48113b82f7e380d43d7262825c193d2b534a2af81194d7c441562d4688cbc4d` |
| Rollback alpha | `ps4-alpha-1.2.14` | `prism-ps4-alpha-1.2.14.pkg` | 42,205,184 | `5939cf1badd7c2d4f881e9f1cf307e5eae031c47a5ac8f909fbcb6ee4c7e0e36` |
| Rollback alpha | `ps4-alpha-1.2.13` | `prism-ps4-alpha-1.2.13.pkg` | 42,139,648 | `ee56ad1c3a97ff834d5f1ad2a96667615be4acbb60ce82f5c7c246cad10585d4` |
| Rollback alpha | `ps4-alpha-1.2.12` | `prism-ps4-alpha-1.2.12.pkg` | 42,008,576 | `0f0ca00bbdcb9efdbdc5ff51ce468625d7587118f39fbfcb750741413cf908be` |
| Rollback alpha | `ps4-alpha-1.2.11` | `prism-ps4-alpha-1.2.11.pkg` | 42,008,576 | `3de5910a5e957a32f0f2d2b9463ccbed6901c533741463574e8ccdd03ebb8e5b` |
| Rollback alpha | `ps4-alpha-1.2.10` | `prism-ps4-alpha-1.2.10.pkg` | 41,877,504 | `757fe954bd4bfcc23c5b83f584e0eedf1dc9f614bab63ad9b3376c4a0d16cc19` |
| Rollback alpha | `ps4-alpha-1.2.9` | `prism-ps4-alpha-1.2.9.pkg` | 41,746,432 | `5f3e2c1efe34e61f5545260b16e9fc8510f1056270c46bd87efb995f1e0e5750` |
| Rollback alpha | `ps4-alpha-1.2.7` | `prism-ps4-alpha-1.2.7.pkg` | 41,746,432 | `828c26d1dd590105d388d517a1868a1c6c00abe3fe5c8c203f8bea365bdb0942` |
| Rollback alpha | `ps4-alpha-1.2.6` | `prism-ps4-alpha-1.2.6.pkg` | 41,680,896 | `cb85782cf7f17b71fc615a28b037dc428fc4e83a78efa70c918a2b4958862b9c` |
| Rollback alpha | `ps4-alpha-1.2.5` | `prism-ps4-alpha-1.2.5.pkg` | 41,680,896 | `26d4293f47355c84bddab476c9846f7b18e91cd9ce6397bfbb38b9fbc1306f23` |
| Rollback alpha | `ps4-alpha-1.2.4` | `prism-ps4-alpha-1.2.4.pkg` | 41,680,896 | `1cd8c5a96d5f253e6ce94f235fc873ca4e7a93eaadf1761d73f39cc2fc7c7499` |
| Rollback alpha | `ps4-alpha-1.2.3` | `prism-ps4-alpha-1.2.3.pkg` | 40,566,784 | `128637afdef64dedfdc07192bb2f4ff86b8ed2f34b311b0f09630f6c1c960976` |
| Rollback alpha | `ps4-alpha-1.2.2` | `prism-ps4-alpha-1.2.2.pkg` | 40,435,712 | `aff84130a69f8e5ab0ce0c9b325e38d08ad41bd0d55aec70ec6b1c71c717f07a` |
| Rollback, 1.9.6 | `ps4-alpha-1.2.7` | `prism-ps4-alpha-1.2.7.pkg` | 41,746,432 | `828c26d1dd590105d388d517a1868a1c6c00abe3fe5c8c203f8bea365bdb0942` |
| Rollback, 1.9.5 | `ps4-alpha-1.2.6` | `prism-ps4-alpha-1.2.6.pkg` | 41,680,896 | `cb85782cf7f17b71fc615a28b037dc428fc4e83a78efa70c918a2b4958862b9c` |
| Rollback, 1.9.4 | `ps4-alpha-1.2.5` | `prism-ps4-alpha-1.2.5.pkg` | 41,680,896 | `26d4293f47355c84bddab476c9846f7b18e91cd9ce6397bfbb38b9fbc1306f23` |
| Rollback, 1.9.3 | `ps4-alpha-1.2.4` | `prism-ps4-alpha-1.2.4.pkg` | 41,680,896 | `1cd8c5a96d5f253e6ce94f235fc873ca4e7a93eaadf1761d73f39cc2fc7c7499` |
| Rollback, 1.9.2 | `ps4-1.9.2-preview.11` | `prism-ps4-1.9.2.pkg` | 40,370,176 | `89769605496c6988f43ada153abe325bf71422c6b21e447602bb4a13752ecfa1` |
| Rollback, previous 1.9.2 | `ps4-1.9.2-preview.10` | `prism-ps4-1.9.2.pkg` | 40,370,176 | `e6764167e5fef38735628776727e01184966615f2ece71dc08a501f9fd353f07` |
| Rollback, older 1.9.2 | `ps4-1.9.2-preview.9` | `prism-ps4-1.9.2.pkg` | 40,370,176 | `ca19680302d8ff94b2ac93a8b1cba06d42be42ab33c82c1dd9fb2d5565215101` |
| Rollback, newest | `ps4-1.9.1-preview.2` | `prism-ps4-1.9.1.pkg` | 40,304,640 | `320bec7b4f0b4024bd059fc881dc43284e9bd9fbac158936910746e571eacb64` |
| Rollback, older | `ps4-1.9.0-preview.2` | `prism-ps4-1.9.0.pkg` | 40,304,640 | `69ac362bdec5366190b12e081d4e3f0afa55162d7996774754684c21b1832391` |
| Last accepted for playback | `ps4-1.8.4-preview.1` | `prism-ps4-1.8.4.pkg` | — | `53eb8d55350f4a9dbde0d6d8661e85ef285c4e5f35ad6303ccbbe0f86baa35b1` |

[Download prism-ps4-alpha-1.2.17.pkg](https://github.com/kidseib/Stremio-PS4-ERROR/releases/download/ps4-alpha-1.2.17/prism-ps4-alpha-1.2.17.pkg)

Alpha 1.2.17 was published from `348e9c9` in [run 48039881131](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/48039881131); the PS4 package passed `PkgTool.Core pkg_validate`, both build jobs passed, and the publish job re-downloaded the public asset and matched `SHA256SUMS.txt`. An independent download is 42,860,544 bytes with SHA256 `0423f225…`. This release makes YouTube QR sign-in work without entering an OAuth client. 297 unit checks, 0 failed; CTest 3/3. No physical PS4 verification is claimed.

Alpha 1.2.16 was published from `7d775ef` in [run 48033573744](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/48033573744); the PS4 package passed `PkgTool.Core pkg_validate`, both build jobs passed, and the publish job re-downloaded the public asset and matched `SHA256SUMS.txt`. An independent download is 42,860,544 bytes with SHA256 `7f5f1d9f…`. This release adds the scannable YouTube device-login QR. 295 unit checks, 0 failed; CTest 3/3. No physical PS4 verification is claimed.

Alpha 1.2.15 was published from `1db39d8` in [run 48027430978](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/48027430978); the PS4 package passed `PkgTool.Core pkg_validate`, both build jobs passed, and the publish job re-downloaded the public asset and matched `SHA256SUMS.txt`. An independent download is 42,205,184 bytes with SHA256 `f48113b8…`. This release adds in-app YouTube OAuth client setup. 293 unit checks, 0 failed; CTest 3/3. No physical PS4 verification is claimed.

Alpha 1.2.14 was published from `d2a7885` in [run 48021989228](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/48021989228); the PS4 package passed `PkgTool.Core pkg_validate` and the title/content ID checks, both build jobs passed, and the publish job re-downloaded the public asset and matched `SHA256SUMS.txt`. An independent download is 42,205,184 bytes with SHA256 `5939cf1b…`. Local QA: 292 unit checks, 0 failed; CTest 3/3; rendered UI checks at 100% and 130%; desktop HTTP-range H.264/AAC playback with seek, pause/resume, stats pages and auto-advance. No physical PS4 verification is claimed.

Alpha 1.2.13 was published from `e64ac5f` in [run 47988213057](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47988213057); both build jobs and the published-download verification passed. Independent download matched the published SHA256. Local QA: 289 tests under ASan/UBSan, mock HTTP integrations, rendered H.264/HEVC playback and seek/pause/resume, and Watch Later add/remove. Physical PS4 acceptance and real account/server sync remain pending.

## YouTube QR login without setup (8 December 2026)

Alpha 1.2.17 makes the YouTube screen usable on a fresh install. Pressing Cross
now starts Google's device flow immediately and shows the QR, short code and
expiry. The built-in identity is the public YouTube TV OAuth client shipped by
PlayTubePS4; Google restricts it to YouTube's own device endpoints and the
`https://www.googleapis.com/auth/youtube` scope. A custom client can still be
supplied with Options → Client, `youtube_oauth_client.json` in the data folder
or USB root, or `PRISM_YOUTUBE_CLIENT_ID`/`PRISM_YOUTUBE_CLIENT_SECRET`.
Account playlist and channel-upload videos now open the shared Details page and
play through the public resolver by video ID; OAuth tokens never reach the
resolver or CDN. The TV token endpoint returns `authorization_pending` with HTTP
200, which is now handled. Verified with a real device-code request and QR
decodes at 100% and 130% UI scale. Physical PS4 testing is still the owner's.

## YouTube QR login (8 December 2026)

The device-authorization screen now renders a QR for the Google verification URL
with the short code prefilled. The code and expiry remain visible for manual
entry. The QR is generated locally (Nayuki qrcodegen, MIT) and cached per code;
no QR image service is used. Rendered screenshots at 100% and 130% both decoded
with `zbarimg`.

## YouTube account setup (8 December 2026)

YouTube account linking no longer requires an FTP copy and restart. With no
saved client, Cross opens a two-step client ID/secret entry, saves
`youtube_oauth_client.json` in the Prism data folder and starts the official
device flow. A client file is still accepted from the data folder or a USB
root, and `installed`, `web` and flat JSON shapes are parsed. A Google Cloud
OAuth client for TVs and limited-input devices is still required because Google
does not allow anonymous device sign-in. Tokens remain session-only.

## QA pass 8 December 2026 (1.9.12)

Two layout defects found by rendered UI checks at the maximum 130% UI scale
were fixed: the seven Details actions now fit the content width instead of
pushing `Remove progress` off-screen, and the YouTube account page anchors its
status and footer to the bottom while scrolling the visible list. Desktop
playback was exercised end-to-end against a local HTTP-range fixture
(1280x720 H.264/AAC, 60 s): open, seek, pause/resume, Stats for nerds pages,
and the end-of-episode auto-advance all ran without a crash. Headless runs need
`SDL_AUDIODRIVER=dummy`; without an audio device the player correctly reports a
failed open. 292 unit checks and CTest 3/3 pass. No PS4 package was rebuilt and
no physical-console verification is claimed.

1.9.10 is the connection-onboarding release. Jellyfin discovers servers over
UDP and prefers Quick Connect, a short code approved in the server's own
settings; password entry remains a fallback. Emby uses its own discovery probe
and password sign-in. Plex keeps the short `plex.tv/link` code and the
token-only path. Manual addresses remain one row away, and bare hostnames now
receive the service's usual port (8096 for Jellyfin/Emby, 32400 for Plex).
The Connected Services list also stops its status line and token note from
colliding with the controller hints when a sixth row is present. A discovered
server keeps its advertised name instead of reverting to `host:port`.

It was built and published by run
[47628486509](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47628486509)
from `e9441dc`; the publish job downloaded the public asset and matched
`SHA256SUMS.txt`. An independent download is 42,008,576 bytes with SHA256
`3de5910a…`. Desktop verification: 262 unit checks, 0 failed; `ctest` 3/3
(`unit`, `http_transport`, `plex_live`); Quick Connect start, approval, session
exchange and restart persistence exercised against the fake Jellyfin server on
port 8098; Plex link code requested from `plex.tv`; no physical PS4
verification.

1.9.9 is the provider-unification release. Plex and Emby join Jellyfin in the
native server pipeline; Home, Discover, Search, Library, Continue Watching,
details, seasons, episodes and Play Best merge every provider; native YouTube
search and playback use a visitor-aware InnerTube client with HLS and muxed
H.264/AAC fallback; Library and View All now carry TVDB identities. It was
built and published by run
[47619020439](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47619020439)
from `7ef93ce`; the publish job downloaded the public asset and matched
`SHA256SUMS.txt`. An independent download is 41,877,504 bytes with SHA256
`757fe954…`. The previous 1.9.8 (Alpha 1.2.9) release was the server-browser
actions pass.

Desktop verification after the package: 252 unit checks, 0 failed; `ctest` 3/3,
including the new live Plex mock (identity, GUIDs, episodes, playback, search,
progress, watched state and token refusal). CI run
[47620070516](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47620070516)
passed the desktop job, the Jellyfin and Plex live clients and the PS4 package
validation. No physical PS4 verification.

1.9.7 is the Discover-blending finish. It was built and published by run
[47612801224](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47612801224)
from `152fda5`; the publish job downloaded the public asset and matched
`SHA256SUMS.txt`. An independent download is 41,746,432 bytes with SHA256
`f2a51107…`. It refreshes Discover when providers change, scopes card keys by
provider, adds a source-count badge, shows server synopsis without a false
add-on error, and lets merged watched state reach Stremio.

1.9.6 is the Discover-blending pass. It was built and published by run
[47611637384](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47611637384)
from `e853bfa`; the publish job downloaded the public asset and matched
`SHA256SUMS.txt`. An independent download is 41,746,432 bytes with SHA256
`828c26d1…`. It merges server copies into Discover catalogue cards and syncs
Mark Watched across Stremio and every server copy.

1.9.5 is the universal-actions pass. It was built and published by run
[47596416357](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47596416357)
from `cf09487`; the publish job downloaded the public asset and matched
`SHA256SUMS.txt`. An independent download is 41,680,896 bytes with SHA256
`cb85782c…`.

1.9.4 is the collection-parity pass. It was built and published by run
[47594725407](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47594725407)
from `728f12b`; the publish job downloaded the public asset and matched
`SHA256SUMS.txt`. An independent download is 41,680,896 bytes with SHA256
`26d4293f…`.

1.9.3 is the HTTPS/fallback pass. It was built and published by run
[47589877983](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47589877983)
from `6a15c01`; the publish job downloaded the public asset and matched
`SHA256SUMS.txt`. An independent download is 41,680,896 bytes with SHA256
`1cd8c5a9…`. The same commit also passed a plain `main` build in run
[47589490481](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47589490481).

1.9.2 is the bug-hunt pass. Preview 1 (from `62f75ae`, run
[47469525900](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47469525900),
SHA256 `d08a1406…`) was published, then superseded when the audits found
more; its publish job's last step failed with a transient `other side closed`
after the assets had uploaded, and that download was verified by hand.
Preview 2 was cancelled by the workflow's concurrency group before it
published, so it has no package or tag. Preview 3 (from `7d752bb`) did publish
(40,370,176 bytes, SHA256 `4cf1346a…`) and was superseded by Preview 4. Preview 4 (from `15c1cfb`, run
[47472053066](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47472053066))
published `d87dce2f…`.

**Install Preview 11.** It is built from `9a95f9d` (run
[47497886807](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47497886807)):
every step passed, including the published-download verification, and an
independent download is 40,370,176 bytes with SHA256
`89769605496c6988f43ada153abe325bf71422c6b21e447602bb4a13752ecfa1`, matching the
published `SHA256SUMS.txt`. Preview 10 (`e6764167…`, from `ece5477`) and
Preview 9 (`ca196803…`, from `bdfeccc`) remain rollback packages; both are
intermediate phase-4 builds, not separate deliveries. Preview 11 is the
phase-4 package. Preview 8 prewarms certifications on every
library sync (so enabling Kids Mode needs no extra sync) and applies the
remembered rating to Home's merged rows. Preview 9 lets a dropped byte-range
connection retry for up to 15 s instead of failing after sub-second attempts,
and names the Board weight source in diagnostics. Preview 10 reports a source
that dies after the read-ahead drains as FAILED with its error instead of
ENDED. Preview 11 keeps malformed range answers on the bounded failure path
rather than the network grace.

1.9.1 is a quality-control pass: it fixes the reported hardware bugs and
measures playback instead of rewriting it. Preview 1 (from `83a8cba`, run
[47452679948](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47452679948))
was replaced the same hour by Preview 2 (from `07aa89c`, run
[47456972730](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47456972730)),
which carries the audit fixes — server category chips that scroll instead of
hiding the focused library, theme, artwork-path and date tests — and a corrected
release note. Preview 1 stays downloadable; install Preview 2. The later
commits (`bfe7fb2` chip-layout cache, `38b3653` its invalidation fix, and the
documentation commit) are in no package and change nothing the package does:
Preview 2 measures the chip row every frame.

1.9.0 is the independent-media-center release: Stremio is optional, Home has
four built-in rows, and sources are resolution-first. Preview 1 was published
by run [47395238253](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47395238253)
from `b226c90`; Preview 2 is the audited build of the same version and replaces
it for installation. 1.8.17 was built from `b89ee73` by run
[47335392085](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47335392085).
1.8.14, 1.8.15 and 1.8.16 are intermediate integration builds, still available
and explicitly superseded by 1.8.17. Published tags, packages, release bodies
and the checksums in `package-history.txt` are immutable records: never edit or
replace a published line.

## State after Alpha 1.2.6 (5 December 2026)

**Universal quick actions on every browse surface.**

- **View All:** Continue Watching, Movies, Shows, Recently Added, Watch Later and
  Favorites now open the shared Triangle card menu. Actions use the same
  `card_actions::run` path as Home, Discover, Library and Details.
- **Collection removal:** removing a title from Watch Later or Favorites while
  viewing that collection re-reads it and drops the card immediately.
- **Menu bounds:** `ui::QuickMenu` now positions against the real 1920x1080
  surface instead of a scaled design size. At the console UI scale the panel
  previously ran past the right edge and clipped `Remove from Continue Watching`.
  This fixes every screen that uses the shared menu.
- **Verified on desktop only:** 232 unit checks, 0 failed; `ctest` 2/2; rendered
  Continue Watching at 1920x1080, opened the menu, chose `Add to Library`, saw the
  toast, and confirmed all eight labels fit after the bounds fix.
- **Still open:** Discover's main grid is not blended with native server catalogs;
  Plex, Emby and YouTube remain pipeline entries; sustained playback and console
  collection sync need physical testing.

## State after Alpha 1.2.5 (5 December 2026)

**Collection parity and a truthful universal Details page.**

- **Favorites:** the universal Favorites action now calls Jellyfin's
  `POST/DELETE /Users/{userId}/FavoriteItems/{itemId}` for every matching native
  copy. Watch Later and Library remain Prism-only on Jellyfin because the server
  has no equivalent per-item state.
- **Library:** the universal Library action adds/removes the same title in
  Stremio's own library when the title has a Stremio route and the account is
  signed in. Prism-only titles and a disconnected Stremio account still work.
- **Saved routing:** universal Details stores the resolved native provider and
  item id in Watch Later, Favorites, Library and Watched entries. A server-only
  title can reopen after a restart instead of becoming a poster with no route.
  Card quick actions keep a native copy when a merged card has several sources.
- **Kids Mode:** saved collections now use the remembered certification for a
  meta id, so a title whose rating arrived after it was saved cannot slip through
  an allow-unrated Kids profile.
- **Details actions:** `Remove progress` completes the required collection
  actions. Seven buttons fit at 1920x1080, and the footer's Triangle hint now
  matches the handler (`Play Best`).
- **Focus:** a title-only server match focuses `Sources`, not `Watch later`.

**Verified on desktop only.** 232 unit checks, 0 failed; `ctest` 2/2; rendered
Details at 1920x1080 under Xvfb. The PS4 package passed CI validation. No
physical PS4 test was performed.

**Still open:** Discover's main grid is not blended with native server catalogs;
Plex, Emby and YouTube remain pipeline entries; sustained playback and console
collection sync need physical testing.

## State after Alpha 1.2.4 (5 December 2026)

**Verified HTTPS HLS, realistic copy ranking and cross-provider fallback.**
Alpha 1.2.4 is a playback-reliability pass; it adds no provider or screen.

- **HTTPS HLS:** FFmpeg is built with mbedTLS, HTTPS and the TLS protocols and
  ships a Mozilla CA list. HLS playlists and segments use certificate
  verification, never a bypass. The CA file is in `assets/misc/` because the
  PS4 packer's hard-coded asset directories omit a new top-level folder.
- **Copy ranking:** Jellyfin `MediaSource` now carries bitrate and the first
  real video stream. Direct copies are scored by method, height, codec and
  bitrate, so a reliable 1080p H.264 copy beats a 4K HEVC remux; transcode stays
  the last local route.
- **Black picture:** the existing eight-second no-frame watchdog now continues
  to another provider when the same server has no copy left, not only to
  another local copy. The audio is stopped before leaving.
- **Source exhaustion:** a `FAILED` source, and a watchdog failure, both invoke
  the resolver's next server through `on_exhausted`. The Details screen shows
  "No other source could play this title." only after every ranked source.
- **Identity:** the console title is `Prism - Media Center`; title ID, content
  ID, credentials, profiles and `/data/prism_ps4/` are unchanged.
- **Tests:** 229 unit checks, 0 failed; `ctest` 2/2. The PS4 package built and
  passed `PkgTool.Core pkg_validate` in CI; the published download matched its
  SHA256. No rendered UI and no physical PS4 test.

## State after Alpha 1.2.3 (5 December 2026)

**Playback reliability and provider-neutral Play Best.** Alpha 1.2.3 builds on
1.2.2 without adding a provider or a screen.

- **Jellyfin HLS transcode:** FFmpeg now fetches the playlist and segments over
  HTTP instead of passing them to the byte-range reader. AV1-only and
  incompatible-audio titles can use a server transcode when the FFmpeg backend
  is selected. Direct play and direct stream remain first choice.
- **Audio policy:** the FFmpeg backend accepts DTS, TrueHD, FLAC and Opus and
  converts to PCM; the hardware backend keeps its narrower list. A malformed
  episode-shaped IMDb id is rejected before it reaches a server.
- **Fallback:** a failed server copy falls back to another compatible copy on
  the same server, then a transcode. The copy id and play method travel with
  the fallback so progress is reported against the copy that is playing.
- **Universal autoplay:** a finished episode reopens the universal Details
  screen with Play Best, so the next episode can come from any provider. A
  server-only show keeps its own episode order.
- **Play Best:** saved position first, then an add-on's Recommended stream,
  otherwise an identified server copy. Multiple identified servers use the
  resolver order instead of forcing a manual choice. Only a title-year match
  still asks for confirmation.
- **Collections:** saved titles keep the shared id, so the same title from two
  servers is one saved entry and survives provider removal and re-add.
- **Tests:** 225 unit checks, 0 failed; `ctest` 2/2. No rendered UI (no X
  server) and no local PS4 package (no OpenOrbis toolchain); the package is
  built and validated by GitHub Actions.

## State after Alpha 1.2.2 (5 December 2026)

**Unified media center.** Alpha 1.2.2 merges provider content and gives every
card the same actions, so a title behaves the same wherever it is found.

- **Universal action menu:** Triangle on Home, Search, Library, catalog grids
  and Discover opens Play Best, Watch Later, Favorites, Library, Remove from
  Continue Watching, Mark Watched/Unwatched, View Details and View All Sources.
  Details adds Library and Mark watched to its action row.
- **Prism collections:** one per-profile store now holds Watch later, Favorites,
  Library, Watched and hidden-from-Continue-Watching independently. Membership
  is shown in the menu, changes appear immediately and persist after restart.
  Removing a saved title never touches server media.
- **Provider sync:** Mark watched is mirrored to Stremio's library flag and
  Jellyfin's `PlayedItems` endpoint; Prism's record remains authoritative when a
  service has no equivalent.
- **Stremio optional:** Library no longer returns early when Stremio is blocked
  or signed out; the collection chips and server browsing still work.
- **Playback fixes:** finished episodes continue to the next episode from its
  best source; unsupported audio is refused before playback; merged show cards
  carry the right episode and series context.
- **Tests:** 217 unit checks, 0 failed; `ctest` 2/2. New collection tests cover
  independence, reload and profile isolation. No hardware run.

## State after 1.9.2 (5 December 2026)

**Operation Bug Hunt.** A bug-hunt pass with no new providers, screens or
settings. Five cycles, each reproduced, root-caused and fixed; behaviour that
can be tested without a device has a regression test:

- Certification parsing: an overlong digit field threw `std::out_of_range`
  inside every rating filter; `NC-17` was read as 17; `All`, `E`, `Everyone`
  and `Kids` were unknown, so Kids Mode hid all-ages titles; multi-value fields
  took the first value instead of the strictest. Unknown and unrated values are
  still blocked while an age limit is on.
- Play Best: hiding one library no longer disables it for every service. Each
  candidate is still checked against the allowlist, and unknown provenance is
  still refused.
- Audio master clock: a frame without a timestamp pulled position back to 0,
  and a timestamp restart moved the clock backwards (a frozen picture); the
  clock now continues forward. The resampler is rebuilt when a stream changes
  rate/layout or a conversion fails instead of leaving the film silent.
- Play Best format detection: release names that carry a frame size
  (`1920x1080`, `3840x2160`) are read, and `UHD` counts as 2160p.
- Subtitles: an SRT `\N` and an HTML/WebVTT `<br>` are kept as line breaks.
- Audit follow-ups: a server-only title is gated on the rating the server
  reported (it used to be blocked as unrated because its Stremio meta has no
  certification); the play path re-checks the chosen copy's rating and, when
  known, its library, so a rule changed while a screen is open still applies;
  Details re-resolves on a policy change; Portugal's `M/12`-style ratings are
  no longer split at the slash; `Rated M` is ESRB Mature (17+) rather than
  Australia's M; a confirmed mapping carries the series' library and rating for
  an episode and is scoped to the profile that confirmed it.

Phase 3 (from `8cbf27c`) added five cycles on top: the demo profile picker now
really switches (it used to `finish()` every tile) and demo profiles have
separate Board order/visibility/names; a real-account switch is covered by
A > B > A, restart and stale-response-after-logout tests. Kids Mode now fetches
meta for up to 24 unrated Stremio library items per sync instead of hiding them
forever, with a bounded 256-id certification cache and a negative cache for
titles whose meta is genuinely unrated; unknown ratings still fail closed.
Settings labels and values are both width-bounded. The full phase-3 ledger and
endurance evidence are in [QA.md](docs/QA.md).

Phase 4 (from `dc4a05f`) measured one decoder at a time on a 12-minute
continuous H.264 720p file and then a 12-minute HEVC 1080p file: no clock
progress stall, a 0.314 s / 0.338 s worst progress gap, first frame 0.045 s /
0.060 s and A/V skew within one frame. The 120 s presented-frame reruns added 0
frame gaps and 0 s freeze. The earlier looped HEVC stalls are not comparable
(the fixture and CPU contention changed together), so their cause was not
isolated. A 10 s HTTP outage used to latch the range reader, leaving a later
seek frozen at its target; it now retries for up to 15 s of retry time and
resumed 60 s past the seek. A source that dies after the read-ahead drains now
reports FAILED with its error instead of ENDED, so the viewer is not dropped
back as though the film finished. Completing the 24-id certification pass on a
30-item library and separating a server Board default from a manifest fallback
are covered too. The live second-profile report remains open pending an
affected account's sanitized diagnostics.

The full bug ledger, reproductions and per-item verification status are in
[QA.md](docs/QA.md).

**Checks.** 209 unit checks, 2/2 CTest fixtures, zero-warning desktop build, and
`check_version.py` / `check_sources.py` pass. Rendered sessions run again under
Mesa **softpipe**: the earlier SIGILL was this VM's llvmpipe LLVM 20 JIT, not the
app. Home, Details, Discover, Search, Settings (100 % and 130 %), Library, the
profile picker/PIN and the empty-roster state were captured; owner Home and
Alex Home were captured scrolled to prove the 4-row/3-row Board difference.
Playback integration over HTTP with byte ranges: repeated resume runs first
frame 0.035–0.193 s; ten-minute looped H.264 720p run first frame 0.074 s, 6
stalls, 0.751 s longest gap; ten-minute looped HEVC 1080p run under two
concurrent software decoders 16 stalls, 1.526 s longest gap. A 302-redirect
source plays 3/3; a range-ignoring server reports the reader's clear message.

**Not verified.** The live second-profile catalog defect was not reproduced
against a real account; the account switch path is unchanged and the new tests
use the fake API. PIN-protected approved titles and per-library unrated
permission were not implemented (the global "Unrated titles" switch remains).
Also unverified: PS4 hardware, live Stremio/Jellyfin accounts, Jellyfin
episode-rating inheritance, a continuous single-file ten-minute run, HTTP
timeouts and play-best fallback, and end-to-end audio-device behaviour; see
[QA.md](docs/QA.md#not-verified-in-192-updated-after-phase-3).

## State after 1.9.1 (5 December 2026)

**Playback.** Measured before changing anything. A 70-second H.264 stream plays
at wall-clock speed on 1.9.0 and 1.9.1 alike, with zero stalls and the same
frame time; 1.9.1's longest progress gap was five times shorter in that trial,
which is jitter rather than a speed-up. Board, catalogue and artwork work is
suspended for the whole playback lease, for native servers as well as Stremio.
Play Best skips recently failed sources, records success only after a verified
picture, and refuses when every source just failed. Square shows a read-only
statistics overlay so a hardware run can report frame and drift numbers. Stress
runs (HEVC 1080p, a jittered server, a mid-stream seek, five back-to-back
open/close cycles) all played without stalls; figures and gaps are in
[QA.md](docs/QA.md).

**Account and catalogue.** A Board answer — fresh login, account switch or a
remote reset — now clears obsolete cached ordering and visibility before rows
are built, and per-profile settings are keyed by the active profile, so a second
account cannot inherit the first account's board. The tester's exact cause is
still unconfirmed; the cache path that can produce the symptom is fixed and
tested.

**Hardware fixes.** Jellyfin browse and metadata requests ask for
`Primary,Backdrop` on every path, and server screens draw the focused item's
wide artwork with its connection headers. Screensavers use monotonic wall-clock
inactivity and one pure activation rule gated on a paused player, with all seven
modes and a consumed first wake press. Library has separate title, type and sort
rows and whole-chip windowing. Search's Circle closes the keyboard, keeps and
submits the query, then returns focus to the field. Recently Added uses only
Jellyfin `DateCreated` or Stremio `_ctime`. Themes are Stock, Light, Dark and
Purple Nebula over shared mutable tokens, persisted in `theme.txt` and checked
for WCAG AA contrast. The server screen's category chips scroll by whole chips,
so a focused library is never off-screen.

**Tests.** 182 unit checks and 2 CTest fixtures pass, the live Jellyfin client
passes against two mocks, and the desktop build has zero warnings. Rendered
checks cover the Light-theme Black saver (every pixel `#000000`), Library at
130 % scale, and a nine-library chip row with focus on the ninth.

## Previous state after 1.9.0 (4 December 2026)

**Provider independence.** `main.cpp` opens Home when there is a Stremio
session **or** any enabled Jellyfin connection; sign-in is only the root when
there is nothing to browse. The sign-in screen offers **Continue to Prism**
after a server is added. Settings → Connected services lists Stremio beside
every server, with its own sign-out; signing out leaves servers, collections
and profile rules intact. Settings and collections use
`profile_controls::active_profile_id()`: the established Stremio profile id
when signed in (no data migration), otherwise the local `local` key. Older
no-account collections stored under `default` are still read.

**Home.** Exactly four built-in rows in order — Continue Watching, Watch Later,
Favorites, Recently Added. Empty rows are hidden; Settings → Home rows toggles
each one per profile through `profile_controls::Settings::home_rows`. Add-on
catalogs keep their Board order and visibility after the four rows. Recently
Added sorts on `unified::Item::added_at`, populated from Stremio `_mtime` and
Jellyfin `DateCreated`; entries without a date are omitted. Native-only cards
open the service's details page, which offers the shared All sources action.

**Sources and hero.** Resolution chips are the primary source filter
(All/4K/1080p/720p/480p/Other); L1/R1 cycles the add-on filter. `smart::Assessment`
carries known `availability`; unknown swarm data is neutral, zero-seeder
sources are not auto-launched, and Play Best prefers healthy alternatives.
Native cards carry `backdrop_url`, `overview` and per-source resume state, so
the hero no longer asks Stremio for an empty native id.

## Previous state after the maintenance pass (4 December 2026)

That pass changed no feature, UI layout, network, policy or playback logic and
published **no** package. It remains recorded in [docs/MAINTENANCE.md](docs/MAINTENANCE.md).

- **Repository hygiene.** Removed a tracked Python bytecode cache and fifteen
  screenshots that no document, workflow or note referenced. `.gitignore` now
  covers desktop/PS4 build output, bundled FFmpeg/HarfBuzz, packages, checksums,
  Python caches, demo sessions, rendered screenshots and logs.
- **Dead code.** Removed the unused `in_player` local and the unused
  `hints_text` string; fixed a signed/unsigned comparison in the provider grid.
  The desktop build now compiles with zero warnings.
- **Duplicate helpers.** The identical percent-encoders in `torrent/magnet.cpp`
  and `providers/jellyfin.cpp`, plus `models::uri_encode`, now share
  `urls::encode_component` / `urls::encode_unreserved` in `src/net/urls.*`.
  Each keeps its original character set, and the existing magnet, Jellyfin and
  model URL tests still pass unchanged.
- **Brand strings.** Startup log, log prefix, desktop window title and the
  `diagnostics.txt` header say Prism. The PS4 title ID `PRSM00001`, content ID,
  `/data/prism_ps4/` data folder, `/data/prism_ps4.log` and the one-time copy
  from `/data/catalog_stream_ps4/` are unchanged.
- **Documentation.** `HANDOFF.md` is current state; the dated release log moved
  verbatim to `docs/HISTORY.md`; `ROADMAP.md` is now one status list; release
  notes are indexed in `docs/releases/README.md`; this pass is recorded in
  `docs/MAINTENANCE.md`.

## Verified for this checkpoint

Desktop host, not a console:

- Clean `RelWithDebInfo` build with the project's SDL2/FFmpeg stack: success,
  **zero compiler warnings**.
- **217 unit checks, 0 failed**, plus the `http_transport` CTest fixture
  (`ctest`: 2/2 passed). Coverage includes screensaver activation and all seven
  modes, theme round-trip and WCAG AA contrast in four palettes, chip-row
  windowing, Jellyfin artwork on every path, `_ctime` vs `_mtime`, availability
  ranking, sign-out rules and per-profile Home rows.
- **Live Jellyfin client: PASS, 0 failures** against two mock servers with
  distinct tokens and names (`tools/mock_jellyfin.py` on 18096/18097), covering
  sign-in, rejection, libraries, paging, episodes, playback negotiation,
  progress, and two independent servers.
- **Measured playback** (desktop, llvmpipe): 1.9.0 and 1.9.1 both play a 70 s
  H.264 stream to 70.4 s with 0 stalls; HEVC 1080p, a jittered server, a
  mid-stream seek and five reopen cycles also had 0 stalls. Figures in
  [QA.md](docs/QA.md).
- **Rendered checks** through a local Xvfb/EGL session: the Black saver is
  518,400 pixels of `#000000` in Light; Library at 130 % has no header overlap;
  a nine-library server keeps the focused ninth chip fully visible.
- `python3 tools/check_version.py`: version policy OK for 1.9.1, APP_VER 01.09.
- **Release runs: success.**
  [47456972730](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47456972730)
  built and `pkg_validate`d Preview 2 from `07aa89c`, verified the title and
  content IDs and production contents, ran the desktop tests and live Jellyfin
  checks, created the tag at that commit, published the package and
  re-downloaded the public asset to verify its checksum (`320bec7b…`). Preview
  1's run [47452679948](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47452679948)
  published the earlier package (`42530726…`) from `83a8cba` the same hour and
  remains downloadable.

## Not verified — do not claim these

- **No PS4 hardware run.** Every package since 1.8.5 is console-unconfirmed.
- **No local PS4 build.** This environment has no Docker/Podman or OpenOrbis
  toolchain, so the package validation above is CI's; that artifact has not run
  on a console.
- **No real Jellyfin server.** The mock covers protocol shape, not a live
  server's quirks or transcoding.
- **Rendered checks are narrow**: Black saver, Library at 130 % and the server
  chip row. The player screen and subtitles during playback were not rendered;
  subtitles are unit tested only.
- **Stress gaps:** a large populated catalogue in the UI, a mid-stream network
  drop and reconnect, and DVD/AVI or 4K/60 fps fixtures were not exercised.
- AvPlayer/NV12 hardware decoding, a paced no-frame fixture, per-frame GL cost
  on console, PIN/Kids enforcement against a real account, and multi-server
  behaviour on a real console all remain unverified.

## Architecture

[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) is the detailed version. The
parts a maintainer must not break:

- **Layers:** `src/core` (Stremio models, library, policy, resolver),
  `src/providers` (native Jellyfin + connection store), `src/net` (HTTP,
  images, byte sources), `src/torrent`, `src/render`, `src/ui`, `src/video`,
  `src/platform`. Desktop and PS4 share everything above `src/platform`.
- **Identity:** title `PRSM00001`, content
  `IV0000-PRSM00001_00-PRISMPS4CLIENT01`, APP_VER `01.08` for 1.8.x, data
  `/data/prism_ps4/`, log `/data/prism_ps4.log`. Never reintroduce Catalog
  Stream's `CSTV12642`; CI fails the package if it appears.
- **Provider neutrality:** a Jellyfin connection never changes the Stremio
  account, Board, library or progress. Home merges permitted services, while
  each service keeps its own page; playback reports progress only to the
  connection that was played. Signing out of one service leaves the others and
  Prism's collections untouched.
- **Fail-closed policy:** cached, async, collection, alternate and screensaver
  paths re-check the active profile's access policy after a policy edit. A
  blocked service, library, age rating or unrated item must not survive in a
  cached card.
- **No uploads:** the torrent engine is download-only and keeps pieces in
  memory; it never writes to the console drive or seeds.

## Known issues and risks

### Intermittent black screen on hardware (unresolved)

The owner reported black video on some titles from 1.8.5 onward. No candidate
fix below has been confirmed on a PS4; treat the issue as open.

1. **1.8.5 regression.** The unified Home artwork cache could exhaust Piglet
   direct memory alongside the decoder.
2. **1.8.8/1.8.9 candidate fix.** Artwork cache bounded to 96 MB / 640 px wide;
   the player releases all artwork textures before allocating its frame and
   suspends uploads for the session; allocations and upload probes log GL
   errors; an artwork epoch drops callbacks that outlive a player session.
3. **1.8.10–1.8.13 candidate fix.** An 8-second no-frame watchdog built on a
   verified presented-frame count, clock progress, seek reset, pause-aware
   fired state and rate-limited logs; on timeout it pauses audio, records the
   failure and offers the next ranked source. Diagnostics add `video-upload`,
   `image-cache` and `video-format` events.
4. **What is still needed.** A console run of the titles that were black, plus
   `/data/prism_ps4/diagnostics.txt`; the export names dimensions, GL error
   codes and whether a frame was presented. Without that, do not describe the
   black screen as fixed.

### Other open items

- **Resident search memory grows** with every loaded server page; the request
  count is bounded, the in-memory result set is not.
- **Stremio add-on search paging** is not implemented where an add-on exposes
  `skip`.
- **No native collection sync**, no season picker (every episode is listed), no
  “next episode in 10 s” card, and no subtitle size/offset settings.
- **NoTorrent 404 / `0x80951D78`** still needs a console diagnostics export;
  do not guess a fix.
- **Search result memory/limits** and **native collection sync** are the two
  most likely sources of user-visible complaints on large accounts.

## Next priorities

1. Confirm or refute the black-screen, pause and post-playback failures on
   hardware; publish a diagnostics export with any failure.
2. Validate the Plex and Emby adapters against real servers, including two
   servers of different kinds, token refusal and reconnect.
3. Add a second audio input to the FFmpeg player for YouTube separate 1080p
   video + AAC audio; keep HLS and muxed as the reliable routes until then.
4. Bound resident search memory (window or paginate the merged list).
5. Stremio add-on search paging, native collection sync and a season picker.
6. Keep a separate test-build title (`--test N`) so development packages install
   beside the release.

## Working rules

- **Versions:** `VERSION` is `MAJOR.MINOR.PATCH`; APP_VER is `MAJOR.MINOR`, so a
  patch release keeps the APP_VER and is reinstalled over the same title.
  `tools/check_version.py` enforces this and requires
  `docs/releases/<version>.md`; add one line to `package-history.txt` for every
  published package and never edit an old line.
- **Build and test:** `./build.sh desktop`, `./build.sh test`,
  `python3 tools/check_version.py`. `./build.sh ps4` needs Docker/Podman (or
  `--local` with `OO_PS4_TOOLCHAIN`); it validates the package and writes
  `SHA256SUMS.txt`. See [BUILDING.md](BUILDING.md).
- **Release:** GitHub Actions `.github/workflows/build.yml` builds the PS4
  package and the desktop tests; a tag or a dispatch with `release_tag`
  publishes only after both pass and re-downloads the asset to verify it.
- **Do not:** rewrite published tags, release notes or package-history lines;
  force-push; edit the PS4 title ID or data paths; claim hardware results that
  were not observed.

## Documentation map

| File | Purpose |
|---|---|
| `README.md` | Product description, download, install, features, limitations, credits |
| `BUILDING.md` | PS4 and desktop builds, version policy, tests, licences |
| `ROADMAP.md` | One authoritative completed / partial / outstanding list |
| `HANDOFF.md` | This file: current state, verified status, known bugs, next priorities |
| `docs/HISTORY.md` | Dated release-by-release development archive |
| `docs/ARCHITECTURE.md` | Layers, video, torrents, network safety, PS4 pitfalls |
| `docs/DESIGN.md` | Identity, typography, colours, components, focus rules |
| `docs/releases/README.md` | Release-notes index and immutable-record policy |
| `docs/MAINTENANCE.md` | The maintenance pass: removed files, sizes, recommendations |
| `docs/PREVIEW_2.md`, `docs/BOARD_SYNC.md`, `docs/PROVIDER_PORT_MAP.md` | Historical and provenance records |

## Interface scale (1.9.14, 11 December 2026)

Settings → Display & Screensaver starts with **Interface scale**: a slider from
75% to 200% in steps of 5, plus an **Auto** position that is what earlier builds
did (the base sizes fitted to the window). It moves with a mouse drag, the arrow
keys and the pad's d-pad or left stick, and the percentage is shown beside the
label. The change is applied in the frame it is made: one call rebuilds every
font at the new pixel size, so text and cards are drawn at the new size instead
of stretched from a smaller picture.

- **Saved per profile** in `profile-controls.json` as `ui_scale` (0 = Auto),
  with the profile's other settings. The old global `ui_scale.txt` is adopted
  into the profile once and removed.
- **Applied on a sign-in change**: after a sign-in, a sign-out or a profile
  switch the new profile's scale is set before its screens are built.
- **Settings → Appearance → Interface scale** shows the value and steps it with
  Left/Right; Cross opens the Display page with the slider.
- **One layout rule for every page.** `theme::grid(area, min_card, gap,
  max_card)` in `src/ui/theme.h` gives whole cards that fit the area, and the
  page centres them. No page assumes a 1920-wide canvas: the rail stops at a
  fifth of the window, a fixed column is capped to the room between the rail and
  the right margin, and text ellipsizes inside its column. Search result cards
  use the same rule, so they grow with the scale and never run past the edge.
- **Pages that scroll instead of clipping**: the Display page body, the Catalogs
  diagnostics page, Library, Search results and View All keep the focused row in
  view and draw only what fits.

Files touched: `src/ui/theme.h`, `src/ui/theme.cpp`, `src/ui/tab_bar.h`,
`src/ui/card.h`, `src/ui/settings_screen.cpp`, `src/ui/display_settings_screen.h`,
`src/ui/display_settings_screen.cpp`, `src/ui/search_screen.cpp`,
`src/ui/library_screen.cpp`, `src/ui/view_all_screen.cpp`,
`src/ui/youtube_screen.cpp`, `src/ui/source_picker.cpp`,
`src/ui/server_discovery_screen.cpp`, `src/core/profile_controls.h`,
`src/core/profile_controls.cpp`, `src/main.cpp`, `tests/test_theme.cpp`,
`tests/test_profile_controls.cpp`, `README.md`.

The docs and the code agree: README says 75% to 200% in 5% steps or Auto, saved
per profile, and the controls table says Left/Right steps the scale and Cross
opens the slider page.

**Not verified — nobody has looked at this on a screen.** No window was opened
on the owner's PC, so nobody has watched the slider move. Clipping and card
centring are checked by arithmetic only: `tests/test_theme.cpp` walks 900x560,
1280x720, 2560x1440 and 3840x2160 at 75% and 200% and checks the rail, the
content column and whole cards. The Catalogs page at 200% in a 900x560 window
shows one row at a time; that is the arithmetic result, not a picture. A
rendered check at both ends of the slider, in a short window, is still owed.

## PC and PS4 parity (10 December 2026)

The owner's top priority from now on: **the PC version matches the PS4 version,
feature for feature, and the things that need an account (sign-in, subscriptions)
work on both.** Full list in [docs/FEATURE_PARITY.md](docs/FEATURE_PARITY.md),
one line per feature.

Rules that hold for this work:

- One source file per screen, used by both builds. Never a PC copy of a console
  screen.
- Where the two behave differently, the PS4 behaviour is the base and the PC
  behaviour sits on top inside `#if !defined(STREMIO_PS4)`, so no console flow
  and no PC work is lost.
- Signing in must be one press where possible, with the code readable on screen
  (QR plus typed code) and a clear message for success and failure. No client
  files, no keys and no setup steps for the owner: the built-in 1.2.17 client
  is the default.

### Done

- `docs/FEATURE_PARITY.md`: the audit, 26 features.
- YouTube account screen on the PC: Settings prompt words (Enter / F10 / F / Esc)
  instead of Cross / Square / Options, clickable cards and rows, and a failure
  line in the error colour that says what to do next.
- Proof on this PC: a real device code and QR code were shown, the waiting screen
  held, and the error path was shown with a wrong client.

### Done after the first pass

- Plex link and Jellyfin Quick Connect: the same treatment (PC prompt words, and
  the hint chips below the page are clickable; a click queues the key the chip
  stands for, so the console flow runs unchanged).
- The joined build on `main` is green again: desktop build and tests pass, and
  the PS4 package builds.

### Done in the second pass

- One helper, `ui::pc_hints` in `src/ui/components.cpp`, draws the footer of a
  console screen on the PC: the pad glyphs a screen already writes become named
  keys (Enter, Esc, F, E, F10) and every chip is a click target. A click queues
  the same button, so the console logic is unchanged.
- Sources page (`connected_services_screen.cpp`), `server_discovery_screen.cpp`
  and `provider_screen.cpp` now use it, and every service row, server row, sign-in
  chip and covered card or grid tile is a click target with a pointer highlight.
- `plex_link_screen.cpp` draws the sign-in code as a large QR beside the typed
  code, the way the YouTube screen does. The QR holds
  `https://plex.tv/link/?code=<code>`.

The build for this pass is run 367 (`feda08f`): desktop build, unit tests, both
live HTTP tests, the developer-tools build and the PS4 package all passed.

### What the second pass did not prove

- **No click and no pointer move reached the Prism window** in the test harness.
  Keys did arrive (the profile picker and the rail answered them), but the
  pointer highlight never appeared and no page changed. So the click path above
  is a build and a code path only: nobody has watched it work. This must be
  checked by hand, with a real mouse, on each changed screen.
- **Subscriptions, playlists and history:** unproven on the PC. YouTube needs the
  owner to approve one code at `google.com/device`; Jellyfin is signed in on this
  PC (`jelly.girsociety.com`, user `errorseib`) but its lists were not opened.
- **Playback from each provider:** unproven on the PC. Stremio library, details
  and the player were seen in earlier builds only.

**The wrong-show test did not pass.** A Jellyfin card captioned "Trackmaster NZ"
in the Library opened a details page named "Taskmaster NZ", and the log line is
`play: name='Taskmaster NZ' meta_id='tt13544772' item='tt13544772:7:10'`. The
pin added in this pass covers the provider page only; the Library card path
still opens the Stremio record for the name. Fix that path next.

Build of this pass: run 371 (`8345155`) is green (desktop, tests, both live
tests, dev tools, PS4 package).

### Done in the third pass

- The desktop window opens on the second display (centred there) and logs the
  choice; one display keeps the OS default.
- **The mouse now reaches the screens at all.** `src/main.cpp` was missing the
  caller: it now hit-tests the pointer against the last draw's targets, sends
  hover and right click, turns a Select click into the Accept key, and draws the
  hover tint and Prism's arrow. This is why earlier click tests did nothing.
- A provider card pins the server item id, so the details page can only open the
  item the card shows; `open card` and `play` log lines name the item.
- YouTube and Plex: the address and the code are click targets (left click opens
  the browser and copies the code, right click copies).

Seen in this pass with real input: profile tile click (target 0) opened Home;
rail Library row click (target 900003) opened Library; hover lit the row under
the pointer; "Trackmaster NZ" details started `tt13544772:7:10` and a video frame
played, then the app was closed. Not seen: a Jellyfin card click, the address
click, Jellyfin or Plex playback.

### Done in the fourth pass

- `open_details` pins the first server source of a card, so every path (Library,
  search, provider page) opens the item the card holds; a server item that cannot
  be loaded now shows "This server could not open that title." and logs it.
- Two log lines name the pair: `open card: card=… pinned=… item=…` and
  `details: opened 'name' id='id' from 'server'`.

Seen with real input: a click on the "Play Best" footer chip started the player
on Taskmaster NZ S7 E10 (same as Enter). One card pair matched by name. Not seen:
the three Jellyfin card tests, the browser-address click and the clipboard copy,
and Jellyfin or Plex playback.

The one action left for YouTube: approve the code shown in the app at
`google.com/device`.

### Fifth pass: the Jellyfin path cannot be opened by click

- Jellyfin cards are in the Library grid (subtitles `jelly.girsociety.com`), but
  every grid click logged `mouse click target -1 accept 0`, so no click ever
  landed on a card.
- A rail click only selects the row: `target 900004 accept 0` (Jellyfin) and
  `target 900000 accept 0` (Home) left the screen on Search, while
  `target 900002 accept 1` did open Search. Enter on the selected Jellyfin row
  opened the on-screen keyboard instead of the server page.
- Fix this first: a rail click must open the row, and a grid click must land.
  Then the Jellyfin wrong-show test can run.

New log lines: `library click: card=… sources=[provider:item:sNeM]` and
`details: opened 'name' id='…' from 'server' sN eM`.

### Sixth pass: rail and grid clicks now work

- A rail click opens the row: `900002`, `900003`, `900006` each returned
  `accept 1` and opened the page. `SearchScreen` gained `mouse_hover` and
  `mouse_click`; the frame loop sends Accept for a rail click the screen ignores.
- The grid targets were always registered with the scroll offset. The misses were
  my aim: canvas coordinates are about 1.22 times the screen pixels and shifted.
  Read the rectangle from the `on screen:` log lines instead of guessing.
- Three Jellyfin cards opened their own item (86 EIGHTY-SIX, Ah! My Goddess,
  Akudama Drive).
- **Open bug:** the Akudama Drive card opened a 1423 s HLS stream, but the picture
  was the Taskmaster NZ studio. Card name and picture disagree. Find where the
  player takes its stream for a Jellyfin series card.
- **Open bug:** on the YouTube page a click on "Link your Google account"
  (`target 12000`) starts nothing, and Enter opens the search box.

### Seventh pass: the wrong picture came from a title match

- `play: name='Ah! My Goddess' provider='c092…' item='a652…' url=magnet:…` shows a
  server card starting a torrent picked by title. That is the wrong programme.
- Fixed: `pinned_native()` makes `maybe_autoplay()` start the card's own server
  copy first.
- After the fix: Ah! My Goddess -> HLS 1451 s, anime title card; Akudama Drive ->
  HLS 1423 s but **black**, one frame then no uploads; Ah! My Goddess again ->
  HLS 1451 s, neon opening credits.
- **Open:** the Akudama Drive HLS stream presents one frame and then stalls
  (`playback: upload 0 … texture ready`, no further uploads). Check the playlist
  and the decoder for this item.
- **Not reached:** YouTube link row and its browser/clipboard, and the four
  remaining card tests (multi-season, odd Stremio title, title in two libraries,
  unopenable card).

### Eighth pass: aim fixed, YouTube link proved

- `tools/aim.ps1` converts canvas to screen from the real client rectangle:
  `client -1595,270 1570x900 dpi 96 scale 0.8333`. Five targets were hit by
  number: `0`, `900006`, `12001`, `12002`, `12003`.
- YouTube link row issues a device code; the address opens Vivaldi at
  "Connect a device"; the clipboard held `HWW-MQM-PCKH` after the address click
  and again after the code click (sentinel test).
- **Blocked:** the Jellyfin API rejects the saved token (401 on `/System/Info`),
  so the two streams could not be compared with ffprobe. The app's demuxer says
  both are `hls h264 1920x1080 yuv420p aac 2 ch`.
- **Open defect:** the YouTube account page traps the app. Esc does nothing and a
  rail click logs `accept 1` but the screen stays. Fix this before any more
  click runs.
- Not run: the three plays, the second source for the stalled item, the four card
  tests.

### Ninth pass: the account page lets go, and the stall has a cause

- Back cancels a code and leaves; the rail takes focus and opens on one click.
  Three ways out seen: Esc, rail click, rail focus + Enter.
- The code is drawn large with an honest countdown; expiry says so and one Enter
  issues a new code (`PRISM_DEVICE_CODE_TTL` shortens a code for a test run).
- **Stall cause, from the files:** Akudama Drive is `av1 Main 10-bit` 1920x1080
  in mkv (opus audio, 1422.891 s); Ah! My Goddess is `hevc Main 8-bit` 720x480
  (2x ac3). AV1 10-bit presents one frame and stops. Next: fall over to the next
  source when a stream presents one frame and stops, or add an AV1 decoder.
- **Token is fine:** 200 with the MediaBrowser Authorization header, 401 with a
  bare `X-Emby-Token`. The eighth pass sent the wrong header.
- Not done: the three plays (card clicks landed below the grid; cards are at
  canvas y 238..478) and the second source for Akudama.

### Tenth pass: AV1 accepted, stall fail-over, aim settled

- Aim: my coordinates came from the picture, not the canvas. The log prints the
  card rectangles and the click point; clicking a rectangle's centre plays.
- AV1: `libdav1d-7.dll` and `libaom.dll` ship in `build-win`, and FFmpeg lists the
  `libdav1d` decoder, so 10-bit AV1 software decode is present. The app still
  refuses AV1 by policy; the attempt to accept it failed run 380 in the unit tests
  that pin that policy, and is reverted. Changing it needs those tests changed on
  purpose.
- Fail-over: 12 s with at most one frame and the clock at zero logs
  `playback: stalled at the start … trying the next source` and opens the next
  source.
- Plays: Mario Bros. 3 (720x480) showed the show; Gumball (1920x1080) was black
  twice and the fail-over fired once without a picture.
- **Open:** many Jellyfin HLS transcodes still give one frame and stop, so the
  next job is to make the app take the direct file (DirectPlay) instead of the
  transcode, and to check Akudama Drive with the AV1 path.
- `PRISM_DEVICE_CODE_TTL` is now behind `STREMIO_DEV`.

### Next (in the owner's order)

1. **Clicks, by hand.** One person, one mouse, on the Sources page, server
   discovery, the Plex link screen, Jellyfin Quick Connect and the provider page.
2. **Subscriptions.** YouTube subscriptions, playlists and channel uploads once a
   real account is signed in; Jellyfin favourites and Continue watching next.
3. **Playback.** A real stream from Stremio, Jellyfin and Plex on the PC, a few
   seconds each, then stop. Same on the PS4.
4. Clean up the leftover "not run yet" lines in `docs/FEATURE_PARITY.md` as each
   one is proven.

## Desktop shortcut and icon check (13 December 2026)

The owner asked whether the Prism icon on his Desktop is the new one. It was,
but the shortcut opened the wrong build. Nothing was launched; every check below
is file work.

**What the Desktop shortcut pointed at.** `C:\Users\Error\Desktop\Prism.lnk`
had target `F:\AI\prism\build-clean\prism.exe` and icon
`F:\AI\prism\run\prism.ico,0` — an icon *file* beside the shortcut, not the
exe's own icon. Both exes report 2.0.4, but `build-clean` is the development
build folder; the installed copy is `F:\AI\prism\t-204\prism.exe` (the one the
uninstall registry lists as Prism 2.0.4 and the Start menu opens).

**The icon itself was not old.** Both exes carry the same embedded icon
(identical 32x32 resource). The outside file `run\prism.ico` (370,070 bytes,
10 December) and the shipped `t-204\prism.ico` (21,583 bytes, 12 December) draw
the same mark: at 256x256 the pictures differ by 0.4% of sampled pixels, which
is resampling noise. The two files differ only in how they store the frames
(`run` uses uncompressed frames, 256 down to 16; `t-204` uses compressed PNG
frames, 16/32/48/256).

**Changed.** Only `Desktop\Prism.lnk`, keeping its name: target set to
`F:\AI\prism\t-204\prism.exe`, working folder `F:\AI\prism\t-204`, icon set to
`F:\AI\prism\t-204\prism.exe,0` so the mark comes from the installed build
instead of a loose file. Nothing was deleted and no shortcut was created.

**Unchanged and verified.** The Start menu entry
(`...\Start Menu\Programs\Prism.lnk`) already pointed at `t-204` with icon
`t-204\prism.ico,0`, so it shows the same mark. No Prism item is on the taskbar
(the pinned folder holds Becca, Discord, File Explorer, Vivaldi, YouTube) and
none is in the Start layout (`start2.bin` has no Prism entry). The taskbar and
Alt-Tab picture comes from the exe's embedded icon, which is the Prism mark.

**Two shortcuts now do the same thing.** `Desktop\Prism.lnk` and
`Desktop\Needs You\Prism.lnk` have the same target and icon. Both were left in
place for the owner to choose between.

**Not verified.** Prism was not started (the owner was playing GTA 6), so nobody
has seen the pointer, the Settings → Check now answer, or the live taskbar
thumbnail. Those wait for the owner's own look.

## Keyboard prompts returned on the PC (13 December 2026, 2.0.5)

The owner reported that the Windows build showed pad buttons again. The cause was
in the code, not in a saved setting: there was no `prompt_icons.txt` in
`%LOCALAPPDATA%\Prism`, so no stored value was winning. Three faults together:

1. `theme::load_prompt_style()` was never called from `main.cpp`, so a saved
   choice could never be read.
2. Every screen writes its hint row in the console's own symbols (`×`, `○`,
   `□`, `△`, `OPTIONS`, `L1/R1`), and `ui::hints()` drew them as written. That
   is what the owner saw: pad symbols on a keyboard.
3. On a first run the glyphs followed the connected pad, and there was no
   Settings row for the choice.

**Now.** `theme::prompt_style()` is the one place that decides, and on Windows it
returns the keyboard and mouse set unless the owner chose a pad set in Settings.
A connected controller never changes it. `ui::named_hints()` maps every
hand-written pad symbol through the same table, so a PC footer reads Enter, Esc,
T, F, F10, Q and E, and the arrows stay arrows. Settings → Appearance →
**Button prompts** shows the choice (*Keyboard and mouse*, *Xbox pad*,
*PlayStation pad*) and one press walks the three; it is saved in
`<data dir>/prompt_icons.txt`. Startup logs one line:
`prompts: keyboard and mouse keys (Enter, Esc, arrows)`.

**Console unchanged.** On `STREMIO_PS4` the symbol table is bypassed and
`prompt_style()` keeps following the pad, exactly as before.

**Installed.** 2.0.5 was installed silently over `F:\AI\prism\t-204` with Prism
closed, and Prism was not started afterwards, so the pointer and the new prompts
are proven by the build, the tests and the log line, not by looking at the
screen.

## The pointer plays the video (13 December 2026, 2.0.6)

A full pass over the installed 2.0.5 on the owner's PC, driven on the second
monitor. Four faults, all fixed in code and re-tested on the built
`build-clean\prism.exe` at 1400x900 before anything was packaged.

1. **The player ignored the pointer.** A click on the picture logged
   `target -1, 0 targets` — there were no mouse hooks at all. `PlayerScreen`
   now has `mouse_hover/mouse_click/mouse_down/mouse_drag/mouse_up`, keeps the
   progress bar's rectangle from the last draw, and seeks from a press or a
   drag on it (`seek_to(fraction)`). A press that starts a seek does not also
   pause (`bar_drag_`).
2. **The controls now come back on movement.** The player remembers the
   pointer's last position and calls `show_overlay()` when it changes.
   `platform::mouse().moved` was not reliable: Windows sends no relative motion
   with every move, and none at all for a drag over a window that lost focus.
   For the same reason a drag reads `platform::pointer_now()` — the cursor as
   it is this frame — not the last motion event.
3. **`L1`/`R1` were drawn by hand** on the details page, and `▣` had no entry in
   the symbol table so it drew as a box. Both now ask the prompt set: a PC
   reads Q, E and F; the console keeps its own marks.
4. **Play Best could wait for ever.** `maybe_autoplay()` waited for *every*
   add-on to answer. One stalled add-on left the button on "Finding best…"
   with twelve sources on screen and did nothing when clicked. A source that
   has arrived is now enough to play, and the button reads Play Best as soon as
   the list has rows.

Also: the player's `R3` chip is `I` on a PC, and `I` is wired to the same page.

**Seen on the built exe.** The pointer brought the controls back; a click on
the picture paused and a second click resumed; a press on the bar seeked and did
not pause; a drag moved the bar to 22:39 of 45:19; Play Best started from the
details page; the footer read Enter, arrows, F10, T, I and Esc with no pad
glyphs. The prompt set was cycled Keyboard → Xbox → PlayStation → Keyboard on
the installed 2.0.5 earlier in the same pass, with the log naming each choice
and the footers changing each time.

**Not exercised in this pass.** Esc-to-stop, copy/paste on a link and signing
out and in: a Windows Security (UAC) prompt took the foreground part way
through and would not give it back, so clicks and keys reached the test window
only as posted window messages (fine for the mouse paths above, no good for
keys). Run those three by hand.

**Desktop shortcut.** `Prism Test.lnk` points at `F:\AI\prism\t-204\prism.exe`
with that exe's own icon. The owner's existing `Prism.lnk` points at the same
exe with the same icon, so the two are identical apart from the name; both were
left in place, as asked.

**Shipped.** Release
[v2.0.6](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/v2.0.6)
(release id 480001835) holds four files, each confirmed with an HTTP 200 and a
full download:

| Asset | SHA256 |
|---|---|
| `prism-ps4-2.0.6.pkg` (42,353,760) | `5d02136574955564c92d0d7c3511d518ee7837e2b46bcf77c40cfec1ec881b9a` |
| `Prism-Setup-2.0.6.exe` (75,246,279) | `edc6502b34fc16aabae7a333d17a01ded502b5d144794284df7eefd6de999d23` |
| `prism-windows-2.0.6.zip` (153,560,101) | `fae02e3089c8afd7d1ed2938f8689f8046927ab0111c5f2385bcda590da1ab95` |
| `SHA256SUMS.txt` (264) | the three lines above |

**Installed.** 2.0.6 sits in `F:\AI\prism\t-204`, placed by the silent
installer with Prism closed. The installed `prism.exe` hashes to
`5207322f87f8b91da27d75a052…`, the same as `build-clean\prism.exe`, so the copy
on disk is the build that was tested. `prompt_icons.txt` still reads `Off`
(keyboard and mouse), so the settings were kept. Starting it logged
`Prism 2.0.6 (unified media center)` and
`prompts: keyboard and mouse keys (Enter, Esc, arrows)`.

**Two Windows CI faults on the way.** The Linux desktop build has no
`platform::Mouse` or `pointer_now`, so the player's mouse code is guarded by
`_WIN32`; and a mouse click reaches the details screen as Accept, which
cancelled the Play Best wait in the same frame — the wait now ignores the press
that started it. Both were found by the CI build and by retesting, and both are
in the shipped package.

## Windows UI, mouse, lag, Play Best (23 December 2026, 2.0.10)

The owner reported on 2.0.9 that the PC build still had UI issues, mouse and
keyboard control fighting, lag, and Play Best not always picking the best
source or playing it back well. His PC is not reachable from here; the faults
below were found in the shared code and the Windows-only paths.

**UI / 4K.** The display scale handle was at `position / 26` while clicks use
25 steps, so clicking the drawn handle picked a value up to 5% away; the handle
now uses `(position - 1) / (positions - 2)`. Dragging saves the profile once on
release instead of every step. Desktop font atlas is 2048×2048 (PS4 keeps
1024) and only changed atlas rows are uploaded (`dirty_y0_`/`dirty_y1_`); at 4K
and high scale the 1024 atlas cleared and re-uploaded mid-screen. Source picker,
Server discovery and YouTube footers/toasts use `theme::canvas_h()/w()` instead
of 1080/1920. Settings Home-rows description is ellipsized; the player HUD row
switches to short chips when it does not fit. Hard-coded pad words in status
text (Search, Home, Details, Library, Connected services, Jellyfin, Plex,
YouTube, player stats) now use `ui::prompt_name()`.

**Mouse / keys.** `platform_windows.cpp` now keeps Up/Down/Left/Right and the
pad stick out of `held` while `g_text_active`; typing arrows no longer changed
filters or selection. `main.cpp` calls `mouse_hover` only when `mouse.moved`,
so scrolling under a still pointer does not pull focus back. The Back edge
(`ui::MOUSE_BACK`) is handled once in the main loop as Back, and the rail-row
shortcut is limited to ids below `ui::MOUSE_HINTS` (it used to swallow QuickMenu
and player targets). `ui::QuickMenu` registers a backdrop and one target per
row (`MOUSE_BASE = 920000`); `mouse_click` sets a pending choice that
`update()` returns, so the existing per-screen action code is unchanged. Hooks
added in Home, Discover, Library, Search, View All, Provider. `PlayerScreen`
registers rows, language tabs, Close (`930000`–`932999`), stats Close/prev/next
(`933000`–`933002`) and HUD hint chips (`934000+`); `mouse_down` no longer
seeks under the panel or stats page. Windows-only mouse hooks are under
`_WIN32` and were not compiled on this Linux host; CI compiles them.

**Lag.** `update.cpp` caches `auto_update_enabled()` (was one file open per
frame in `tick()`), checks `g_busy` first. `artwork::flush()` snapshots the
index under the lock and serializes/writes on a detached worker thread (was a
full JSON build and file write on the UI thread every second under the artwork
lock). Windows `log()` keeps the flushed file line but only writes stderr and
`OutputDebugStringA` with `PRISM_LOG_VERBOSE=1`. `present()` no longer sleeps
to a 16 ms budget after `eglSwapInterval(1)`. Font atlas uploads use the dirty
row band. `HomeScreen::hero_cache_` is capped at 32 titles. Jellyfin/Plex JSON
parsing on the UI thread was found but left for the next pass.

**Play Best / playback.** PS4 decoder limits (1080p, 45 fps, 20 Mbps, HDR,
10-bit, AV1) in `assess_format()`, `credible()` and `dimension_height()` are
now inside `#if defined(STREMIO_PS4)`; desktop uses
`video::dimensions_supported` (≤3840×2160), and Jellyfin
`direct_dimensions_safe()` / `direct_copy_score()` follow it. Jellyfin
`choose_source()` no longer prefers a transcode over a desktop 4K direct copy
(the transcode preference is inside the PS4 branch). `refilter()`'s
`best_stream_` badge now calls `best_index()`, so the badge and Play Best agree. `best_index()`
ranks all `streams_`, not only the filtered `visible_`. `Settings::fallback`
defaults to true; `play()` takes `automatic` (true from Play Best) and builds
up to four credible alternatives from all streams. Failure history expires
after 6 h (`FailureMemory`). Logs: `play best: pick=… score=… reason=…`,
`runner-up #2…`, `play: chosen …`, `play: next source=…`, `fallback: try N/M …
why='<error>'`. Mid-play 15 s frozen-progress watchdog (`presented_frames() >=
1`) and 20 s OPENING timeout in `PlayerScreen::update` call `try_fallback`;
desktop FFmpeg queue is 12 frames / 2.5 s audio (PS4 6 / 1.0 s). The audio &
subtitles hint row uses `L1/R1` (maps to `Q / E` on PC), the HUD Seek chip
steps +10 s, and the artwork index is written to a `.tmp` file then swapped in.
Not converted this pass: EpisodesScreen mouse hooks and read-only footer hints
on Home, Details, Search, Settings and Source picker.

Tests: 366 tests, 0 failed (new: `play_best_defaults_to_automatic_fallback`,
`play_best_expires_an_old_failure`; 4K tests branched for desktop vs PS4).
`tools/check_version.py`, `tools/check_sources.py`, `git diff --check` pass.
Windows build is compiled and tested by CI only. Not verified: anything on the
owner's PC/PS4, actual frame rate, or the Windows mouse hooks at runtime.

## Wrong Jellyfin show, connection log, Plex code and Settings keys (23 December 2026, 2.0.9)

The owner reported on 2.0.8 that The Suite Life of Zack & Cody from Jellyfin
played a two-girls-sharing-a-room show, that connections still failed, that the
Plex link was a long external account id and that Settings needed keys.

- **Cause of the wrong show (inferred; his server is not reachable from here).**
  His Jellyfin carries wrong IMDb ids on shows (seen earlier: "Trackmaster NZ"
  carried Taskmaster NZ's id). A server item that carries another show's id
  was merged into that id's card (`unified::group`) and accepted by the id
  resolver; a card pinned to the server then took the meta of that id — the
  other show's name, year, episodes and add-on streams.
- **Id merge needs the titles to agree** (`unified::titles_agree`: "and" equals
  "&"). `MediaResolver` refuses an IMDb-matched item whose title disagrees, and
  its title match folds "and"/"&".
- **A server-pinned card ignores another show's meta** (`meta_other_show_` in
  `details_screen`): it keeps the card title, year and overview, drops the
  meta's videos and streams, uses the server item id for episode video ids so
  no add-on is asked about the other show, and logs
  `details: ignored meta '<name>' id='<id>' for card '<card>' item='<id>'`.
- **Episodes of another series are dropped** (`jellyfin::owned_episodes`, used
  by `resolve_series` and `load_native_episodes`): an episode is kept only when
  its `SeriesId` is this series; "The server listed episodes for another show,
  not this one." when none is left.
- **Confirmed matches are judged by name too** (`media_resolver`): a remembered
  copy titled another show is skipped and the normal lookups run; an item the
  server returns for a confirmed match must agree with the target's name.
  `remember_native` saves nothing while `meta_other_show_`, so the other
  show's id is not bound to this copy; library, watched and Stremio-library
  actions on such a card never use the other show's id or art. `title_key`
  folds "Marvel's" and a trailing bracket note ("(US)"); two different notes
  (US against UK) stay apart.
- **`native play:` log line** gives the name, item id, source id, method and
  URL (no token, no query) of every server copy that opens.
- **Connections.** Jellyfin `request()` retries a GET once when the server gave
  no answer (status 0), logs every request outcome with its time
  (`jellyfin: GET /Users/... -> 200 (12 ms)`) and trims a trailing slash from
  the address; `Store::add` and `assign_missing` trim it too.
- **Plex.** The pin request uses `?strong=false`; a code longer than 4
  characters is refused with a message; the link and QR are
  `https://plex.tv/link/?pin=<code>` (was `?code=`).
- **Settings keys.** Tab maps to R1 and Shift+Tab to L1 on Windows when not
  typing, so the Settings tabs change from the keyboard.

**Checked here:** 364 unit tests, 0 failed (from the repo root);
`jellyfin_live` against two mock servers and `plex_live` both pass; and a
headless before/after run of the Linux build against a mock Jellyfin whose two
Suite Life series both carry Deck's `tt1181917` plus a mock add-on that answers
`tt1181917` as Deck, same card and key script. 2.0.8 (`6501177`) showed The
Suite Life on Deck on the details page (Deck's art, 2008–2011, Deck episodes)
and asked the add-on for `/stream/series/tt1181917:1:1.json`. 2.0.9 logs
`open card: card='The Suite Life of Zack & Cody' meta_id='tt1181917'
pinned=conn-sl item='sl-zack'`, `details: ignored meta 'The Suite Life on Deck'
id='tt1181917' for card 'The Suite Life of Zack & Cody' item='sl-zack'`,
shows 2005 and S1 E1 Hotel Hangout / S1 E2 The Fairest of Them All, asks the
add-on only for `sl-zack:1:1`, and `native play` shows name='Hotel Hangout'
item='sl-zack-e1' url=http://127.0.0.1:28191/Videos/sl-zack-e1/stream.
A fresh run with the final build writes no `confirmed_matches.json`; before the
remembered-match guard it bound Deck's `tt1181917` to `sl-zack-e1`.

**Not checked:** the owner's own Jellyfin, his PC and his PS4. The Windows
build was compiled by CI only (Tab/Shift+Tab and the Plex link were not pressed
on a PC). Playback of the exact show on PS4 stays unproven until the owner
checks it.

## Deep pass: empty lists, and the sign-in link (13 December 2026, 2.0.8)

A deep pass over both builds, with no input taken from the owner's keyboard or
mouse. Two faults and one layout fault, fixed and checked.

- **Empty list, row −1.** `std::min(count - 1, selected + 1)` with no lower
  bound gives −1 when the list is empty, and Select then reads row −1. Two live
  sites: the Discover menu columns (`column_items(-1)`) and the player's audio
  column (`audio_tracks_[-1]`). Both now go through `nav::list_move` /
  `nav::list_valid`, which always return a real index.
- **Sign-in page lost Open in browser and Copy link.** The declarations and the
  header comment survived the 4 December restructure, the drawing and the mouse
  targets did not, so a PC had to type the address by hand and a link that never
  arrived had no Retry. Restored as two chips under the address, plus "Get a new
  link" when there is none; both are absent on the console, where there is no
  browser and no clipboard.
- **Sign-in page overlapped at 1280×720.** The address ran under the QR code,
  the chips sat on the status line and the button touched the hints. The left
  column is now laid out as one block against the footer, the address takes the
  largest font that shows all of it, and long text is cut with an ellipsis.
- **`PRISM_WINDOW_POS=x,y`** was added so a test can run the real program off
  screen. The pass used it with `PRISM_DATA_DIR` on a throwaway folder.

**Checked here:** build clean, `ctest` 4 of 4, the new `nav` rules compiled and
run on the PC against the exact cases of the new unit test, and an off-screen
start of `prism.exe` on a throwaway profile that drew the sign-in page, ran the
update check and created a link, with a capture showing no overlap.

**Not checked:** anything that needs a click or a key (SDL reads the real
keyboard and cursor, so posted messages cannot drive it), the sign-in round trip
with a real account, and a PS4 console.

## Search results open again (13 December 2026, 2.0.7)

Two faults from the clean-profile pass, fixed and driven on the built
`build-clean\prism.exe` before anything was packaged.

- **Typing belongs to the query field.** `SearchScreen` switched the platform's
  text mode on for every frame, so Enter reached the page as Options, Space was
  swallowed, `T` typed a letter instead of opening the card menu, and the raw
  text block appended the query even with the results focused. Text mode is now
  on only while `area_ == FIELD` and no menu is open.
- **Result cards are click targets.** The grid registered none, so no pointer
  could open a result (a click logged `target -1, 9 targets`). Each visible card
  now adds a target under `MOUSE_CARD_BASE`, and hover and click both move the
  highlight to it and open it, the same way Home does.
- **Eight more units under the chip row**, so `Enter Type` no longer sits on the
  `YouTube` chip.

**Seen on the built exe**, clean profile, YouTube guest search, 1298x767 window:
Enter searched `trailers`; Enter on a result logged
`open card: card='…' meta_id='youtube:…' pinned=youtube` and opened its details
page with one source; Enter there started playback (`player: FFmpeg backend`,
`ffmpeg: opened in 8.8 s: hls, video vp9 3840x2160 yuv420p, audio aac 2 ch`,
`player: state 3`); `T` on the search page opened the Actions menu; a click on a
card logged `mouse click target 820000 accept 1` and opened that card. `ctest`
4 of 4.

**Not fixed:** with the rail hidden, a sliver of the Prism wordmark still shows
through the page title on the standalone YouTube page.

## Promo screenshots from a clean profile (13 December 2026)

Clean shots for a PKG Zone post were taken from the installed 2.0.6 in
`F:\AI\prism\t-204`, with no personal detail anywhere in the frame.

**Throwaway profile.** Prism ran with `PRISM_DATA_DIR=E:\AI\prism\promo\profile`.
The log was written inside that folder and reads `session: signed out`, so the
app used the empty profile and not `C:\Users\Error\AppData\Local\Prism`. The
owner's own profile was not opened.

**Capture.** Window on the primary display with a 1280x720 client, which at
150% scale draws a 1920x1080 framebuffer. Each frame came from `PRISM_SHOT`
(glReadPixels of the backbuffer), so no taskbar or other window can appear, and
each file was cropped to exactly 1920x1080.

**Saved in `E:\AI\prism\promo\`.** `01-services.png` (the Connected services
list: Stremio, YouTube, Add Jellyfin/Emby/Plex) and `02-search.png` (YouTube
search for "trailers" with real public results). Both were checked at full size
for emails, names, avatars, addresses and paths; none is present.

**Skipped, and why.** Home, Discover, Library, add-ons, details, Settings and
the player all need a Stremio session, or a Jellyfin/Plex server, and a clean
profile has neither. The sign-in page is the third account-free screen, but it
shows a live device QR code and link, so it is not publishable. No content was
invented to fill them. The 1200x630 header crop was not made: it was asked for
from the player shot.

**Faults seen at 1920x1080 on the PC.**

1. **Search results cannot be opened.** The search page keeps its text field in
   typing mode for every frame, so Enter arrives as Options and does nothing,
   and Space is swallowed. `T` does not open the card menu either: it types a
   `t` into the query. The result cards register no mouse target at all (a
   click at 799,530 logged `target -1, 9 targets`), so Details and Play Best
   are unreachable from search on a PC. **Fixed in 2.0.7.**
2. **The page header overlaps the brand mark** with the rail hidden: the Prism
   wordmark is drawn at the content margin and a sliver of it shows through the
   page title on the standalone YouTube page. **Still open.**
3. **The hint row sits tight against the source chip** under the query field
   (`Enter Type` directly below the `YouTube` chip). **Fixed in 2.0.7.**

## Installed 2.0.8 on this PC (13 December 2026)

The three Prism shortcuts - `Desktop\Prism.lnk`, `Desktop\Prism Test.lnk` and
`Desktop\Needs You\Prism.lnk` - all started 2.0.6 because each one pointed at
`F:\AI\prism\t-204\prism.exe`, the 2.0.6 install. That folder is untouched.

- The `v2.0.8` release carries no Windows installer, so
  `F:\AI\prism\dist\Prism-Setup-2.0.8.exe` was built from `build-clean` with
  `installer/build_installer.ps1` (71.8 MB, sha256 `8786fa7c...d293c6`).
- It was installed silently into a fresh folder, `F:\AI\prism\t-208`:
  `/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /NOCANCEL /DIR=F:\AI\prism\t-208 /TASKS=desktopicon`.
  No click was needed; Setup exited 0. Log: `dist/install-208.log`.
- `t-208\prism.exe` reports `FileVersion=2.0.8` and sha256
  `27b737cad85edd2ca3fbe3402bb0236a22f1208249146ced33909fec5168bfc7`, the same
  file as `build-clean\prism.exe`. It logs `Prism 2.0.8 (unified media center)`.
- The three shortcuts, and the Start menu and Public Desktop ones the installer
  wrote, now target `F:\AI\prism\t-208\prism.exe` with start-in
  `F:\AI\prism\t-208`. Names, icons, window style and descriptions are unchanged.
- Each shortcut was read back and its target started off screen
  (`PRISM_WINDOW_POS=4000,2000`, own `PRISM_DATA_DIR`): all three logged 2.0.8.
  The shortcuts themselves could not be pressed; the owner's input is off limits.

## CI builds the Windows installer (14 December 2026, 2.0.9 work)

The `v2.0.8` release carried the PS4 package and the screenshots, and no Windows
download. The same was true of 2.0.0 to 2.0.7: every `Prism-Setup-*.exe` on the
owner's disk came from `installer/build_installer.ps1` run by hand, and the
pipeline never made one or looked for one.

- **`windows` job added to `.github/workflows/build.yml`.** It runs on
  `windows-latest`, installs the MSYS2 UCRT64 toolchain and the same libraries a
  local build needs (SDL2/sdl2-compat, ANGLE, FreeType, HarfBuzz, libiconv,
  FFmpeg, Python), then runs the two commands from `BUILD-WINDOWS.md`. It checks
  that `prism.exe` reports the `VERSION` value and that the SDL2, SDL3, ANGLE and
  five FFmpeg DLLs sit next to it, builds `Prism-Setup-<VERSION>.exe` with the
  repository's own `installer/build_installer.ps1` and `installer/Prism.iss`, and
  uploads it as the artifact `prism-windows-<VERSION>`. `actions/cache` keeps the
  MSYS2 package downloads (`D:/msys64/var/cache/pacman/pkg`).
- **`build_installer.ps1` gained `-AllowSystemDrive`.** The "output folder must
  not be on C:" rule is local; the job passes the switch, because a runner's
  only writable disk is C:. Local builds keep the rule.
- **`release` now needs `[ps4, desktop, windows]`,** downloads the installer
  artifact into `dist`, publishes `dist/Prism-Setup-*.exe` beside the pkg, writes
  both files into `SHA256SUMS.txt`, and downloads both back from the public
  release to check them against that file. The pkg, checksum and screenshot
  publishing is otherwise unchanged.
- **The guard: `tools/require_windows_installer.sh`.** The release job runs it
  before it publishes. It fails the run with a clear message when `dist` has no
  `Prism-Setup-<VERSION>.exe`, when only an installer with another name is
  there, or when the file is smaller than 10 MB. A tag release can no longer go
  out with the PS4 package alone.
- `BUILD-WINDOWS.md` has a "How CI builds it" section with the same steps.
- **Tested on CI first, on a throwaway tag.** Run `49202126094` (dispatch on a
  branch, `release_tag=ps4-alpha-0.0.1`) built the installer, published it with
  the pkg and the screenshots, and the verify step reported
  `Prism-Setup-2.0.8.exe: OK` against `SHA256SUMS.txt` next to
  `prism-ps4-alpha-0.0.1.pkg: OK`. That throwaway release and its tag were
  deleted afterwards; `v2.0.8` was not touched. Run `49202128917` removed the
  installer before the check, and the release job stopped at
  "no Prism-Setup-*.exe in dist" with no release created.
- Still built by hand: nothing for a release. The local `F:\AI\prism\dist`
  installers stay as they are; a future release takes the installer from the
  run's own artifact.

## Play Best waits for the server copy, Jellyfin sidecar subtitles (20 December 2026, 2.0.9 work)

The owner said both the PC app and the PS4 app "have been having playback
issues". No log from his PC or PS4 is in this cloud copy (no `F:` drive, no
Prism data folder, no crash log), so this pass starts from the code and a local
mock Jellyfin server.

**Reproduced here.** The local desktop build ran against the mock Jellyfin
(`.qa-mock/serve.py`) behind a small proxy that holds the server's search and
episode replies for 8 s, with a local add-on that returns a 1080p stream at
once. Library -> the Breaking Bad card (pinned `conn-mock-jellyfin` `jf-4`) ->
Play Best:

- **Before:** Play Best did nothing. The log shows the card open, the server
  item loaded, and then no stream, no `PlaybackInfo` request and no player.
  The same code plays the add-on stream instead of the card's copy when the
  add-on answers before the server item does.
- **After:** Play Best waits for the server lookup and the episode list to
  finish, then asks the server for the card's own copy first
  (`/Shows/jf-4/Episodes` from the pinned source) and uses the add-on stream
  only when the server cannot supply the episode. The mock has no second
  season and no video bytes, so no picture was played here.

**Cause.** 2.0.6 (`be8adcc`) changed the `maybe_autoplay()` gate to
`if (!sources_ready() && visible_.empty()) return false;`. A non-empty add-on
list made the gate pass while `meta_loading_`, `native_loading_` (the server
lookup) or `native_direct_loading_` (the card's own item) were still true.
`pinned_native()` was then -1 (the card played an add-on stream in place of
its server copy), or it matched and `play_native_source()` returned at its
"Finding server sources..." guard after `play_best_pending_` was already
cleared (Play Best did nothing and never retried). Shared code, so both
platforms.

**Changed.**

- `src/ui/playback_intent.h`: new `autoplay_ready(meta, native, direct,
  episodes, streams_done, source_arrived, no_video)`. Every native path must
  settle first; a stalled add-on still cannot hold Play Best once one add-on
  source has arrived. `sources_ready()` is removed (it had no production
  caller; its checks now live in the `autoplay_ready` test with
  `source_arrived = false`).
- `src/ui/details_screen.cpp`: `maybe_autoplay()` uses `autoplay_ready()` with
  `!streams_.empty()`. `refilter()` reads and writes `streams_list_.selected`
  in the combined row space (server copies first, then add-on rows) instead of
  treating it as an add-on index, so the Square toggle and late add-on answers
  keep the highlight on the same row. A resolution or add-on chip press still
  resets the highlight to row 0 (`set_filter()`), as before.
- `src/providers/jellyfin.cpp`: the SubtitleProfiles block added by `c006a0a`
  had an inverted platform check (`if (!av1_decode_available())`): the PS4 sent
  a block the commit said it would leave alone, and the PC did not send it.
  Now `if (av1_decode_available())`: the PC gets the sidecar formats, the
  console keeps its old shape. `SubtitleStreamIndex=-1` and
  `SubtitleMethod=External` stay on both. **This is a profile-shape fix, not a
  proven burn-in fix:** the request already sends `SubtitleStreamIndex=-1`,
  which Jellyfin's `StreamBuilder` treats as "no subtitle selected" (the
  default subtitle is only chosen when the index is absent), so a real server
  was not burning a subtitle because of the missing profile. The PC 10-bit
  stall is not proven fixed by this line.
- Tests: `autoplay_does_not_use_an_early_addon_source_while_a_server_copy_loads`
  and `jellyfin_profile_asks_for_sidecar_subtitles_on_the_desktop`.
- Same index space in two more places: the Options button read
  `visible_[streams_list_.selected]` and could read past the add-on list when
  server rows were present (now it subtracts the server rows and checks the
  range), and a Details page opened with `play_best` (next episode, quick-menu
  Play Best) now stamps `play_best_at_` in the constructor, so the first button
  press no longer cancels that autoplay now that the gate can wait longer. The
  unused `DetailsScreen::sources_ready()` helper is gone.

**Checked here.** Linux desktop build (`-DSTREMIO_DEV=ON -DSTREMIO_TESTS=ON`)
builds; `stremio_ps4_tests` 354 tests, 0 failed checks; `jellyfin_live` and
`plex_live` against their mocks pass; `python3 tools/check_sources.py` agrees
(88 sources); `git diff --check` clean; the before/after run against the mock
above, and the auditor re-ran the same headless Play Best scenario on the
final tree (exit 0, same log lines).

**Not checked here.** The Windows exe and installer (built only by CI here), the
PS4, a real Jellyfin or Plex server, and real video playback (the mock serves
no video bytes). The standing rule still applies: the exact show for each card
must start on both platforms before this is proven.

**Seen once, not explained.** Two runs of the delayed-mock scenario on the old
build segfaulted (exit 139) about 1 s after the details page opened; with line
buffering and after the change it did not happen again, and no trace was
captured. Run the Windows build by hand before trusting it.

### Self-review of the playback fix (20 December 2026, same branch)

Read through the Play Best path against what a real Jellyfin or Plex server
returns (direct play, transcode, subtitles on and off, series episode start,
next-episode autoplay). Found and fixed:

- **Late server copies moved the highlight to another source.** Server copies
  are drawn above the add-on rows. When one arrived after the list was drawn
  (slow title lookup, or the list was rebuilt), the stored row number kept its
  number and now pointed at a different source. New
  `playback_intent::row_after_native_change()`: a moved highlight on an add-on
  row moves down with its row; a highlight on a server row stays in range.
  `DetailsScreen::native_rows_changed()` applies it wherever `native_sources_`
  changes (clear, direct item, resolver answer). Test:
  `source_row_stays_on_its_addon_when_server_copies_arrive_late`.
- **A listed server row refused to play while the title lookup was running.**
  `play_native_source()` said "Finding server sources..." and returned when
  `meta_loading_`, `native_loading_` or `native_direct_loading_` was true, even
  for a row already on screen (the card's own item often answers before the
  title search). It no longer bails: the picked row plays, and `build_native_card()`
  now fills the card as soon as any server copy exists. Play Best still waits
  for every path in `maybe_autoplay()`.
- **Plex transcode asked Plex to choose a subtitle (`subtitles=auto`).** Plex's
  API defines `auto` as "compute the appropriate subtitle setting
  automatically" and `burn` as "burn the selected subtitle; auto if no selected
  subtitle". Prism never selects a Plex subtitle and cannot show Plex sidecar
  subtitles, so `auto` can burn a default subtitle into every transcode (a full
  video re-encode). `plex::transcode_url()` now sends `subtitles=none`. Direct
  play is unchanged. Tests in
  `plex_playback_prefers_direct_and_keeps_an_hls_route`,
  `plex_av1_never_becomes_direct_play` and `tests/plex_live.cpp` (mock Plex
  checks the query).
- **Plex items lost their library id.** `plex::item_from()` did not read
  `librarySectionID`, so the card's own-item lookup (`resolve_native` ->
  `fetch_item`) returned an empty library id, and a profile with library
  allowlists refused the card's Plex copy. Mapped `librarySectionID` to
  `library_id`; test `plex_metadata_keeps_the_library_it_came_from` and the
  mock Plex now carries `librarySectionID`.

Found, not changed here (recorded so the next pass starts from facts):

- **Sidecar subtitle files from Jellyfin/Plex are not listed.** The player
  draws embedded text tracks the decoder reports (FFmpeg `subtitle_tracks()`),
  and add-on subtitles for Stremio streams. Prism does not yet fetch a server's
  separate `.srt`/`.ass` subtitle streams, so with burn-in off a server title's
  sidecar subtitles do not appear in the Audio & subtitles panel. Embedded
  tracks still do.
- **Jellyfin sends the season id as `ParentId` on an episode.**
  `jellyfin::item_from()` stores `ParentId` in `library_id`; for an episode that
  is its season, not its library. Under a library allowlist the pinned episode's
  direct lookup is therefore refused (`library_id_allowed`), and the episode is
  found by the title resolver instead (same episode, one extra lookup). The
  route still plays the exact episode; the mapping should be corrected when the
  library-provenance work is touched.
- **Jellyfin sidecar profile naming.** `av1_decode_available()` is used as the
  "desktop vs console" test in the Jellyfin profile because it is the existing
  platform constant (true on PC, false on PS4). Its name says AV1, so keep that
  in mind when editing the profile.
- **Audit follow-ups (same day).** `play_native_source()`'s `next()` clears
  `native_launch_pending_` first and returns false (so the error is shown) when
  the list generation changed while a launch was negotiating; a rebuilt native
  list that drops the row the user was on rests the highlight at the top so new
  server copies land under it; the production-dead `sources_ready()` is
  deleted; the PR text and comments now call the Jellyfin SubtitleProfiles line
  a profile-shape restoration, not a proven burn-in fix.
