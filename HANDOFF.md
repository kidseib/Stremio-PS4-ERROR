# Catalog Stream development handoff

Repository: https://github.com/kidseib/Stremio-PS4-ERROR
Active branch: `develop`. `git rev-parse HEAD` on this branch is the exact
current handoff commit.

Latest preview: [ps4-1.8.17-preview.1](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.8.17-preview.1)
— `prism-ps4-1.8.17.pkg`, APP_VER `01.08`, 40,304,640 bytes, SHA256
`44df33aff5b7f45b4d1d1d390efaaad7814b8577fa612d9e0a33c50e7317f318` — built from `b89ee73` by run
[47335392085](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47335392085) (green:
PS4 package built and validated, desktop build with tests and the live Jellyfin
checks passed, publish job verified the public download; the download was also
verified by hand with `sha256sum -c SHA256SUMS.txt`).
**It has not run on a PS4 or a real Jellyfin server**, so its own hardware
results are unknown; the console checklist is in `docs/releases/1.8.17.md`.
The intermediate integration builds 1.8.16 (`414cf5bb…8ea8`), 1.8.15
(`4dcb9dcc…56eb`) and 1.8.14 (`75d1a07f…7549`) remain available but are
superseded; see their notes for what each pass did and missed.
Rollback remains [ps4-1.8.7-preview.1](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.8.7-preview.1)
(`prism-ps4-1.8.7.pkg`, 40,239,104 bytes, SHA256 `3e05f854…32ade7`, run 47302118899);
1.8.12 is `05ebb744…d28d` (run 47324004095), 1.8.11 is `e65db23d…2985`
(run 47320737169), 1.8.10 is `be01d4f9…b565` (run 47317539476), 1.8.9 is
`11e7ddaa…90cd5` (run 47311969828), and 1.8.6 is `7ba50ff5…34aa55cc`
(40,108,032 bytes, run 47289709139). The superseded 1.8.8 (`4633042c…c82d64`,
run 47308851841) is available but is not the recommended rollback; 1.8.4 is
the last package the owner reported working for playback.
Superseded: 1.8.1 (`70fcc9c0…b405`, run 47272023621), 1.8.0 (`c1f40745…3aec`,
run 47269439524), 1.7.0 (`c7596247…325e`, run 47262174016), the 1.6.3
credential-hygiene patch (`6dd1161e…be2f`, run 47187396903), 1.6.2 and 1.6.1.

[ps4-1.6.0-preview.1](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.6.0-preview.1)
(`70836752…56bb7`, 39,714,816 bytes, run 47125890456) has the Jellyfin bug: its
device login succeeded and every library request was refused.

This is the first package with Prism's **own** console identity: title
`PRSM00001`, content `IV0000-PRSM00001_00-PRISMPS4CLIENT01`, APP_VER `01.06`.
Earlier packages used Catalog Stream's `CSTV12642` and installed over that app;
1.6.0 installs beside it and beside the 1.5.0 preview. 1.6.0 kept using
`/data/catalog_stream_ps4/`; from 1.6.1 Prism owns `/data/prism_ps4/` and copies
the existing accounts there on first launch (see the 1.6.1 section). The last
`CSTV12642` build remains available as
[ps4-1.5.0-preview.2](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.5.0-preview.2)
(39,714,816 bytes, SHA256
`4be26d2f949b447fa0f12d83c2af06f5b792b4ba9f7306dbb5d5931a8ec1daf1`);
`ps4-1.5.0-preview.1` is superseded because of its Settings-window and
rail-numbering defects.

Previous package, accepted by the owner on GoldHEN 14.02:
[ps4-1.4.0-preview.2](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.4.0-preview.2)
— `prism-ps4-1.4.0.pkg`, APP_VER `01.04`, 39,452,672 bytes, SHA256
`70743fdaebfff798c0a1eb1c82888b2dbba07f9fb162f731998ef02a07770749` — built from
`48407cacadff1e79d70ec72bccd2705dd1c1b317` by run
[47079929452](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47079929452)
(green: PS4 package validated, desktop build and unit tests passed, publish job
verified the download). The tag resolves to that exact commit.

[ps4-1.4.0-preview.1](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.4.0-preview.1)
(`d7b3611`, SHA256 `cd96bdeaabf2d7942fac5eb55d91919fc25ae89034233c745b4d4d1ad4abe268`,
run [47078092035](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47078092035))
is the same build published one commit earlier. Its package and checksum were
also verified by hand, but the publishing job ended red: its post-publish check
looked up the release tag in a clone made before that tag existed, so
`git rev-list` came back empty and the comparison failed. `48407ca` fetches the
tag first; Preview 2 is that fix proven end to end. **Use Preview 2.**

The tested rollback is still
[ps4-1.3.0-preview.1](https://github.com/kidseib/Stremio-PS4-ERROR/releases/tag/ps4-1.3.0-preview.1),
built from `6217ae3bde41df252c70c776b29d48cdcfdbbaf7` by run
[47048657525](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47048657525).

## 1.8.17 — search and library policy closure

Baseline `ps4-1.8.16-preview.1`. Server Search now applies
`library_id_allowed` on the first page, Load more and cached rows before any
cross-source merge, and requests `OfficialRating`; HIDDEN Stremio remains
searchable; Home keeps native pool/Continue rows from permitted libraries while
hiding saved entries without provenance; Library checks local Stremio ratings
and blocked collection services; reused Home rows clamp their selection.
**Verified:** 159 unit tests (including the `OfficialRating` URL assertion);
desktop RelWithDebInfo build; live Jellyfin PASS 0 failures against two mock
servers with distinct tokens/names on 18096/18097; three audits of the policy
work, with the remaining fixes above applied. **Not verified:** PS4 hardware,
real Jellyfin, rendered screenshots, Stremio add-on search paging, native
collection sync; Discover aggregation and resident-search memory remain open.
**Published:** `ps4-1.8.17-preview.1` from `b89ee73`, run 47335392085,
40,304,640 bytes, SHA256 `44df33aff5b7f45b4d1d1d390efaaad7814b8577fa612d9e0a33c50e7317f318`;
the downloaded package was checked against the published `SHA256SUMS.txt`.

## 1.8.13 — final watchdog cleanup

Baseline `ps4-1.8.12-preview.1`. The fired state is preserved across a pause or
stream change and is cleared only by an explicit reset/new playback; repeated
upload-failure logs are emitted at the first failure and every 30th instead of
once per frame. Diagnostic field meanings are documented by the enum.
**Verified:** 158 unit tests including the fired-state pause case; native
Jellyfin H.264 480 x 270 upload verifies with `GL 0x0000, failed 0` and the
watchdog stays quiet; artwork release/resume unchanged. **Not verified:** PS4
hardware, AvPlayer/NV12, paced no-frame fixture, per-frame GL cost.
**Published:** `ps4-1.8.13-preview.1` from `449523c`, run 47326452825,
40,239,104 bytes, SHA256 `b466636c87f62613eb5be353fda42ba17a999c842376f32627470214bd9bbb16`;
the downloaded package was checked against the published `SHA256SUMS.txt`.

## 1.8.12 — verified frame presentation

Baseline `ps4-1.8.11-preview.1`. 1.8.11's presented count advanced after an
upload attempt, so a failed `glTexSubImage2D()` on an existing texture could
still look like a new frame. Both backends now drain earlier GL errors, upload,
and check `glGetError()` on every frame; only verified uploads advance the
count, and a failed texture is discarded. Persistent failures are logged and
recorded. The export also gets a `video-format` event (codec id 1 H.264, 2 HEVC,
3 AV1, 4 VP9, 5 other; height; backend). **Verified:** 158 unit tests; native
Jellyfin H.264 480 x 270 logs `GL 0x0000, failed 0` and does not trip the
watchdog; three repeated Home-to-player transitions release and resume the
artwork cache. **Not verified:** PS4 hardware, AvPlayer/NV12, paced no-frame
fixture end-to-end. **Published:** `ps4-1.8.12-preview.1` from `6e3b4c4`,
run 47324004095, 40,239,104 bytes, SHA256 `05ebb7444cf5a1f3629d6155aff5de740b4211b275b08678717a0618d808d28d`;
the downloaded package was checked against the published `SHA256SUMS.txt`.

## 1.8.11 — mid-playback stall detection

Baseline `ps4-1.8.10-preview.1`. The 1.8.10 watchdog inferred presentation
from `player_->frame().valid()`, but both backends leave the last texture
valid after decoding stops. A stream that showed one frame and then froze
while audio continued therefore still produced an indefinite picture. Both
backends now expose a monotonic `presented_frames()` count; the watchdog
resets on a new count, requires the media clock to advance 0.5 s before it
starts, resets after 1 s without clock progress, starts a fresh window on a
seek, and runs in PLAYING and BUFFERING. AvPlayer metadata is sampled again
after an empty first result. Error diagnostics record wait, presented count
and position. **Verified:** 158 unit tests (including mid-stall, seek, frozen
clock and exact timeout); valid native Jellyfin H.264 still presents 480 x 270
with `GL 0x0000` and does not trip it; three repeated Home-to-player
transitions each release and resume the artwork cache. **Not verified:** PS4
hardware, AvPlayer/NV12, and a paced audio no-frame fixture end-to-end.
**Published:** `ps4-1.8.11-preview.1` from `4d9737c`, run 47320737169,
40,239,104 bytes, SHA256 `e65db23d48b16a6695a5cc995b4c06cada5ccfc22c52d84f123127eef1102985`;
the downloaded package was checked against the published `SHA256SUMS.txt`.

## 1.8.10 — no-frame playback recovery

Baseline `ps4-1.8.9-preview.1`. The remaining black-picture case is a stream
that reports a video track, starts its audio clock, and never presents a
decoded frame. The backend's `PLAYING` state was treated as success, so audio
could run indefinitely over a black screen. Fix: `AudioOnlyWatchdog` requires a
decoded frame within 8 seconds while video is declared; on timeout it records
`video-no-frame` (wait, backend, source), pauses the audio, records the failure
in playback history, and either opens the next ranked fallback or shows a
meaningful error. The watchdog ignores audio-only streams, pause/buffering and
valid first frames; it never switches decoders. Playback errors accept Triangle
to export `diagnostics.txt`. AvPlayer now publishes its video-track metadata so
the watchdog applies to the hardware path too.
**Verified:** 156 unit tests (watchdog timeout, reset, audio-only and pause
cases); valid native Jellyfin H.264/AAC still presents a decoded 480 x 270
frame with `GL 0x0000` and does not trip the watchdog; artwork release/resume
unchanged. **Not verified:** PS4 hardware, AvPlayer/NV12, and the no-frame path
end-to-end with a paced audio fixture; the owner must retest the black-1.8.5
titles. **Published:** `ps4-1.8.10-preview.1` from `f5eb7bc`, run 47317539476,
40,239,104 bytes, SHA256 `be01d4f946d083ea8bd94c2c293d4816487fb1ab37cd926494124235af52b565`;
the downloaded package was checked against the published `SHA256SUMS.txt`.

## 1.8.9 — corrected PS4 black-picture playback hotfix

Baseline `ps4-1.8.7-preview.1` (built from `5a4b0de`; docs at `b3a7f8c`; player
source unchanged since 1.8.4). P0 regression: the owner's 1.8.5 console test
played audio with a black picture on every video. Most consistent cause:
1.8.5's unified Home filled an artwork cache capped by
count (160) rather than bytes; at 640 x 960 RGBA a poster is 2.4 MB, so the
cache could claim ~390 MB against PS4 Piglet's 170 MB flexible / 256 MB video
memory. The player's 1920 x 1088 upload then failed, and neither
`make_texture()` nor `glTexSubImage2D()` checked `glGetError()`, leaving a black
texture while audio continued. Provider playback also kept uploading Home
artwork because `main.cpp` gated `images::update()` on Stremio's player flag,
which native Jellyfin playback never sets. Fix: byte-bounded 96 MB cache at
640 px, all artwork textures released before the player opens and uploads
suspended until it closes, GL error checks plus sanitized upload/decode logs.
**Verified:** 152 unit tests; desktop H.264 native Jellyfin and Stremio paths and
HEVC with visible decoded frames, upload probe `GL 0x0000`; cache release logged.
**Not verified:** PS4 hardware (no Piglet memory pressure in the harness). Owner
must retest the black-1.8.5 titles. No player rewrite; accounts, profiles,
collections, unified Home, access policy and screensavers unchanged.
1.8.8 was published first and exposed a cache-generation race in the release
audit. Each artwork request now captures an epoch that `begin_playback()`
increments; callbacks from before playback are dropped, so a request started
before the player cannot add a second texture after Home restarts the same URL.
`main.cpp` also lets the image cache own the playback gate instead of Stremio's
`playing()` flag. The corrected desktop rerun showed the native 480 x 270 frame
and Home posters reloading after exit.
**Published:** `ps4-1.8.9-preview.1` from `4ceaf2f`, run 47311969828, 40,239,104
bytes, SHA256 `11e7ddaafad9f6f1e2f1a453c9a51336e87cb767dd66a86511ce42e033590cd5`;
the downloaded package was checked against the published `SHA256SUMS.txt`.
The superseded `ps4-1.8.8-preview.1` remains available for rollback
(`4633042c580424637cd426493368b208e1847448ee2535450f0de335c1c82d64`).

## 1.8.7 — complete catalog & universal playback

Baseline `ps4-1.8.6-preview.1` (`6d69565`). Adds demand-driven **View all** for
every shared Home category (per-library cursors, 24-title pages, dedupe, end
state, two in-flight requests; no total cap), a provider-neutral **All sources**
grid from Discover, Search merged results that include unique titles with every
server queued three at a time and 60 results each, and one Details source list
(native copies + add-on streams) with four actions. Central `access_policy` adds
Stremio access, age limits with fail-closed unknown ratings, unrated choice and
per-library allowlists, all behind the parent PIN and enforced in Home, View all,
Discover, Library, Search, collections, Details, provider pages, playback and
screensaver artwork. Provider items carry the library that served them, series
episodes inherit their series' library, and a restricted profile fails closed
when a shared query cannot prove provenance. Screensaver takes artwork from every
permitted provider, has Preview, and "While paused" now works. **Open:** a
dedicated Stremio hub; provider search caps each service at 60 results; a native
item's own details page still uses the shared playback path but not the shared
resolver; provider artwork loaded visibly in the saver during the harness run;
paused activation and library-row edits not exercised. 152 tests pass. NoTorrent
playback still unresolved.

## 1.8.6 — focus, all libraries, cinematic screensaver

Baseline: `ps4-1.8.5-preview.1` (`2cdec06`). **P0:** Details' five action
highlights all animate (the easing loop covered two); the hint names the focused
action. **P1 partial:** Home walks up to four browsable libraries per server in
12-title pages and updates progressively; merged categories and the 1.8.5 tile
motion remain. Not done: dedicated Stremio hub and a single universal source list
(Servers + All Sources remain). **P3:** Settings → Display & Screensaver with
Poster Drift, Cinema, Minimal, Shuffle, dimming, black and disabled; 5/10/15/30
minute timeout, brightness, speed, clock and paused activation, persisted in
`screensaver.json`; cached posters only, silent, never over the player, wake
consumes the press and preserves focus. Demonstrated in the desktop harness
(Poster Drift, clock, wake without action). **Open:** full library/age-rating/
unrated policy with PIN-protected edits; dedicated Stremio hub; universal source
list; NoTorrent playback. 145 tests pass. NoTorrent naming fix is not a playback
fix.

## 1.8.5 — Home belongs to Prism

Baseline: `ps4-1.8.4-preview.1` (`6fefd41`). Removed the additive "From your
services" shelf and the Stremio-only Continue row. Home is now six Prism
categories (Continue watching, Watch later, Favorites, Recently added, Movies,
Shows) built by interleaving every eligible source and grouping confident
matches; provider catalog rows keep their place afterwards. Inclusion is the
profile access policy, not a second opt-in: enabled+permitted services are asked,
blocked ones never are. Fetching is bounded (resume + one views + one 24-item page
per connection, generation-guarded). Category cards keep their sources and use
the shared details/picker and 1.8.4 playback routing. Focused tiles lift 6 px and
scale 1.055. **Verified:** 143 unit tests, and desktop Home with Stremio + two
mocks showing merged "2 sources" cards across categories at 60 fps.
**Open:** dedicated Stremio hub beside service shortcuts, unified Discover and
server pagination, provider-native collection sync, library allowlists/age
ratings/unrated handling/PIN-protected policy changes, and hardware/real-server
verification. NoTorrent playback is still unresolved.

## 1.8.4 — playback routing, bidirectional resolution, collections

Baseline: `ps4-1.8.3-preview.1` (`43b5346`). **P0 fixed:** `provider_play::open`
owned its lifetime guard only for the duration of the call, so every async
PlaybackInfo answer saw an expired guard and pushed nothing; the entry point now
keeps a reference until the answer, still cancels with the caller's guard,
re-checks connection + profile permission after the answer, prefers DirectPlay,
and the picker allows one request at a time. **Decoded native playback was
demonstrated** through Search → Best matches → picker → server → player (H.264
480×270 fixture, screenshot `docs/screenshots/native-playback-184.png`).
**Resolution is bidirectional:** a provider details page can open the same title
through Stremio sources when it has an IMDb id. **Candidates** (exact title/kind,
unknown year) are asked for, never merged, and **confirmed mappings** persist per
profile in `confirmed_matches.json` so a removed add-on's custom id still finds
its server copy. **Collections:** per-profile Watch later/Favorites for any
provider, saved from Details (5th/6th action) or a provider page (L1/R1), shown
in Library. **NoTorrent:** an add-on name no longer counts as a torrent verdict.
143 unit tests pass. **Not verified:** PS4, real Jellyfin, real add-ons, the
owner's real legacy id, and unified Discover (not built). Remaining P3: unified
Discover and provider-native collection sync; P5: season selection and
content-level restrictions.

## 1.8.3 — provider-neutral Play Best

Baseline: `ps4-1.8.2-preview.1` (`4f14c84`). Play Best no longer starts with
Stremio and falls back to servers only when nothing is credible. It now prefers
a confidently matched native source **with a saved position** over an add-on
stream that is not Recommended (Best Match), keeps a Recommended add-on stream
first, and still asks through the Servers action when several servers hold the
title or the only match is title/year. Unknown/stuttering streams were and are
offered, never auto-launched. **Verified:** 138 unit tests, live Jellyfin mocks,
and the 1.8.2 UI pass for Search Best matches, the 3-source picker, Library
Continue and the Servers action. **Not verified:** the decoded native Play Best
picture, PS4, real server, real add-on ranking. Unified Discover and Watch
Later/Favourites collections remain explicitly unshipped.

## 1.8.2 — one media ecosystem

Baseline: `ps4-1.8.1-preview.1` (`a16e5e8`). 1.8.2 makes the resolver shared and
provider-neutral, recovers legacy custom-ID entries from native servers, and
extends Search and Library beyond separated results.

**One resolver.** `src/core/media_resolver.*` answers "where can this play?" for
Home, Search, Library, Details, Continue Watching and Play Best: a shared
IMDb/TMDb id + media type (and series/season/episode for episodes) is confident;
one-sided ids never merge; without ids only an exact title, the same kind and a
known equal year counts and is marked *matched by title*, which never
auto-plays. Max six permitted connections, one lookup or one bounded
server-side search each, provider-neutral ranking (identified, then saved
position, then label).

**Legacy recovery.** A Stremio entry with a custom id is searched by title on
the permitted servers and accepted only by the strict rule above; its saved
position travels to a confident match, and the Stremio entry, favourites and
history are untouched. Title-only matches are offered as *Possible match* with
confirmation.

**Unification.** Search gains a **Best matches** row (filter: All sources) whose
cards carry Stremio plus every matching server behind the existing picker;
Library gains a **Continue** chip merging Stremio and permitted servers' resume
lists, source-aware (labels, artwork tokens, resume ticks). Per-profile access
is re-checked at chips, rows, picker and playback.

**Reliability.** `failure::http_status()` extracts a numeric status; diagnostics
now keep up to 40 sanitized per-attempt lines (sanitized source label + stage +
HTTP status + transport code, never URLs/tokens/payloads), recorded for stream
and playback-negotiation failures. NoTorrent remains a source name, not a
diagnosis.

**About & Credits.** Settings → About & Credits shows version/package/build,
maintainer kidseib, original upstream developer Navinas3460, contributors,
GPL-3.0 with original notices, dependency/licence acknowledgements, GitHub, the
diagnostics location and this run's failure counts.

**Verified here:** 138 unit tests, 0 failed; `jellyfin_live` PASS against one and
two mock servers; real controller input through the headless harness typed
"dune", showed Search **Best matches** with 3 sources, opened the 3-source
picker, merged Library **Continue** across Stremio and both servers, and
rendered About & Credits. Playback negotiation reached PlaybackInfo
successfully, but the decoded player frame was not confirmed (the headless run
returned to the picker). **Not verified:** PS4, real Jellyfin server, real
custom-ID legacy recovery, real-catalog matching quality. Published as
`prism-ps4-1.8.2.pkg` (40,042,496 bytes, SHA256
`e95f0927c1928ad57d6a44a63f5565dbb3fb8d837ea13fb5470cf7f9aeb3d776`) from
`4f14c84`; the downloaded asset was checked against `SHA256SUMS.txt`.

## 1.8.1 — universal search, complete unification, Watch Later recovery

Baseline: `ps4-1.8.0-preview.1` (`065ca61`). 1.8.1 closes the three gaps the
owner reported: global Search never asked the Jellyfin servers, Unified Home
only merged media servers, and old Stremio library entries whose add-on streams
died could not fall back to a server that already had the title.

**Provider-neutral foundation.** `src/core/unified.*` now models one
`unified::Item` for Stremio and for each connection, with `Kind`, stable
identity, `CardSource`s and conservative `group()` matching (IMDb/TMDb id on
both sides + media type + episode identity; without ids only exact title, year
and type; one-sided or conflicting ids never merge). `src/ui/provider_play.*`
gained `open()`, the single router Stremio vs Jellyfin cards use, and
`src/ui/source_picker.*` lists a merged card's sources. Jellyfin requests now ask
for `ProviderIds`/`SeriesProviderIds` and expose `search_path`,
`provider_lookup_path`, async `search()` and `find_by_imdb()`.

**Search.** The Search tab adds source chips (All sources / Stremio / each
permitted server), server-side `SearchTerm` queries (20 per server, at most six
servers), one row per answering server, and a request generation so a stale
answer is discarded. Disabled or blocked servers are neither listed nor asked.
Independent of Unified Home.

**Unification.** **From your services** merges Stremio's Continue watching with
the included connections when the new per-profile **Include Stremio in Unified
Home** switch is on (default off). Sources are interleaved before grouping, a
merged card keeps every source with its label, and Cross/Triangle open the
source picker rather than guessing.

**Watch Later recovery.** Details asks the permitted servers for the IMDb id of
the opened title (movies directly; series via a series lookup plus the same
season and episode). One match plays directly and becomes Play Best's fallback;
several matches surface a **Servers** action and Play Best asks instead of
picking. The Stremio library entry, favourites and progress are untouched.

**Verified here:** 133 unit tests, 0 failed; `jellyfin_live` PASS (0 failures)
against two mock servers, including search, IMDb lookup and an unknown id
matching nothing; headless renders of the merged row and the search chips.
**Not verified:** a PS4, a real Jellyfin server, real-catalog matching quality,
a two-server picker, HLS/transcoding. Published as `prism-ps4-1.8.1.pkg`
(39,976,960 bytes, SHA256
`70fcc9c01d171380a198a1e993e35e86262e5cdbaf7915f5ba0e93eb597eb405`) from
`075c725`; the downloaded asset was checked against `SHA256SUMS.txt`.

## 1.8.0 — selective unification, a real PIN KDF, truthful failures

Baseline: `ps4-1.7.0-preview.1` (`ad40394`). 1.8.0 is the first preview of the
1.8 line; **no physical result exists for it** and none is claimed.

**Selective unification (opt-in).** Settings → This profile has a **Unified
Home** master switch (default off) and an **Include … in Unified Home** row per
connected service, both stored per Stremio profile (`profile-controls.json`
version 2). With it on, Home starts with **From your services**: the Continue
Watching of exactly the included connections, interleaved as each answers. Each
card carries its service name and token, plays on that server through the shared
`src/ui/provider_play.*` helper, and reports progress there. A disabled, blocked
or un-ticked service gets no request; OFF removes the row and sends nothing. The
1.7 `unified` flag and the connection store's `include_unified` are migration
inputs only and never opt anyone in. Scope: media servers only — Stremio's own
Continue watching is not merged (no provider-neutral route for its cards).

**Parent PIN.** `pbkdf2-sha256$60000$<salt>$<hash>` with a random salt replaces
the 1.7 FNV fingerprint; wrong guesses are throttled (5 free, then 30 s growing
to 5 min, persisted). A 1.7 record unlocks once and is upgraded on success, so
nobody is locked out. Self-contained SHA-256/HMAC/PBKDF2 in `src/core/sha256.*`,
checked against FIPS/RFC vectors. Still a local household control, not
filesystem tamper-proofing.

**Failures.** 404 and `0x80951D78` alone no longer mean "torrent missing"; that
label now requires the message to name a missing torrent, and a bare 404 reads
"resource missing" with an explicit does-not-prove sentence. Diagnostics counts
follow the same rule.

**Jellyfin playback.** DirectPlay preferred, DirectStream (server remux) labelled
and played, transcode-only (HLS) refused with an honest sentence instead of being
fed to the byte reader. Progress reports carry the real method. Transcoding is
still not implemented.

**Verified here:** 127 unit tests, 0 failed; `jellyfin_live` PASS (0 failures)
against two mock servers; headless renders of the unified row (two mocks, labels
and progress), a provider card playing through the real player, and the same
Home with the switch off (no unified row). **Not verified:** a PS4, a real
Jellyfin server, HLS/transcode behaviour, Stremio aggregation, and the PIN
upgrade on a console. Published as `prism-ps4-1.8.0.pkg` from `065ca61`, SHA256
`c1f40745968b88d27176c763bde6c0274af58216ce9b3afea071717beea93aec`; the
downloaded asset was checked against `SHA256SUMS.txt` by hand.

## 1.6.1 — Jellyfin sessions, independent data, the new keyboard

Baseline: `ps4-1.6.0-preview.1` (source `157175a`). The owner's report: servers
could be added, but opening their libraries answered "The server rejected this
sign-in" with correct credentials, while the server still showed a new device
login (Prism on PlayStation 4).

**P0 root cause — the token header, not the password.** Sign-in really
succeeded: Jellyfin created a session and the device appeared in its dashboard.
Prism then sent that session token in `X-Emby-Token`, which Jellyfin 10.11 moved
behind the server's *legacy authorization* switch and Jellyfin 12 leaves off, so
every later request was anonymous and answered 401. `jellyfin::login` uses the
standard `Authorization: MediaBrowser ...` scheme, which is why signing in
worked and nothing after it did. The mock now refuses `X-Emby-Token` exactly as
Jellyfin 12 does; the live test asserts that refusal, so this cannot regress
silently.

**Fix and recovery.** Every authenticated request (user lists, libraries,
items, artwork, playback info, progress reports, the byte stream) now sends
`Authorization: MediaBrowser Client="Prism", Device="PlayStation 4",
DeviceId="…", Version="…", Token="…"`. The token stays in the header, never in a
URL; a redirect to a different origin still drops it. A 401 on an authenticated
request is reported as a refused *session* ("the server no longer accepts this
session"), not as a wrong password, and the provider page offers **Sign in
again** (Triangle), which reuses the stored connection id, address and device id,
so the same device is renewed instead of adding another. **Test connection**
(Options, Connected services) calls `GET /Users/Me` and separates an accepted
session, a refused token, a forbidden account and an unreachable server. Failures
log one sanitized line (method, path without query, status); no token, header or
body is logged. TLS verification is unchanged and cannot be turned off.

**P1 — independent data.** `platform::data_dir()` is `/data/prism_ps4/` on PS4
(`$XDG_DATA_HOME/prism_ps4` on desktop), and `src/core/data_migration.cpp` runs
once from `main` after `platform::init`. It copies only user state: Stremio
session, remembered profile, `profile-prefs.json`, `connections.json`,
`smart-playback.json`, `stream-history.json`, `ui_scale.txt`, `player.cfg`. Each
file is copied to a temp name, read back and compared, then renamed; a file that
already exists in the new folder is never overwritten, so newer Prism data wins.
`migration.json` is written last and records names/sizes only. The old folder is
only read — never renamed, truncated or deleted — so 1.6.0 and Catalog Stream
keep their data. Caches, diagnostics and logs are not copied. The PS4 log moved
to `/data/prism_ps4.log`, outside both data folders.

**P2 — keyboard.** `TextEntryScreen` was rebuilt as a TV keyboard: QWERTY with a
number row, real upper/lower case (Square toggles, labels and inserted text both
change), a symbols page with URL punctuation (`:` `/` `.` `-` `_` `@`), caret
editing (L1/R1 move, insert at the caret, Delete before it, Clear),
Done/Cancel/Symbols/Show-Hide keys, hold-to-repeat Circle backspace and
Options submit. Circle on an empty field does nothing, so Back can no longer
discard typed text; the on-screen Cancel key is the way out. Passwords are dots
unless revealed, and the callback still receives the real text. Mode and shift
changes keep the text and the caret. The server address, user name, password and
sign-in screens use this screen; the PIN pad is unchanged. Search moved onto it
in 1.6.2 (1.6.1 still had its own lowercase grid).

**Validation.** 105 unit tests, 0 failed (refused-session message, header construction, Test connection, migration: copy, no-overwrite, incomplete target,
marker, fresh install). 46 live checks over real HTTP against two mock servers
that enforce the current scheme: sign-in, libraries, items, details, episodes,
playback, a real MP4 range read, progress, two servers and per-server tokens, a
token from one server refused by the other, the legacy header refused, and a
cross-origin redirect that drops the credential header. The desktop app builds
and was driven headlessly to render the keyboard: QWERTY and uppercase layouts
fit at 1080p, typing produced `QE`, and two Circle presses deleted both
characters without leaving the screen. The PS4 package is built and validated
with `PkgTool.Core pkg_validate` by the release run.

**1.6.2 follow-up, from the audit of the 1.6.1 package.** Two gaps: Search still
had its own lowercase `a-z0-9` grid, and the migration whitelist missed the
three playback preferences (`subtitle_language.txt`, `audio_language.txt`,
`aspect_ratio.txt`). Search now opens `TextEntryScreen` through Cross or Options
and shows full-width results; the three files are copied; and the marker is
version-aware, so a 1.6.1 marker (version 1) is upgraded on first launch by
copying only the files missing from `/data/prism_ps4/`. The audit also led to a
live Test connection check (accepted session names the account, stale token
reads as a refused session), an F10 mapping for Options on desktop, and the
`normalize_base_url` no-op removal. Validation for 1.6.2: 106 unit tests and 52
live checks, 0 failed; headless runs proved Search's keyboard and results, the
UI showing "Signed in as owner.", and a migration dry-run with a version-1
marker that copied only the four missing files, wrote version 2, kept the newer
Prism file and left the old folder byte-identical. The package is
`prism-ps4-1.6.2.pkg`, SHA256 `a6df7f37…ce81`, run 47183839573. Still not on a
console or a real server.

**1.6.3 patch, from the second audit.** The PS4 backend created
`/data/prism_ps4` `0777` and wrote files with the default mode (usually `0644`),
while desktop used `0700`; the folder holds the Stremio auth key and the
Jellyfin tokens. 1.6.3 creates and chmods the folder `0700`, writes each file
`0600`, and at startup tightens every regular file already there, including
files 1.6.1/1.6.2 wrote; desktop runs the same pass. Whether the console's
`/data` mount enforces POSIX bits is not hardware-verified. Search's Options no
longer doubles as Cross on the results grid (only Cross opens a result), and
its keyboard callback now holds a weak lifetime token. Validation: 106 unit and
52 live checks, 0 failed; a migration dry-run with a version-1 marker and a
valid pre-existing `connections.json` (mode `0644`) copied the four missing
files, left that file byte-identical, wrote marker 2, left the legacy folder
identical, and ended with the folder `0700` and every file `0600`. The package
is `prism-ps4-1.6.3.pkg`, SHA256 `6dd1161e…b9e2f`, run 47187396903. Still not on
a console or a real server.

**Not verified.** A real Jellyfin server (the owner's is the first), a real PS4
(install over 1.6.0, the keyboard feel, migration on the console's `/data`), and
media playback on hardware. APP_VER stays `01.06`, the same as 1.6.0: the
package is reinstalled over the same title. If the Package Installer refuses a
same-version reinstall, remove 1.6.0 first; the data folders are not part of the
package. `X-Emby-Token` is no longer used at all, so a server with legacy
authorization enabled or disabled both work. Direct play only; no Plex/Emby work
starts until Jellyfin is reliable on hardware.

### Hardware checklist for 1.6.1/1.6.2/1.6.3

1. Install 1.6.3 over 1.6.0/1.6.1/1.6.2 (or after removing them) and launch. The
   Settings header reads `1.6.3`; the account, profiles and connected servers are still
   there without signing in again; `/data/prism_ps4/` exists and
   `/data/catalog_stream_ps4/` is unchanged.
2. Connected services → the saved server → **Options (Test connection)**: it
   must say the session is accepted rather than "rejected".
3. Open that server's library: it lists libraries instead of the sign-in error.
   Play a direct-play title; progress appears on the correct server.
4. Force a stale session (change the password or revoke the device in Jellyfin),
   reopen the library, and confirm the message says the session was refused and
   Triangle offers Sign in again; signing in restores browsing without adding a
   duplicate device.
5. Add a second server and confirm each token still only works on its own
   server.
6. Keyboard on the address field: Shift gives capitals, Circle deletes and
   repeats when held, Triangle inserts a space, L1/R1 move the caret, Symbols
   reaches `:` `/` `@`, Options submits, Cancel leaves. Circle never closes the
   keyboard.
7. Password field: dots by default, Show reveals, and sign-in accepts the typed
   password.
8. Search: Cross opens the same QWERTY keyboard; type `QE` (Shift gives
   capitals), press Options, and the results appear. Type a title with `-` or
   `:` to confirm symbols reach the field. Profile PIN entry keeps its keypad.
9. Circle outside a text field still navigates back; Circle on an empty
   keyboard field does nothing.
10. Playback preferences: after playing, the chosen subtitle/audio language and
   aspect survive a restart (1.6.2 carries the old files over on first launch).

## 1.5.0 — native Jellyfin and the Back fix

Accepted baseline: the owner reports 1.4.0 works on GoldHEN 14.02 ("nice
working well") and authorised 1.5.0. The one defect named was Circle/B doing
nothing from Home content and the main Settings list.

**Back navigation (P0, done).** Every screen now resolves Back through one
policy (`src/ui/nav_policy.h`): the rail is inert, a transient layer (filter
menu, keyboard text) is dismissed first, a pushed screen pops one level, and
otherwise focus moves into the rail. Home, Discover, Search, Library, Settings
and each provider page use it. Home snapshots the selected title on the way in,
so the backdrop, hero and scroll stay exactly as they were and accepting the
current page returns to the same card. Tests: `tests/test_nav_policy.cpp`;
rendered proof: `docs/screenshots/back-home-rail.png` (rail expanded, artwork
and hero intact) and `back-settings-rail.png`. Console retest pending.

**Provider foundation (done).**
- `src/providers/connection_store.*`: a versioned `connections.json` in the data
  folder, written atomically (temp + rename), with stable ids, per-connection
  device ids, enable / rail / unified flags and order. A corrupt file is kept as
  `.bad` rather than overwritten. The token is a separate field, sent only as a
  header; it is not encrypted at rest. From 1.6.0 the old CSTV title and the new
  PRSM title both read `/data/catalog_stream_ps4/`, so that unencrypted file is
  shared between the two installed apps.
- `src/providers/jellyfin.*`: native client over the existing HTTP layer —
  `AuthenticateByName`, libraries (`/Users/{id}/Views`), paged items, episodes,
  `PlaybackInfo` (direct source preferred, server path made absolute), and
  `/Sessions/Playing` start/progress/stop reports. Readable errors for DNS,
  timeout, certificate, 401/403/404/5xx. Artwork, API calls and the video stream
  all use `X-Emby-Token`; no token in any URL.

**Native Jellyfin in the UI (first vertical slice, done).**
- Settings → **Connected services**: list connections, enable or disable a
  connection (left/right), show or hide its rail shortcut (Square), remove it
  with a second confirmation (Triangle), and **Add Jellyfin server** — address
  (normalised and validated), user name, password, then the server's own
  sign-in. Cross opens that server's page.
- The rail is one ordered list: Home, Discover, Search, Library, then the
  **CONNECTED** services, **Add service**, **Settings**, and the profile card.
  It scrolls when there are many servers; a service removed elsewhere cannot
  leave the focus past the end. Two servers with the same friendly name gain
  their port so the shortcuts stay distinct.
- The provider page lists that account's libraries (L1/R1 or Square) and a
  paged grid of movies/series. Cross opens a **details screen** with the wide
  artwork, synopsis, year/runtime, resume bar and one action: **Play/Resume**
  for a movie, **Episodes** for a show. Playback negotiates a direct source and
  opens the existing Prism player with the connection's token header; Back from
  details returns to the same card.
- **Add service** is reachable from the rail itself, not only from Settings.
- Playback reports `start` / `progress` / `stop` to the Jellyfin connection that
  was played, never to Stremio; Stremio progress is untouched for provider
  streams.
- **No Stremio account needed:** the sign-in screen has *Connect a media
  server*; it opens Connected services, and Cross on a saved connection opens
  the provider page full width with no rail (Back pops to the list). Verified
  by render with no session (`docs/screenshots/jellyfin-only-login.png`,
  `jellyfin-only-browse.png`). This is a server-only path, not the full local
  profile system (that remains Milestone C).

**Verified in this checkpoint**
- `96 tests, 0 failed checks` (21 new provider/storage/URL/artwork tests + 5
  Back-policy).
- `build/jellyfin_live` over real HTTP: 29 checks against one
  `tools/mock_jellyfin.py`, 44 against two instances — sign-in, rejection,
  libraries, items, detail metadata (synopsis and wide-artwork tag), progress
  mapping, episodes, playback URL, unauthorised refusal, a real MP4 stream
  through the byte reader (Range/206, `ftyp`), two independent servers
  (distinct tokens, a token refused by the other server, stable ids when both
  share a name, removing one leaving the other intact), and a cross-origin
  redirect that keeps ordinary headers but drops `X-Emby-Token`. Wired into
  the desktop CI job.
- Playback proved through the real UI, not just the client: the mock served
  `tools/fixtures/jellyfin-test.mp4` with Range, the player logged
  `range: 5790 bytes (HTTP 206)`, `ffmpeg: opened … video h264 480x270, audio aac`,
  `player: state 5`, and the captured frame is
  `docs/screenshots/jellyfin-playback.png` (the 3-second clip then ended and
  the player popped back to the provider page by itself).
- Rendered from the real UI against the mock server: provider grid and rail
  (`jellyfin-library.png`, `jellyfin-rail.png`, `jellyfin-rail-scroll.png` with
  eight servers), connected services, Add service and the on-screen keyboard
  (`jellyfin-services.png`, `jellyfin-add-service.png`, `jellyfin-keyboard.png`),
  details (`jellyfin-details.png`).
- After the audits: Search's rail is no longer a dead end (Right returns to
  results, or the keyboard when there are none), Settings' version line moved
  to the header and its list draws a bounded five-row window at larger UI
  scales (the window bounds are always valid; the earlier `clamp` could invert
  them on the console's libc++), a library switch
  clears the previous posters, returning from the player refreshes resume
  positions, a server address with a `#fragment` is refused, and Home's rail
  return prefers the exact title id over a row number.
- Second audit pass fixed the real-server failures: returning from details or
  the player refreshes the whole loaded window (not page one), so a card on
  page 3 keeps its selection and scroll; artwork uses one well-formed query
  (`…&prism=<id>`) and a poster-without-backdrop falls back to the Primary
  route instead of a 404 Backdrop request; GET redirects are resolved by hand
  so a provider token is stripped on a cross-origin hop (desktop follows,
  PS4 refuses the hop with a readable message), with a live test that records
  what the target actually received. Identical host+port connections are
  numbered beside the port (`8100 · #2 · …`) so the number survives truncation,
  with four such accounts rendered in `docs/screenshots/jellyfin-four-servers.png`;
  Settings at 130% is `docs/screenshots/settings-130.png`.
- After the first audit: returning from the rail lands on the row and card the
  rail was entered from (Home) and Right returns to the Settings list, proven
  by before/after renders; rail order survives a save/load cycle (new test);
  a failed provider open no longer sends `Stopped` at position 0, so it cannot
  erase a resume point.

**Not done / not verified in 1.5.0 so far**
- Nothing here has run on a PS4. The package builds and validates, but native
  Jellyfin has only been exercised on the desktop host and against the mock
  server, not a real server and not the console.
- Direct play only. Server transcoding / HLS is not routed through the byte
  reader; the client prefers a direct source and says so when none is offered.
- No provider search, favourites, unified views or local profiles without
  Stremio yet. Those are the next milestones (C/D), not shipped.
- Two servers are independent in storage, rail, pages and the live test, but
  two *real* servers on one console are still pending. Dragging/reordering the
  rail shortcuts and editing their labels are not implemented (order is the
  stored order; the mission's C "reorder" is not shipped).
- No provider search, unification toggle or per-account mapping yet; the
  `unified` flag is stored but no screen sets it.
- NoTorrent `404` / `0x80951D78` remains unresolved.

## Hardware checklist for the 1.6.0 preview

Not run anywhere yet; this is the owner's list on a real console. Each line is
something the desktop host cannot prove.

1. Install 1.6.0 **beside** 1.4.0, not over it: the home screen must keep the
   old Catalog Stream tile and add a separate Prism tile. In Settings the
   version line reads `01.06`, and the account, profiles, library, progress and
   connected Jellyfin servers are intact from the shared data folder.
2. Home: press Circle once with a card focused — the rail expands, the same
   card stays selected with its artwork; Cross returns to it; Circle again on
   the rail does nothing.
3. Settings: Circle from the list expands the rail; Cross on Settings returns
   to the list at the same item; the version line is in the header, not over
   the footer.
4. Settings → Connected services → Add Jellyfin server against a **real LAN
   server**: typed address is normalised, sign-in succeeds, and the server
   appears above Settings.
5. Add a second server with the same name; both shortcuts are visible and
   distinct, and each opens its own libraries.
6. Open a movie: details shows artwork and synopsis; Play starts; the PS4
   shows video and audio; Back stops and returns to details; reopen and Resume
   starts near the saved position.
7. Open a show: Episodes lists seasons/episodes with resume bars; play one and
   confirm the server's dashboard records progress only for that server.
8. Return to the provider grid after playback: the resume bar has refreshed.
9. With a long rail (several servers), Down reaches Add service and Settings
   without running under the profile card.
10. No Stremio session: *Connect a media server* still opens the server list,
    and a saved server browses full width with Circle back to the list.

## 1.4.0 — the Prism rebrand

**The owner's console report for 1.3.0** (source `6217ae3`, package
`ps4-1.3.0-preview.1`, FW 14.02 + GoldHEN, installed as an update):

- **Passed:** real profiles and the startup picker, profile switching, catalog
  visibility/order/names, focused artwork and metadata, scrolling, catalog
  browsing, general playback, restart.
- **Partial:** rail navigation, TV details layout, couch readability, Smart
  Stream Selection.
- **Not tested:** PIN-protected profiles, Kids restrictions, inactivity
  re-locking.

**What 1.4.0 changes.** Identity: `VERSION` 1.4.0, package
`prism-ps4-1.4.0.pkg`, SFO title `Prism - Unofficial Stremio Client`, a new
PS4 icon and an in-app mark/wordmark/splash (`src/ui/prism.*`), and a Prism
palette in `src/ui/theme.h`. Title ID, Content ID and the data folder are
unchanged, so it installs over Catalog Stream and keeps every account,
profile, catalog and progress record. Product: the focused title's backdrop is
now the full-screen environment behind rail, hero and rows; the rail is a scrim
rather than a panel; the hero is laid out upward from the panel bottom so the
progress row cannot collide with the first catalog row; details gained a
prominent Play Best beside All Sources with ranked, labelled sources; Home's
Triangle opens a title and starts its best source. The version policy is
enforced by `tools/check_version.py` (wired into `build.sh` and the workflow)
and recorded in `docs/releases/package-history.txt`.

**Verified while building it** (desktop host, not a console):

- `build.sh desktop --dev` compiles; `68 tests, 0 failed checks`.
- PS4 package built with the local OpenOrbis toolchain and
  `PkgTool.Core pkg_validate`: all checks `[OK]`; 39,452,672 bytes.
- Real renders at 1920×1080, 1280×720 and 130% UI scale, inspected: the
  checked-in `docs/screenshots/` set is from this source.
- Layout defects found and fixed from those renders: the hero progress bar
  printed over the first row title (rows scrolled up into the panel), a fading
  hero title left ghost text (PS4 text ignores fill alpha), the collapsed
  header band was translucent over rows, Discover's and Library's last poster
  column ran past the right edge, Search clipped its third card at the screen
  edge, every ranked source read "Best Match", and the details episode line sat
  under the first source row.

**Superseded by the owner's physical report (December 3, 2026).** 1.4.0 was
installed and used on a PS4 with GoldHEN 14.02: "the prism 1.4.0 is nice
working well". That is acceptance of general behaviour, not a new exhaustive
per-feature matrix; PIN and Kids enforcement were still not explicitly
retested, and the one defect named was Back not focusing the rail (fixed in
1.5.0, console retest pending). The earlier paragraph above describes what the
1.4.0 renders had not yet proven on hardware at the time it was written.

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
  greps `param.sfo` for Prism's own `PRSM00001` and
  `IV0000-PRSM00001_00-PRISMPS4CLIENT01` (and fails if Catalog Stream's
  `CSTV12642` is present), writes `SHA256SUMS.txt`, and uploads both as the
  `stremio-ps4-<version>` artifact (90 days);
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

- **NoTorrent 404 / `0x80951D78`.** Untouched since Preview 3; needs a console
  trace or a diagnostics export, not a guess.
- **Compatibility labels.** The ranked list now labels only the best candidate
  "Best Match" (everything else compatible reads "Compatible"), but the
  underlying `smart::Rating` claims still need a console audit against real
  providers before release notes describe filtering as reliable.
- **Season selector.** Details lists every episode with its season in the
  label; a long series needs a season picker above the list.
- **Two chip groups.** Library shows type chips and sort chips in the same
  style, so two pills look selected at once; one group should read as a
  secondary control.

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
error, and export `/data/prism_ps4/diagnostics.txt` (1.6.1 and later; older
builds wrote it under `/data/catalog_stream_ps4/`). Native Kids
profile restrictions and inactivity re-locking are unverified.

For the next playback checkpoint, compare the same NoTorrent title/source
between Preview 2 and Preview 3, then repeat on a known-good source. A 200
response to a nonzero seek indicates a provider that ignores ranges; a 403 or
429 is authorization or rate limiting. Keep Preview 1 as the last explicitly
tested rollback package.
