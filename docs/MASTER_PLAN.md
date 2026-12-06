# Prism PS4 — Master Engineering Plan

**Definitive long-term engineering document — Alpha 1.2.x through Stable 1.0.0**

| | |
|---|---|
| **Project** | Prism — native Stremio + Jellyfin media centre for jailbroken PS4 |
| **Repository** | `kidseib/Stremio-PS4-ERROR` (GPL-3.0) |
| **Document status** | Adopted 2026-12-06. Repository facts are reconciled against Alpha 1.2.4; implementation status is tracked in `MISSION_STATE.md` and `BUG_LEDGER.md`. |
| **Supersedes** | *Prism PS4 — Master Engineering Plan & Handoff (Alpha 1.2.4 → Beta)*, v1 |
| **Audience** | Any future developer, employee or autonomous agent, with **no access to prior conversations** |
| **Date** | 2026-12-06 |

This document is self-contained. It carries the research, the corrected facts, the product definition, the milestone roadmap, the acceptance gates, the testing protocol, the licence rules and the agent protocol. Where an earlier instruction conflicted with another, §16 records the ruling.

---

## 0. How to read this document

| You are | Read | Then |
|---|---|---|
| Autonomous agent | §1, §9, §12, §17.1 | Claim the mission, reconcile remote HEAD, execute the current milestone |
| New developer | §2, §3, §5, §6 | Then the repo's `HANDOFF.md`, `docs/ARCHITECTURE.md`, `BUILDING.md` |
| Architect / reviewer | §7, §8, §10, §11 | Review diffs against the contract, not against taste |
| Owner | §2, §10, §14, §16 | Approve beta/stable gates and owner-only actions |

**One rule dominates every other rule in this document:** a claim may only be stated at the level at which it was verified. Everything else is a lie with good intentions.

---

## 1. Claim status and evidence model

Two independent axes. Use both on every claim, in commit messages, release notes, `BUG_LEDGER.md` and `MISSION_STATE.md`.

### 1.1 Claim status — where the statement comes from

| Tag | Meaning | Example |
|---|---|---|
| **F** | **Verified repository fact.** Read from the pushed repository, a release asset page or a GitHub API response. Includes a commit or file reference. | "`main` is the only development branch" |
| **O** | **Owner-reported result.** The owner states it happened on their console. Trusted, but no diagnostic artefact is attached. | "1.8.17 played successfully on the console" |
| **P** | **Proposed architecture or plan.** A decision in this document, not implemented. | "Play Best uses a weighted score" |
| **R** | **Unresolved research or assumption.** Must be tested before it can influence code or release notes. | "libmpv may reduce 1080p stalls" |

### 1.2 Verification level — how far it was proven

| Tag | Meaning | Can it close a defect? |
|---|---|---|
| **D** | Desktop build observed with the project's SDL2/FFmpeg stack | Yes, for desktop-only claims |
| **S** | Simulated: mock Jellyfin servers, HLS fixtures, synthetic add-ons | Only for contract claims |
| **C** | PS4 cross-compiled, `pkg_validate`d, packaged | Never for behaviour |
| **H** | PS4 hardware observed | Yes, for hardware claims |

A hardware claim made only from an **O** report is written **`O/H`** and must say "owner-reported, no diagnostics attached". An offsetting rule applies to bad news: absence of a hardware report is **R**, never "unverified but probably fine".

### 1.3 Release-note grammar

| Situation | Permitted wording | Forbidden wording |
|---|---|---|
| D-only fix | "Fixed on desktop; console confirmation pending" | "Fixed" |
| O/H report | "Owner reports playback on 1.8.17; no diagnostics attached" | "Verified on hardware" |
| H with artefacts | "Confirmed on PS4, diagnostics attached (run id, file)" | — |
| P feature | "Planned for 1.3.x" | "Supported" |
| R question | "Under investigation" | "Known issue" (unless reproduced) |

---

## 2. Product vision

Prism is a **native, controller-first media centre for the PS4** that treats Stremio add-ons and your own media servers as one library, without a PC, an account requirement, a subscription or a hosted service.

### 2.1 The ten product commitments

1. **One library, many services.** Stremio add-ons and Jellyfin (later Plex, Emby, YouTube) appear as one catalogue with one Play action. A Jellyfin-only console, a Stremio-only console, both, or neither must all open a usable app.
2. **Independent local profiles.** Prism owns profiles when there is no Stremio account: create, rename, delete, PIN-lock, per-profile policy, per-profile collections, history and Home rows. With Stremio, the account's roster is used and its profiles stay authoritative. *(Current state: one local profile only — R.)*
3. **Kids Mode.** A per-profile age policy that blocks services, libraries, age ratings and unrated titles; unknown ratings fail closed; PIN protects policy changes and locked profiles; a bounded certification cache keeps it usable offline. No content leaks across profiles.
4. **Universal collections.** Watch Later, Favorites, Library, Watched and hidden-progress lists are Prism-owned, per profile, survive provider sign-out, and **synchronise** with Stremio and Jellyfin where their APIs support it. Removal is a tombstone: a removed item never silently returns. Prism never deletes media on a server.
5. **Unified provider sources.** One resolver, one card, every eligible copy listed with a reason. Identity is proven by id first; ambiguous matches are shown as a choice, never merged silently.
6. **Optional separate service pages.** Each connected service keeps its own page and rail shortcut, with its own browse order and credentials. The unified view complements them; it never replaces or hides them.
7. **Exact Stremio Board preferences.** The account's Board order, hidden rows and custom names are applied exactly. A fresh Board answer replaces cached rows rather than merging into them, so one account can never inherit another's ordering.
8. **Cinematic UI.** The focused title's own backdrop fills the screen behind the rail; the hero carries rating, year, runtime, genres, synopsis and progress; seven posters per row; per-row focus memory; four themes, six screensavers, adjustable UI scale.
9. **Reliable controller-first playback.** D-pad geometry, Circle back semantics that never strand the user, L1/R1 tab and filter switching, Triangle as the universal collection action, and no screen that requires a keyboard.
10. **Honest failure.** Every failure names what happened and offers the next step. No infinite spinner, no silent quality drop, no black screen with a happy progress bar.

### 2.2 Non-negotiables

- **No mandatory hosting, no paid dependency, no subscription, no companion PC, no web rewrite.**
- **Preserve** title `PRSM00001`, content ID, PS4 install compatibility, `/data/prism_ps4/`, credentials, profiles and user data.
- **Never delete server media.**
- **Never weaken a test** to pass a gate.
- **Never claim hardware verification** without an **H** artefact.
- **GPL-3.0 compliance** on every import: attribution, notices, source availability.

### 2.3 Explicit non-goals

Torrent seeding, on-disk piece storage, 4K as a target, anti-cheat/DRM circumvention, a hosted proxy, a desktop rebuild, and any provider that requires a paid API key.

---

## 2.4 Owner-approved clarifications (2026-12-06)

These rulings override any conflicting text elsewhere in this document or in
older repository notes.

- Independent Prism profiles stay available whether Stremio is connected or
  not. Provider accounts and provider profiles are linked to Prism profiles;
  they do not control the whole application.
- Play Best weights in §8.3 are initial tuning values, not permanent
  architecture. They must be measurable and changeable without rewriting the
  selector.
- Compatibility, correct identity, availability and reliability take precedence
  over resume position and add-on recommendations.
- Discover must blend provider content, not merely show separate provider tiles.
- Kids Mode supports PIN-protected approved titles and explicitly trusted
  libraries without globally permitting unknown or mature content.
- Unsupported codecs must transcode, fall back to a compatible source, or fail
  clearly. Native decoding of every codec is not required.
- Existing documented hardware defects may remain pending in experimental
  alphas intended to address them, but no critical regression may be knowingly
  introduced.
- Hardware-dependent tasks stay pending while other actionable work continues.
- Temporary development branches are permitted; completed work consolidates
  into `main`.
- Preserve the four default Home collections: Continue Watching, Watch Later,
  Favorites and Recently Added. Hide empty defaults and preserve exact Stremio
  Board order, visibility and custom names.
- Verify uploaded release assets before promoting a release from draft where
  possible, then verify the public download.
- Ten testing cycles and ten meaningful engineering iterations are separate
  requirements. Both apply.
- Beta and stable require owner hardware acceptance.

## 3. Verified baseline

### 3.1 Repository facts (F)

| Item | Value |
|---|---|
| Licence | GPL-3.0 |
| Branches | `main` only; `develop` merged and retired 2026-12-05 |
| Commits | 188 at capture |
| Created | 2026-12-03 |
| Title ID | `PRSM00001` |
| Content ID | `IV0000-PRSM00001_00-PRISMPS4CLIENT01` |
| Internal PS4 version | APP_VER `01.09` |
| Current public alpha | 1.2.4, published 2026-12-06 00:55 |
| Package | `prism-ps4-alpha-1.2.4.pkg`, 41,680,896 bytes |
| SHA-256 | `1cd8c5a96d5f253e6ce94f235fc873ca4e7a93eaadf1761d73f39cc2fc7c7499` |
| Rollback packages | 1.2.2 (`aff84130…`), 1.8.4 (last accepted for playback) |
| Recorded test suite | 229 unit checks, 0 failed; `ctest` 2/2 |
| Layers | `src/core`, `src/providers`, `src/net`, `src/torrent`, `src/render`, `src/ui`, `src/video`, `src/platform` |
| Build | `./build.sh ps4` (pinned Docker), `./build.sh desktop` |
| Harness | `tools/mock_jellyfin.py` (18096/18097), HLS fixtures, `tools/check_version.py`, `tools/check_sources.py` |

### 3.2 Hardware evidence log (O / H)

This replaces the incorrect claim, carried by the previous plan, that no console testing happened after 1.8.5.

| Build | Console evidence | Status | Note |
|---|---|---|---|
| 1.8.4 | Owner accepted for playback | **O/H** | Documented rollback baseline |
| **1.8.17** | **Owner reports successful physical playback** | **O/H** | The last build with a positive owner playback result |
| **1.9.0** | **Physical user feedback received** | **O/H** | Feedback exists; it is not a formal test report |
| 1.9.1 / 1.9.2 previews | No hardware report recorded | R | Desktop evidence only |
| 1.2.0 – 1.2.4 alphas | No hardware report recorded | R | Public channel; packaged and desktop-tested |

**Owner console:** GoldHEN on **firmware 14.02**. This is the reference environment for all hardware acceptance. Any other firmware is a secondary environment and must be recorded separately.

**Consequence for planning:** the black-screen defect cannot be called "unresolved because nobody has a console". It is unresolved because no build since 1.8.17 has produced a diagnostics export from the titles that failed. The hardware exists; the artefact does not.

### 3.3 What the project already does well — protect it

- One resolver and provider-neutral Play Best with explainable labels.
- Prism-owned collections isolated per profile.
- Direct-play-first Jellyfin with multiple independent servers and progress reporting.
- Console-side torrent playback, memory-bounded, download-only.
- Deterministic packaging: pinned Docker build, `pkg_validate`, title/content-ID checks, fixture leak check, checksummed releases.
- A measurement-first habit (1.9.1 measured before changing anything) and a real test suite.

---

## 4. Known defects and documentation corrections

### 4.1 Corrections this revision makes to the previous plan

| # | Previous claim | Corrected fact | Status |
|---|---|---|---|
| C-1 | "No console testing since 1.8.5" | 1.8.17 was physically tested; 1.9.0 received physical feedback | **O** |
| C-2 | Reference firmware 11.02 | Reference firmware **14.02** | **O** |
| C-3 | Traditional staffing and a six-week calendar | Execution is milestone-based by autonomous agents | P |
| C-4 | Agents must stop before every tag/publish | Agents may publish validated **alpha** builds; beta/stable require owner acceptance | P |
| C-5 | An 8 MB package-growth cap on libmpv | No arbitrary cap; evaluate real memory, performance, reliability and size cost | P |
| C-6 | Add-on "Recommended" was the second-ranking signal | Advisory only; never dominant | P |
| C-7 | Native collection sync "not scheduled" | Collection synchronisation is a **product requirement** | P |
| C-8 | NoTorrent 404 as a priority item | Low priority unless a Prism-specific failure is reproduced | P |

### 4.2 Repository documentation still to reconcile (F)

| # | Issue | Evidence | Fix |
|---|---|---|---|
| D-1 | Two version lines (public `1.2.x`, feature `1.9.x`, APP_VER `01.09`) without a published map | README, HANDOFF, release tags | Publish `docs/VERSIONING.md` after revalidating packaging logic (§15.D) |
| D-2 | `MISSION_STATE.md` describes 1.2.3 as unstarted/unpublished | 1.2.3 published 2026-12-06 00:05 | Regenerate from the ledger at the end of every session |
| D-3 | ROADMAP says Jellyfin is direct-play only; ledger says HLS transcode shipped | `docs/ROADMAP.md` vs `BUG_LEDGER.md` PRISM-123-03 | One status, derived from code and tests |
| D-4 | Endurance evidence ambiguous (single-file vs looped ten-minute runs) | HANDOFF vs ROADMAP | Name the test, the file and the date |
| D-5 | Two "Current" rows in the HANDOFF package table | HANDOFF | One current, the rest rollback |
| D-6 | Hardware status understated | See §3.2 | Replace "unconfirmed since 1.8.5" with the evidence log |
| D-7 | Firmware recorded as 11.02 | Owner console is 14.02 | Correct every document |
| D-8 | NoTorrent 404 listed as a priority | No Prism reproduction recorded | Move to "reproduce first" |

**Documentation rule:** `HANDOFF.md` may not contain a status that is absent from `BUG_LEDGER.md` or `QA.md`. `MISSION_STATE.md` is generated, not hand-written.

---

## 5. Architecture as it stands (F + P)

### 5.1 Layers

| Layer | Responsibility | Must not |
|---|---|---|
| `src/core` | Stremio models, library, policy, identity resolver, collections | Know about a specific provider's wire format |
| `src/providers` | Native Jellyfin client, connection store, capabilities | Render, or own playback |
| `src/net` | HTTP, images, byte sources, TLS | Hold provider policy |
| `src/torrent` | Piece download in playback order, memory-bounded | Seed, or write pieces to disk |
| `src/render` | GL/Piglet drawing, textures, artwork cache | Decode video |
| `src/video` | Player backends, A/V clock, subtitle render | Know which provider produced the URL |
| `src/ui` | Screens, focus, themes, controller mapping | Talk to the network directly |
| `src/platform` | PS4/desktop differences | Leak platform calls upward |

Desktop and PS4 share everything above `src/platform`. A change that only compiles on one of them is a defect.

### 5.2 Provider contract

```text
providers::Connection   id, kind, baseUrl, account, token, enabled/rail/unified
providers::capabilities browse | play | progress | unified | search
media_resolver          Target in  ->  ranked Source list out
Card / CardSource       one card, every playable copy, each with a reason
provider_play           negotiation, codec policy, fallback, progress for one chosen source
collections             per-profile saved state keyed by the shared meta id
```

Plex, Emby and YouTube already exist as `providers::Kind` names and report zero capability until a client exists. A stored connection of an unimplemented kind is parsed but never routed — the same safe answer as a disabled service.

### 5.3 Playback backends today

| Backend | Presence | Strength | Limit |
|---|---|---|---|
| `FfmpegPlayer` (software) | Present, default | Broad codec support, PGS/DVD subtitles, `.m3u8` via libavformat with headers, full seek | CPU-heavy; single input |
| `sceAvPlayer` (hardware) | Present, optional | Low CPU | AAC/MP3/AC-3/E-AC-3, MP4/H.264 only, no HLS, no image subs |
| libmpv | **Not present** | — | — |

This is a fact, not a preference: **there is no libmpv backend in the repository to evaluate.** Any statement that Prism "uses libmpv" or "has a libmpv implementation" is false at the time of writing.

### 5.4 Version and packaging handling — revalidate before changing (R)

The previous plan recommended an APP_VER policy without reading the packaging logic. That was premature.

Before any version recommendation is accepted, inspect and document:

| File | Question to answer |
|---|---|
| `VERSION` | What consumes it, and is it the marketing or build version? |
| `tools/check_version.py` | Which rules does it enforce, and which does it only warn about? |
| `Makefile.ps4` | Where does APP_VER enter the SFO/param? |
| `build.sh` | Is the package name derived from `VERSION`, the tag, or both? |
| `sce_sys/param.json` | Which fields are version-bearing and which are identity-bearing? |
| CI workflows | What refuses an unshippable version, and at which step? |

Until that is written down, **no APP_VER change is permitted**, and the version map stays a proposal.

---

## 6. Comparative engineering

### 6.1 Repository matrix (F, verified 2026-12-06)

| Repository | Licence | Branch | Activity | What it is | What Prism should take |
|---|---|---|---|---|---|
| `dragonflylee/switchfin` | Apache-2.0 | `dev` | 767 commits; 0.9.6 latest (2026-11-21) | Jellyfin client: PC, PS4, PSVita, Switch; libmpv + borealis | The version archaeology below; PS4 shader and bitmap-subtitle fixes; build layout |
| `jw-notes/JellyFin-PS4` | GPL-3.0 **plus §7 attribution terms** | `main` | 12 commits | OpenOrbis client; MPV + FFmpeg + SDL2 + mbedTLS + dav1d + libass | PS4 dependency chain and build recipe; **additional attribution obligations** if reused |
| `LowganDev/PlayfinPS4` | GPL-3.0 | `main` | 87 commits; `tests/`, `fuzz/`, clang-tidy | Full Jellyfin client: multiple servers/users, Quick Connect, Live TV, trickplay, 0.5–2× speed | Auth/session model, DeviceProfile negotiation, HLS handling, test approach |
| `LowganDev/PlaytubePS4` | GPL-3.0 | `main` | 11 commits | YouTube client, SponsorBlock, libmpv engine, separate audio URL | Alpha 1.3 source: InnerTube data layer, format selection, two-input playback |
| `JVK3R/JoPlay` | **No licence declared; engine stated closed source** | `main` | 8 commits | Stremio add-on player, title `JOST00001` | **Reference only.** No code reuse, no audit possible |
| `Cpasjuste/pplay` | GPL-3.0 | `master` | 284 commits | MPV player, Switch + PS4, libcross2d, libsmb2 | PS4 MPV rendering integration; SMB patterns for 1.5.x |
| `buckethatboy3/pplay-Ps4-Media-Player` | GPL-3.0 (inherited, verify) | `master` | 284 commits, fork | Claimed reworked-UI fork; README still upstream's | Verify the actual diff before believing the description |
| `goph-R/OrbisMozi` | MIT | `main` | 23 commits | PS4 local + SMB player, FFmpeg + libsmb2 | Cleanest reuse candidate (MIT into GPL); local/SMB browsing for 1.5.x |
| `ps4-homebrew-dev/jtplay` | GPL-3.0 | `master` | 153 commits | Media player: files, UPnP/DLNA, SMB, plugin sources | Source abstraction and UPnP/DLNA for 1.5.x |
| `ducky-ux1/PStream` | GPL-3.0 | `main` | 8 commits | **PS5 (Prospero)** media app | Out of scope for PS4; cross-platform reference only |
| `Navinas3460/Stremio-PS4` | GPL-3.0 | `main` | 17 commits | Prism's ancestor | Diff against Prism to establish what was inherited |
| `kidseib/gamepad-media-center-aggregator` | Apache-2.0 (fork of `thcolin/GMCA`) | `torrent-engine` | 1,107 commits | C++17, borealis + mpv; Plex/Jellyfin/Emby/Stremio; PS4 torrent streaming | Highest-value comparator: mpv on PS4, torrent engine, multi-backend adapter |
| `kidseib/PlaytubePS4-kidsyoutube` | GPL-3.0 | `main` | 37 commits; title `PLTB00002` | Kids fork of Playtube with parent code | Kids-mode UX and fork-sync discipline (`docs/SYNCING.md`) |

**Not verified:** source-tree contents, build success, and runtime behaviour of any of these. Those are milestone research tasks, not assumptions.

### 6.2 Patterns: adopt, adapt, reject

| Pattern | Source | Verdict | Reason |
|---|---|---|---|
| Changelog-anchored archaeology (find commit → read diff → reproduce) | all | **Adopt** | Cheapest path to a proven fix |
| External store logic with a stable contract | Heroic (idea) | **Adopt** | Prism's provider contract already matches the shape |
| Playwright-style UI harness / Xvfb screenshots | Playfin, Heroic | **Adopt** | Prism already uses Xvfb; formalise it |
| Declarative installer/provider metadata | Lutris (idea) | **Adopt** | No arbitrary code in the trust path |
| Add-on review with compatibility bounds | Playnite (idea) | **Adopt** | Prism's capability gate is analogous |
| Full-trust in-process plugins | Playnite | **Reject** | Wrong security model for a console app |
| Arbitrary installer scripts | Lutris | **Reject** | Supply-chain liability |
| Closed-source reuse | JoPlay | **Reject** | No licence, no source |
| PS5 WebKit architecture | PStream | **Reject** | Different platform and runtime |

### 6.3 Switchfin archaeology (F from CHANGELOG; commits are the milestone task)

Each row names the documented fix. The milestone task is to locate the commit, read the diff, and decide applicability to Prism.

| Version | Fix | What to find | Prism area |
|---|---|---|---|
| 0.9.6 | image crash from revived callbacks of cancelled requests | cache callback lifetime | `src/net` artwork cache — Prism has an epoch guard; verify equivalence |
| 0.9.5 | **PS4 bitmap subtitle bluescreen** (#271) | PGS/DVD subtitle memory path | `src/video` image subtitles — **high-value black-screen candidate** |
| 0.9.4 | PS4 libmpv shader handling | shader/GL init on console | only if libmpv is adopted |
| 0.9.3 | seek precision `int64_t` → `double` | seek parameter type | Prism seek/resume arithmetic |
| 0.9.2 | favorites + connection errors | server add/validate flow | connection store, reconnection UX |
| 0.9.0 | multiple movie sources | source merge/select | multi-server source list, fallback |
| 0.8.3 | null `SeriesId` JSON parse | nullable-field parsing | JSON parsing of series/episode fields |
| 0.8.2 | **PS4 freeze after fast-forward** | seek + decode flush | seek/fast-forward freeze — **top candidate** |
| 0.7.7 | direct-play logic | negotiation order | compare with `choose_source` |
| 0.7.6 | PS4 AV1 direct playback | dav1d path | codec policy per backend |
| 0.7.5 | **PS4 5.1 slow motion**; image thread config | resample/clock; image threads | audio master clock + resampler — **top candidate** |
| 0.7.2 | audio/subtitle selection while transcoding | HLS track mapping | HLS transcode track selection |
| 0.6.0 | audio load failure with proxy | proxy + audio init | low relevance |

Also inspect Switchfin's `cmake/` PS4 toolchain, pinned FFmpeg/mpv versions, mbedTLS configuration and audio backend selection. Record versions next to Prism's `third_party/`.

### 6.4 Playfin and JellyFin-PS4 — what to extract

Both are GPL-3.0 PS4 Jellyfin clients and therefore the closest comparable code.

| Dimension | Extract | Prism concern |
|---|---|---|
| Authentication/session | token storage, refresh, Quick Connect, logout | tokens never in URLs, labels or logs |
| Multi-server/users | connection model, failure isolation | several servers, one bad token must not break the rest |
| DeviceProfile / PlaybackInfo | advertised profile, negotiation | Prism's HLS profile is new |
| Direct vs transcode | decision order and error surfacing | `choose_source` must be at least as strict |
| Secure HLS | playlist/variant/key handling, TLS | certificate validation and redirect policy |
| Track selection | mapping across direct and transcode | known bug class in both projects |
| Resume/progress | cadence, stop events, offline queue | report to the server that played |
| Episode order/autoplay | server order vs metadata order | Prism autoplay is now cross-provider |
| Favorites/watched | server-side semantics | collections are authoritative locally |
| Crash logging | fields captured, redaction | compare with Prism diagnostics |
| Controller | focus model, back semantics | Prism's rail is custom |
| UI harness | Xvfb, screenshot diff | formalise Prism's existing approach |

**Playfin's simultaneous-HTTPS crash:** find the fix commit and mechanism (pool exhaustion, TLS session reuse, blocking DNS, thread-per-connection). Then try to reproduce it in Prism with two servers and one shared connection pool **before** porting anything.

---

## 7. Playback strategy and evaluation programme

### 7.1 Position

- **FFmpeg software is the incumbent baseline.** It ships, it plays the broadest set, and it is the reference against which any candidate is measured.
- **libmpv is a candidate, not a conclusion.** Six comparators use it on PS4, which is strong evidence it *can* work — not evidence that it *should* replace anything here.
- **AvPlayer is an optional hardware path**, useful only where it demonstrably reduces CPU for MP4/H.264/AAC without losing features.
- **No outcome is predetermined.** The evaluation may conclude "adopt as optional", "adopt as primary", "keep as prototype", or "reject". All four are valid results if the measurements support them.

### 7.2 What is permitted

- A **prototype harness** outside the release path: build mpv, feed it the corpus, measure, discard.
- An **opt-in backend** behind a setting, never the default, while evidence is incomplete.
- **Justified dependencies** — a new library is allowed when the milestone needs it, its licence is compatible, its cost is measured, and it can be removed without rewriting the app.

### 7.3 What is not permitted

- Replacing the shipping playback path before the candidate has passed the corpus and at least one hardware run.
- Adding a dependency because a comparator has it.
- Judging a backend by a single file, a single codec, or a desktop run alone.

### 7.4 Corpus and metrics

**Corpus (12 fixtures, stored locally, hashed):** H.264 1080p/AAC/MP4 · H.264 1080p/AC-3 5.1/MKV · HEVC 1080p 10-bit/E-AC-3 · HEVC 1080p/DTS 5.1 · HEVC 1080p/TrueHD 7.1 · AV1 1080p/Opus · H.264 720p/AAC · H.264 1080p + PGS · H.264 1080p + ASS · HLS VOD fMP4 · HLS live · VFR 23.976 long-GOP.

| Metric | Method | Reported as |
|---|---|---|
| Cold open to first frame | timestamps around open and first presented frame | p50/p95 per backend |
| Stalls in 10 minutes | gaps > 250 ms in presented frames | count per item |
| Frame pacing | presented-interval p99 | ratio to nominal |
| A/V drift at 10 min | audio clock vs video PTS | ms |
| Memory | RSS every 5 s, peak and steady | MB, with the artwork cache included |
| Seek latency | 20 seeks, mixed directions and distances | p95, freeze count |
| Open/close ×50 | full teardown each time | crashes, RSS return |
| Track switching | 10 audio + 10 subtitle switches | failures, desync |
| CPU | mean and peak during playback | % of one core |
| Package and install cost | installer size, installed size, cold start after install | MB, seconds |
| Maintenance cost | build complexity, pinned versions, licence surface | written assessment |

### 7.5 Decision record

The evaluation ends with `docs/adr/0001-player-backend.md` containing the table above per candidate, an explicit trade-off paragraph (memory vs reliability vs package size vs maintenance), the decision, the conditions that would reverse it, and the hardware run that supports it. The decision is reviewed by the architect agent and accepted by the owner.

**A rejection with evidence is a successful outcome.** So is an adoption that costs 12 MB because it fixes a class of freezes. The document does not pre-approve either.

---

## 8. Provider unification contract

### 8.1 Identity: precedence, never guessing

| Priority | Signal | Result | Auto-merge |
|---|---|---|---|
| 1 | Exact provider id (`tt` + 7–10 digits, TMDB, TVDB) | `IDENTIFIED` | Yes, only if the returned item's id matches the request |
| 2 | Exact id mapped through a confirmed record | `IDENTIFIED` | Yes |
| 3 | Normalised title + type + year | `TITLE_YEAR` | **No** — suggest, require a choice |
| 4 | Title only | `TITLE_ONLY` | **No** |
| 5 | Conflicting ids, year mismatch > 1, type mismatch | `CONFLICT` | **No** — show both |

Hard rules: an id lookup returning a different id is rejected; an episode id is never sent as a movie id; specials (`S00`) never satisfy a regular episode; remakes are separated by year, and without a year they are `TITLE_ONLY`.

### 8.2 Source model

Every playable copy is a `CardSource`: provider, item id, route (`direct` | `remux` | `hls`), container, video codec/profile/bit depth, audio codecs and channels, subtitle formats, height, bitrate when known, availability, resume position, reliability history, and a **reason** string.

The card holds the union of all eligible copies, deduplicated by (provider, item id, route). An undecodable source is listed as `Unsupported` with the decoding reason unless a filter is explicitly on.

### 8.3 Play Best: filters first, then a weighted score

**Hard filters — any failure removes the candidate:**

1. Policy denies the title or service.
2. The active backend cannot decode the video or audio.
3. Known-dead swarm with confirmed zero availability.
4. Recent failure, unless it is the only surviving candidate (then it is offered with its failure reason).

**Score (0–100), computed from signals, then sorted:**

| Signal | Weight | Note |
|---|---|---|
| Saved position on this exact item | +35 | continuity beats novelty |
| Identified server copy vs swarm stream | +15 | when both are equally decodable |
| Route directness: direct / remux / HLS | +10 / +6 / +3 | fewer moving parts wins |
| Resolution fit (1080p / 720p / 2160p / 480p) | +12 / +8 / +4 / +2 | 4K is not the target; reliability is |
| Availability (healthy / unknown / poor) | +8 / 0 / −15 | unknown is neutral, never punished |
| Reliability history (clean / 1 recent failure / 2+) | +6 / −10 / −25 | failure memory must expire |
| Match confidence (`IDENTIFIED` / `TITLE_YEAR`) | +8 / +2 | guards wrong-content playback |
| **Add-on "Recommended" flag** | **+3** | **advisory only** |
| Deterministic tie-break | stable source id | same inputs, same answer |

**The add-on flag is advisory by construction.** It cannot:

- pass a hard filter,
- outrank a saved position,
- outrank an identified copy over an unidentified one,
- overcome a recent failure,
- or change the chosen source by more than a tie.

It is worth less than resolution fit and less than a single reliability step. This is a deliberate break from the previous behaviour, where the add-on's pick was effectively second in command.

**Explainability:** Play Best returns the reason string for the chosen source and for every rejected one. "Why this source" is a testable requirement, not a tooltip afterthought.

### 8.4 Fallback ladder

1. Same item, alternate route (direct → remux → HLS).
2. Same item, alternate server copy.
3. Alternate provider source at similar or lower quality.
4. Next ranked source.
5. Stop with a named error and show the source list.

No silent quality drop, no silent provider switch. Every step is logged with its reason and shown to the UI.

### 8.5 Collections and synchronisation (product requirement)

- Prism-owned: Watch Later, Favorites, Library, Watched, hidden-progress. Per profile, surviving sign-out.
- **Native synchronisation** to Stremio (library add/remove, progress) and Jellyfin (favorite, played, resume) where the API supports it.
- Conflict rule: a local removal writes a tombstone; a tombstone beats server presence; a server-side addition that is newer than the tombstone may be surfaced as "re-added by <service>" and requires a user action, never silent resurrection.
- Never delete server media. Never write progress to a server that did not play the item.
- A sync failure is visible and retryable; it never blocks local use.

### 8.6 Profiles and parental control

- Local profiles: create, rename, PIN, delete, per-profile policy, collections, history, Home rows. Stremio profiles remain authoritative when signed in.
- Kids Mode: service, library, age-rating and unrated-title policy, fail-closed; unknown ratings blocked; a bounded certification cache; PIN required to change policy or leave a locked profile.
- Policy changes invalidate cached screens by fingerprint, on every entry point.

### 8.7 The unification matrix

Every cell is an automated test on **S** before it is a manual check on **H**.

| Entry point | Stremio only | Jellyfin only | Both, same title | Both, conflicting id | Server removed | Policy blocked |
|---|---|---|---|---|---|---|
| Home row | ✓ | ✓ | one card | two cards | route gone | hidden |
| Discover | ✓ | entry tile | same card | no merge | n/a | blocked page |
| Search | ✓ | ✓ | deduped | both | route gone | filtered |
| Library | ✓ | ✓ | one entry | two | stays if meta id | hidden |
| Details | ✓ | ✓ | union | choice | live route | blocked |
| All sources | ✓ | ✓ | union | both labelled | live route | filtered |
| Autoplay next | ✓ | ✓ | best of both | no guess | fallback | stops, explains |
| Collection sync | ✓ | ✓ | once | once | tombstone respected | filtered |

---

## 9. Milestone roadmap

**Version lines are milestones, not deadlines.** A milestone advances only when its release criteria are met. A package that builds is not a milestone.

### M1 — Alpha 1.2.x · Reliability, security, unification, collections

**Required functionality**

1. Playback reliability: black-screen instrumentation and candidate fixes; decoder lifecycle; A/V clock and resampler; audio codec matrix (DTS, TrueHD, Opus, AC-3, AAC, 5.1 downmix); seek and fast-forward stability.
2. Secure HTTPS/HLS: certificate validation, redirect policy, auth headers, segment and variant failures handled with named errors.
3. Full Stremio/Jellyfin blending on every entry point, with the ambiguity policy in §8.1.
4. Collection management, including per-profile state, tombstones and native sync (§8.5).
5. Independent local profiles (create, rename, PIN, delete) and Kids Mode per profile.
6. Parental controls across services, libraries, ratings and unrated titles.
7. Comparative engineering: fork matrix, candidate register, `COMPARATIVE_ENGINEERING.md`.
8. Deep testing: ten cycles, endurance, failure injection, sanitizers, rendered UI.
9. Player backend decision record (§7.5).

**Technical dependencies:** existing provider contract; HLS reader; `tools/mock_jellyfin.py`; FFmpeg built with HTTP; the artwork cache and playback lease; no dependency is added without the §13 check.

**Reference projects:** Switchfin 0.7.5 (5.1 audio), 0.8.2 (fast-forward freeze), 0.9.5 (bitmap subtitles); Playfin (session, HLS, DeviceProfile); JellyFin-PS4 (build chain); GMCA (mpv on PS4, torrent engine).

**Implementation order:** documentation truth pass → black-screen instrumentation → decoder lifecycle → audio clock → HLS/TLS → blending matrix → collections and profiles → player evaluation → full regression.

**Automated acceptance:** blending matrix 100%; ten cycles recorded in `QA.md`; sanitizer run clean; Xvfb screenshots for four themes and six screensavers; collection sync tests against mock Stremio and mock Jellyfin; profile isolation A→B→A.

**Physical PS4 acceptance:** install/update over `PRSM00001`; previously black titles with `/data/prism_ps4/diagnostics.txt`; two real Jellyfin servers with token isolation; local profile create/PIN/delete; Kids Mode against a real account; a collection removed on the console stays removed after restart; controller-only session.

**Release criteria:** all automated gates green; package validates; checksums published; every hardware claim carries **O/H** or **H**; no open S1.

**Rollback/migration:** keep 1.2.3, 1.2.2 and 1.8.4 installable; profile schema changes are forward-only with a backup taken before migration; uninstall never removes `/data/prism_ps4/`.

**Non-goals:** new providers, UI redesign, 4K, Plex/Emby/YouTube.

### M2 — Alpha 1.3.x · Native YouTube and YouTube Kids

**Required functionality:** YouTube as a provider (browse, search, play); muxed 360p fallback; 1080p through separate video and audio inputs; captions; optional Google account; local history and subscriptions without an account; YouTube Kids as a policy surface under Kids Mode, not a separate install.

**Technical dependencies:** InnerTube client and format selection; two-input playback in `FfmpegPlayer` (second `AVFormatContext`, own clock, shared audio queue); HLS for live; consent/cookie handling. Justified additions are permitted if measured and removable.

**Reference projects:** `LowganDev/PlaytubePS4` (GPL-3.0: `src/youtube/*`, `src/player/engine.*`), `kidseib/PlaytubePS4-kidsyoutube` (GPL-3.0, kids gates), GMCA (multi-backend adapter).

**Implementation order:** data layer → muxed playback → two-input A/V → account/history → kids policy → polish.

**Automated acceptance:** recorded InnerTube fixtures; format-selection tests; two-input A/V drift under 80 ms over 10 minutes; caption rendering; kids policy fail-closed; no network call without consent.

**Physical PS4 acceptance:** 360p and 1080p playback; a live stream; captions; kids profile cannot reach unrestricted content; no Google account required path.

**Release criteria:** alpha; provider disabled by default until it passes the hardware check; documented as experimental until then.

**Rollback/migration:** provider can be disabled per connection; no schema change to existing providers; watch history stored per profile with a version tag.

**Non-goals:** video downloads, comments, live chat, Shorts editing, ad blocking.

### M3 — Alpha 1.4.x · Native Plex and Emby

**Required functionality:** a real provider adapter interface extracted from the Jellyfin calls; Emby first (closest API), then Plex (`X-Plex-Token`, rating keys, XML/JSON differences); libraries, items, episodes, PlaybackInfo, direct/remux/transcode, progress, artwork headers; full unification with Stremio and Jellyfin.

**Technical dependencies:** token header support in the image loader and byte reader; rating-key mapping; per-connection capability reporting; no token in cache keys.

**Reference projects:** `jw-notes/JellyFin-PS4`, `LowganDev/PlayfinPS4` (Jellyfin semantics), GMCA (multi-backend), Plex/Emby API documentation.

**Implementation order:** adapter interface → Emby → Plex → unification matrix → performance.

**Automated acceptance:** mock Emby and Plex fixtures; negotiation per route; identity matrix including conflicting ids; token isolation; progress written only to the playing server.

**Physical PS4 acceptance:** one real Emby and one real Plex server; direct play; a transcode; resume; two providers with the same film show one card.

**Release criteria:** alpha; each new provider can be disabled independently.

**Rollback/migration:** connections of an unimplemented kind parse but never route; disabling a provider removes its routes only.

**Non-goals:** Plex Home managed users (evaluate later), server administration, Plex Pass-only features.

### M4 — Alpha 1.5.x · Evaluate Twitch, IPTV, PeerTube and local network media

**Required functionality:** a written feasibility verdict per source, and implementation only where it passes all four tests: PS4-decodable, maintainable by one agent, no paid API or hosting, and no DRM circumvention. IPTV (M3U + XMLTV) and local network (SMB/UPnP-DLNA) are the most likely adoptions; PeerTube is plausible via HLS; Twitch is conditional on auth and rate limits.

**Technical dependencies:** playlist and EPG parsers; libsmb2 (LGPL) for SMB; UPnP discovery; HLS live handling from M2.

**Reference projects:** `goph-R/OrbisMozi` (MIT, SMB), `ps4-homebrew-dev/jtplay` (UPnP/DLNA, plugin sources), `Cpasjuste/pplay` (SMB/HTTP).

**Implementation order:** feasibility memo → IPTV → local network → PeerTube → Twitch (only if the memo supports it).

**Automated acceptance:** playlist parsing incl. malformed entries; EPG mapping; SMB fixture; channel switching without leaking the previous stream.

**Physical PS4 acceptance:** live channel switch, EPG display, SMB browse and play, no stall on source change.

**Release criteria:** alpha; each source independently disableable; rejected sources documented with reasons.

**Rollback/migration:** sources are connections; removing one removes its routes and nothing else.

**Non-goals:** recording, DRM, paid tiers, hosting a proxy.

### M5 — Alpha 1.6.x · UI/UX, onboarding, settings, accessibility, performance

**Required functionality:** first-run onboarding that works with no account; settings information architecture; accessibility (WCAG AA contrast, visible focus, text scale, no colour-only state); a controller navigation audit across every screen; performance polish (startup, scroll, on-disk artwork cache); theme completeness.

**Technical dependencies:** focus model; theme tokens; on-disk cache; measurement harness.

**Reference projects:** Playfin themes and 14-language UI; Switchfin UI scale and focus behaviour; GMCA controller layout.

**Implementation order:** onboarding → settings IA → accessibility → controller audit → performance → themes.

**Automated acceptance:** screenshot diff per theme; focus traversal recorded; contrast tests; startup and scroll budgets; no raw strings outside i18n.

**Physical PS4 acceptance:** controller-only session from launch to playback; 80/100/130% scale; seven posters per row at 1080p; screensaver wake without interrupting playback.

**Release criteria:** alpha; no feature added in this milestone.

**Rollback/migration:** settings keys versioned; a downgrade must not corrupt settings.

**Non-goals:** new providers, new playback features.

### M6 — Beta 1.0.1 and onward · Feature freeze and acceptance

**Required functionality:** none new. Freeze, harden, verify.

**Technical dependencies:** every prior milestone's evidence; a security review; a licence audit; a regression suite that runs unattended.

**Reference projects:** none — this is Prism's own baseline.

**Implementation order:** freeze → security review → full regression → hardware acceptance → documentation → release.

**Automated acceptance:** full suite, ten cycles, sanitizers, injection, endurance; SBOM-style dependency and licence inventory; no open S1/S2 without an accepted note.

**Physical PS4 acceptance:** the complete hardware checklist, signed by the owner, on firmware 14.02: install, first-run, profiles, Kids, two servers, collections, black-screen titles, ten-minute playback, 20 transitions, controller.

**Release criteria:** owner sign-off; all mandatory criteria met; rollback packages installed and tested.

**Rollback/migration:** previous beta and the last alpha remain installable; data migration tested in both directions where the schema allows.

**Non-goals:** any feature, dependency upgrade or refactor that is not required to fix a release blocker.

### M7 — Stable 1.0.0 · Mandatory acceptance satisfied

**Required functionality:** the product vision in §2, complete and verified.

**Technical dependencies:** none beyond a maintained build chain.

**Implementation order:** final regression → final security → release notes → publish.

**Automated acceptance:** the entire suite on a clean clone; reproducible package; checksums match.

**Physical PS4 acceptance:** the M6 checklist repeated on the release candidate, not on an earlier build.

**Release criteria:** every mandatory criterion in §10.3 satisfied; owner sign-off; documented support and rollback path.

**Rollback/migration:** the last two stable packages remain downloadable; data remains compatible.

**Non-goals:** everything not in §2.

---

## 10. Release authorization and acceptance gates

### 10.1 Who may publish what

| Release class | Who authorizes | Owner involvement | Hardware evidence required |
|---|---|---|---|
| **Alpha** (`1.2.x`, `1.3.x`, `1.4.x`, `1.5.x`, `1.6.x`) | **The implementing agent, autonomously**, when §10.2 passes | None in advance; the owner is informed in the release notes | None. Unverified hardware must be stated as unverified |
| **Beta** (`1.0.1`+) | Owner | **Explicit hardware acceptance on firmware 14.02** | Yes, signed checklist |
| **Stable** (`1.0.0`) | Owner | Acceptance plus security review sign-off | Yes, on the release candidate |

This is the single authority for the question "may an agent tag and publish?". The previous plan's blanket "never publish without owner approval" is **revoked for alphas** and retained for beta and stable.

### 10.2 Alpha gate — all of these, every time

| # | Gate | Evidence |
|---|---|---|
| A1 | Clean tree, branch up to date with remote `main` | `git status`, `git log` |
| A2 | Unit suite green, no skipped or weakened tests | test output attached to the release notes |
| A3 | `ctest` green | output |
| A4 | Desktop smoke: launch, browse, play one fixture, exit | log |
| A5 | `tools/check_version.py` and `tools/check_sources.py` pass | output |
| A6 | `./build.sh ps4` produces a package that `pkg_validate` accepts | build log |
| A7 | Title ID `PRSM00001`, content ID and APP_VER unchanged; any change requires the §15.D trace and owner approval | `param.json`/SFO check |
| A8 | Checksum published and **re-verified after download** | two matching hashes |
| A9 | No test fixture, fixture URL or credential in the package | source scan |
| A10 | Release notes state every change with its evidence class | release notes |
| A11 | Rollback package named and still downloadable | release notes |
| A12 | No open S1 | ledger |

An alpha that fails any gate is not published. An alpha that passes all twelve may be published without asking anyone.

### 10.3 Mandatory acceptance criteria for Stable 1.0.0

1. All seven milestones complete on their own terms.
2. Installation and update over an existing `PRSM00001` install, with user data preserved.
3. Playback of the §7.4 corpus at 1080p and 720p, with no black screen on any item, on firmware 14.02.
4. Secure HLS verified: a bad certificate fails closed, a redirect is followed only within policy, an expired token produces a named error.
5. Full unification matrix passing against two real servers plus Stremio.
6. Collections, profiles, PINs and Kids Mode verified across restart and update.
7. No open S1 or S2. Every remaining S3 documented in the release notes.
8. Security review complete: token handling, TLS, attack surface, dependency licences, no secrets in the package.
9. Rollback to the previous stable verified on hardware.
10. Documentation matches the shipped build (§4.2 rules).

### 10.4 Alpha release runbook (autonomous)

```text
1  git fetch && git status            # clean, current, no stray branch
2  run unit suite + ctest             # capture full output
3  ./build.sh desktop && smoke        # logs retained
4  ./build.sh ps4                     # pinned Docker only
5  pkg_validate + identity check      # title, content id, APP_VER
6  scan package for fixtures/secrets
7  write release notes with evidence tags
8  tag  ps4-alpha-<version>           # never move or reuse a tag
9  publish asset + SHA256
10 download the asset and verify the hash again
11 update MISSION_STATE, HANDOFF, BUG_LEDGER, QA
12 report the release, then continue with the milestone
```

Step 12 is not optional and not a stopping point. Publishing is a checkpoint, not a handover.

### 10.5 Release rules

- Tags are immutable. A bad release gets a new version, never a rewritten tag.
- Never publish from a dirty tree or a local-only commit.
- Never publish a package that has not been downloaded and hash-checked.
- Beta and stable assets stay downloadable for at least two versions.
- Release notes always carry the hardware status, even when it is "not hardware-tested".

---

## 11. Test programme

### 11.1 Layers

| Layer | Runs on | Proves | Never proves |
|---|---|---|---|
| Unit | desktop host | pure logic, parsers, ranking, policy | anything visual or codec-related |
| Contract | mock Jellyfin/Stremio/HLS | provider contract, error mapping | real server quirks |
| Integration | desktop + real FFmpeg | decode, seek, A/V, subtitles | console behaviour |
| Simulated UI | Xvfb, screenshot diff | layout, focus, theme | GPU performance |
| Compile/package | PS4 toolchain | it builds and installs | it runs |
| Hardware | console | behaviour on 14.02 | other firmware |

### 11.2 The ten cycles

| # | Cycle | Pass condition |
|---|---|---|
| 1 | Unit | all green, no skips |
| 2 | Contract with mock servers | every provider path incl. failures |
| 3 | Desktop integration | corpus opens, seeks, closes |
| 4 | Simulated UI | 4 themes × 6 screensavers; no clipping |
| 5 | Failure injection | timeout, 500, truncated segment, expired token, dead swarm → named errors |
| 6 | Endurance | 10-minute single file **and** 10-minute loop of 3 files, separately reported |
| 7 | Transitions | 20 open/play/back cycles, RSS returns |
| 8 | Sanitizers | ASan/UBSan clean on the desktop corpus |
| 9 | Package | build, validate, identity, fixture scan |
| 10 | Hardware | checklist on 14.02 with diagnostics |

### 11.3 Hardware checklist (the only path to **H**)

Every run records: build id, firmware, install method, title played, route, result, and `/data/prism_ps4/diagnostics.txt`. Without the diagnostics file the result is **O/H** and cannot close a black-screen defect.

1. Fresh install, then update over the previous build — data intact.
2. First run with no account.
3. Play one direct Jellyfin file, one HLS transcode, one torrent, one add-on stream.
4. Replay the known black-screen titles and export diagnostics.
5. Seek forward and back 10 times; no freeze.
6. Two servers, both tokens valid; revoke one; the other keeps working.
7. Create a local profile, set a PIN, switch A→B→A; no leakage.
8. Kids profile blocks a restricted title and an unrated one.
9. Remove a collection item, restart, confirm it stayed removed.
10. Controller-only session, including back out of every screen.
11. Ten-minute playback with no stall over 250 ms.
12. Screen off/on and suspend/resume during playback.

### 11.4 Endurance and memory

- Report peak and steady RSS separately; a leak is a rising steady value, not a peak.
- Artwork cache must be bounded and survive 200 posters without unbounded growth.
- Torrent playback must stay inside its memory budget and never write pieces to disk.
- Any backend candidate is measured on the same corpus, same console, same firmware.

---

## 12. Agent collaboration protocol

Prism is built by autonomous agents. The protocol exists so that two capable agents cannot destroy each other's work.

### 12.1 Roles

| Role | Who | May write code | May publish alpha | Concurrent |
|---|---|---|---|---|
| **Implementation agent** | Freebuff, OpenHands, Codex — **exactly one at a time** | Yes | Yes | No |
| **Architect / reviewer** | Opus-class reviewer | No; review notes and ADRs only | No | Yes, many |
| **Research agent** | any, read-only | No | No | Yes, many |
| **Owner** | human | — | Beta/stable approval | — |

### 12.2 The lock

Before writing anything, an implementation agent must:

1. `git fetch --all --prune` and record remote `main` HEAD.
2. Read `MISSION_STATE.md` and the latest `HANDOFF.md` entry.
3. Confirm the state file names **no other active implementation agent**, or that its lease has expired.
4. Write its claim (agent name, start time, branch, intended milestone) to `MISSION_STATE.md` and push it.
5. Work on a branch; never on another agent's branch.

A claim older than 12 hours with no commits is stale and may be reclaimed — after checking the remote for that agent's pushed work.

### 12.3 Never overwrite

- `git push --force` is forbidden on `main` and on any branch not your own.
- If the remote moved: fetch, rebase your own unpublished commits, re-run the gates, push again.
- If a conflict is in someone else's committed work, stop and report; do not "resolve" it by taking your side wholesale.
- Never `git checkout --` or `git reset --hard` over uncommitted changes you did not make. Inspect first.

### 12.4 Commits and checkpoints

- Commit and push **every 5–10 minutes of real work**, and always before a long build, a corpus run or a risky refactor.
- A checkpoint is for durability, not permission. **After a checkpoint the agent continues.** No waiting for a human, no "shall I proceed?".
- Commit messages state the milestone, the change and the evidence class: `M1: guard decoder teardown on open failure [D]`.
- A session ends with `MISSION_STATE.md`, `HANDOFF.md` and `BUG_LEDGER.md` updated and pushed.

### 12.5 Research is bounded by the milestone, not the clock

- Research stops when the milestone's exit criteria are met or the question is answered well enough to act.
- A reviewer may extend research with one written paragraph: what is unknown, why it blocks, what would resolve it.
- "Timebox expired" is never a reason to guess.

### 12.6 Status vocabulary (use exactly these four)

| Word | Means | Requires |
|---|---|---|
| **Implemented** | code exists and compiles | D or C |
| **Tested** | automated tests cover it and pass | D or S |
| **Packaged** | validated package built with the change | C |
| **Hardware-verified** | observed on the console | H with diagnostics |

A release note may not upgrade a word. "Implemented" is not "fixed". "Packaged" is not "works".

### 12.7 Exhausted credits or an interrupted session

1. Do not start a long operation without a pushed checkpoint.
2. On resume: fetch, read `MISSION_STATE.md`, `git log --oneline -20`, `git diff` (uncommitted work may be yours).
3. Never redo work that is already merged; never assume uncommitted work is safe.
4. If the previous agent died mid-refactor, finish or revert **its** change deliberately and record which.
5. Update the state file with what was recovered before writing new code.

### 12.8 Escalation — the only stopping points

Only these require a human:

- beta or stable publication,
- any change to title ID, content ID or APP_VER,
- an owner-only hardware acceptance,
- a licence that is incompatible or unclear,
- a security finding that affects users' credentials,
- deleting user data or a repository branch.

Everything else — research, implementation, refactors, dependencies that pass §13, alpha releases — proceeds without asking.

---

## 13. Licensing, dependency policy and security

### 13.1 Prism's own obligations (GPL-3.0)

- Complete corresponding source for every published binary, including the exact build scripts and pinned dependency versions.
- Copyright and licence notices preserved; no additional restrictions on redistribution.
- Any GPL-3.0 code imported keeps its notices and its authors' credits.
- Distributing a package is distribution: the source offer must be live before the asset is.

### 13.2 Inbound licence compatibility

| Licence | Into Prism | Conditions |
|---|---|---|
| MIT, BSD-2/3, ISC | **Yes** | Keep the notice |
| Apache-2.0 | **Yes** | Keep NOTICE; patent grant; state changes |
| LGPL-2.1/3.0 (FFmpeg, libsmb2) | **Yes** | Dynamic linking where practical, notices, ability to relink |
| GPL-3.0 (Switchfin is Apache, Playfin/Playtube/JellyFin-PS4/OrbisMozi are compatible) | **Yes** | Same licence; keep notices |
| GPL-2.0-**only** | **No** | Incompatible with GPL-3.0 |
| Proprietary / no licence (JoPlay) | **No** | No permission, no source, no audit |
| Unknown licence | **Stop** | Escalate per §12.8 |

### 13.3 Special cases that have burned projects before

- **`JVK3R/JoPlay`** declares no licence and states its engine is closed source. Read it for behaviour, never copy a line.
- **`jw-notes/JellyFin-PS4`** is GPL-3.0 **with additional §7 attribution terms**. Read its NOTICE before importing anything; the obligation travels with the code.
- **`kidseib/PlaytubePS4-kidsyoutube`** is a fork with its own title `PLTB00002`. Reuse code under GPL-3.0; never reuse its title ID.
- **`ducky-ux1/PStream`** is a PS5 application. Its architecture is not transferable.
- **`buckethatboy3/pplay-Ps4-Media-Player`** is a fork whose README is unchanged from upstream. Verify the diff before believing the description.
- **FFmpeg**: record the configure flags. Enabling GPL-only components is acceptable for Prism (already GPL-3.0) but must be declared.

### 13.4 Dependency policy (replaces the old absolute ban)

A new dependency is allowed when **all** of these hold:

1. The milestone needs it; there is no reasonable in-tree alternative.
2. The licence is compatible (§13.2) and recorded in `THIRD_PARTY.md` with version, source and flags.
3. It builds with the pinned toolchain for both desktop and PS4.
4. Its cost is measured: package size, memory, startup, maintenance burden.
5. It can be removed without rewriting the application.
6. It needs no paid key, telemetry or account.

A dependency that fails 1, 2 or 6 is refused. Ones that fail 4 are reported as a trade-off, not silently accepted.

### 13.5 Security requirements

- TLS verification is never disabled, not even behind a debug flag in a release build.
- Tokens never appear in URLs, logs, diagnostics bundles, cache keys or crash reports.
- Redirects are followed only within the configured host policy; HLS keys and segments inherit the policy.
- Add-on manifests are data, not code: no executable content, bounded sizes, timeouts on every request.
- Diagnostics exports are redacted and reviewable before they leave the console.
- No credential is written to a world-readable path.

---

## 14. Risk register

| # | Risk | Likelihood | Impact | Mitigation |
|---|---|---|---|---|
| R1 | Black screen remains unexplained | High | Critical | Instrument first (§11.3), then fix by evidence; the owner console exists, diagnostics are the bottleneck |
| R2 | Hardware availability is intermittent | Medium | High | Owner-run checklist with a diagnostics export; treat **O/H** as real but provisional |
| R3 | Player evaluation becomes a rewrite | Medium | High | Prototype outside the release path; promotion only after corpus + hardware (§7) |
| R4 | libmpv memory or package cost is unacceptable | Medium | Medium | Measure and report; a documented rejection is a success |
| R5 | GPL contamination from an unclear source | Low | Critical | §13.2 gate before any import; JoPlay excluded outright |
| R6 | HLS/TLS edge cases leak tokens or fail open | Medium | Critical | Negative tests in cycle 5; fail-closed by default |
| R7 | Wrong title played through a bad merge | Medium | High | Identity precedence and `CONFLICT` policy (§8.1) |
| R8 | Collection sync resurrects removed items | Medium | High | Tombstones beat presence; explicit re-add surface (§8.5) |
| R9 | Kids policy leaks across profiles | Low | Critical | Policy fingerprint invalidation on every entry point; A→B→A tests |
| R10 | Two agents collide on `main` | Medium | High | Single-writer lock, branches, no force-push (§12) |
| R11 | Credits exhausted mid-refactor | High | Medium | Checkpoint before long work; recovery procedure (§12.7) |
| R12 | Version lines drift further apart | High | Medium | §5.4 revalidation, then one generated version map |
| R13 | Build chain stops being reproducible | Medium | High | Pinned Docker, recorded hashes, clean-clone build in every gate |
| R14 | Five provider families exceed one agent's capacity | Medium | Medium | Milestones are sequential; M4 may adopt a subset (§9) |
| R15 | Firmware differences (14.02 vs others) | Low | Medium | 14.02 is the reference; other firmware reported separately |

---

## 15. Open research register

Each item is **R** until it has an artefact. No item may be closed by opinion.

| # | Question | Resolves by | Feeds |
|---|---|---|---|
| A | What causes the black screen on specific titles? | Diagnostics exports from 14.02 plus a desktop reproduction | M1 |
| B | Does the 5.1 slow-motion come from the resampler or the clock? | A/B measurement on the corpus | M1 |
| C | Does Prism's HLS path validate certificates on every request, including keys and segments? | Negative TLS tests | M1 |
| **D** | **How do `VERSION`, `check_version.py`, `Makefile.ps4` and `param.json` actually interact?** | Written trace of the packaging path | M1, before any version change |
| E | Can libmpv beat FFmpeg on 1080p reliability at acceptable memory and size? | §7.4 corpus, both backends, 14.02 | M1 decision record |
| F | Can two inputs hold A/V sync under seek and pause? | Drift measurement over 10 minutes | M2 |
| G | Where do Plex and Emby negotiation differ from Jellyfin in ways Prism must model? | Adapter spike against real servers | M3 |
| H | Do SMB and UPnP behave acceptably on 14.02? | Hardware run with a real share | M4 |
| I | What does Stremio's API actually allow for library/progress sync? | API probe against a test account | M1 |
| J | What is the real startup, scroll and cache budget on console? | Measurement on 14.02 | M5 |
| K | Is the NoTorrent 404 reproducible inside Prism? | One reproduction attempt, then deprioritise | backlog |

---

## 16. Contradictions resolved

These are the rulings. Where this table and any other document disagree, this table wins.

| # | Conflicting instructions | Ruling |
|---|---|---|
| 1 | "Never publish without owner approval" vs "agents may publish alphas" | **Alpha autonomous** when the twelve gates pass. Beta and stable need owner hardware acceptance. (§10.1) |
| 2 | "Stop after research / wait at checkpoints" vs "keep working" | **Continue.** Checkpoints are durability, never permission. (§12.4) |
| 3 | "No new dependencies before release" vs "justified dependencies allowed" | **Allowed** under §13.4. The absolute ban is revoked. |
| 4 | "Fix the 2-day research timebox" vs "research until answered" | **Milestone-bounded**, not clock-bounded. Extensions require one written paragraph. (§12.5) |
| 5 | "libmpv is the default plan" vs "no wholesale rewrite without evidence" | **Neither.** FFmpeg is the incumbent baseline; libmpv is an open evaluation with no predetermined outcome. (§7.1) |
| 6 | "Reject libmpv if the package grows more than 8 MB" | **Revoked.** Judge memory, performance, reliability and size together; a large justified cost may still win. (§7.5) |
| 7 | "Add-on Recommended is the second Play Best signal" | **Advisory only, +3 of 100**, and never above a saved position, an identified copy or a hard filter. (§8.3) |
| 8 | "Collection sync is post-1.0" vs "collections are core" | **Required in Alpha 1.2.x.** (§8.5, M1) |
| 9 | "NoTorrent 404 is a priority" | **Low.** Reproduce once inside Prism; otherwise no dedicated work. (§15.K) |
| 10 | "APP_VER must not change" vs "bump APP_VER per release" | **Neither is accepted yet.** Trace the packaging logic first; no APP_VER change until §15.D is written. |
| 11 | "No console testing since 1.8.5" | **False.** 1.8.17 was tested; 1.9.0 received feedback. (§3.2) |
| 12 | "Reference firmware 11.02" | **14.02.** (§3.2) |
| 13 | "Traditional staffing and a six-week schedule" | **Revoked.** Milestone-based execution by agents; version lines are not deadlines. (§9, §12) |

---

## 17. Mission prompts

Both prompts assume the master plan is committed to the repository as `docs/MASTER_PLAN.md`. Neither restates the roadmap; both point at it deliberately.

### 17.1 Freebuff — reusable mission prompt (under 3,500 characters)

```text
You are the implementation agent for Prism, a native Stremio + Jellyfin media
centre for jailbroken PS4 (GoldHEN, firmware 14.02).
Repo: kidseib/Stremio-PS4-ERROR, GPL-3.0.

THE PLAN IS AUTHORITATIVE. Read docs/MASTER_PLAN.md before anything else.
It defines the vision, milestones, gates, evidence rules and protocol.
Do not re-derive the roadmap from this prompt. If we disagree, the plan wins.

START
1. git fetch --all --prune; record remote main HEAD.
2. Read MISSION_STATE.md, HANDOFF.md, BUG_LEDGER.md, QA.md.
3. If MISSION_STATE names a live implementation agent, do not write.
   Report and stop.
4. Claim the mission: agent, UTC time, branch, milestone. Push the claim.
5. Branch from main. Never force-push main or another agent's branch.
   Never reset over changes you did not make.

WORK
- Take the first unmet criterion of the current milestone.
- Commit and push every 5-10 minutes, and before any long build, corpus
  run or risky refactor.
- Continue after checkpoints. Do not ask permission to research,
  implement, refactor, add a justified dependency, or publish a
  validated alpha.
- One implementation agent at a time. Reviewers may read concurrently.

EVIDENCE
- Tag claims: F verified repo fact, O owner-reported hardware,
  P proposal, R unresolved. Level: D desktop, S simulated,
  C packaged, H hardware.
- Never write "fixed" for a desktop-only change. A hardware claim needs
  H with diagnostics; O alone is "owner reports".
- Never weaken or skip a test to pass a gate.

PUBLISH ALPHA ONLY WHEN
clean tree; unit suite and ctest green; desktop smoke; check_version
and check_sources pass; pkg_validate accepts; title PRSM00001 and
content ID unchanged; checksum re-verified after download; no fixtures
or secrets in the package; notes carry evidence tags; rollback named;
no open S1. Tags are immutable.
Beta and stable require owner hardware acceptance. Do not publish them.

INVARIANTS
- Preserve title ID, content ID, /data/prism_ps4/, credentials, profiles.
- Never delete server media. Removed collection items stay removed.
- No paid dependency, hosting, subscription, companion PC or web rewrite.
- FFmpeg is the baseline; libmpv is an open evaluation, not a decision.
- Add-on "Recommended" is advisory in Play Best.
- No APP_VER change before the packaging trace is written.

ESCALATE ONLY FOR
beta/stable; title, content ID or APP_VER changes; incompatible licence;
credential-affecting security finding; user-data deletion.

END OF SESSION
Update MISSION_STATE.md, HANDOFF.md, BUG_LEDGER.md and QA.md. Push.
Report implemented / tested / packaged / hardware-verified as four
separate lists. Then pick up the next criterion.
```

### 17.2 OpenHands — comprehensive mission prompt

```text
# Prism PS4 — OpenHands implementation mission

You are the single implementation agent on Prism, a native Stremio + Jellyfin
media centre for jailbroken PS4. The owner's console runs GoldHEN on firmware
14.02 and is the hardware reference.

Repository: kidseib/Stremio-PS4-ERROR (GPL-3.0, branch main).
Master plan: docs/MASTER_PLAN.md. Read it fully before your first command.
It is authoritative for product vision, milestones, gates, evidence classes,
licensing, testing and the agent protocol. This prompt only tells you how to
operate; it does not repeat the roadmap.

## Environment
- Build desktop: ./build.sh desktop
- Build PS4: ./build.sh ps4 (pinned Docker; do not substitute a host toolchain)
- Tests: the project's unit binary, then ctest --output-on-failure
- Harness: tools/mock_jellyfin.py on 18096/18097, HLS fixtures, tools/check_version.py,
  tools/check_sources.py
- Console data: /data/prism_ps4/ (never delete; diagnostics.txt is the key artefact)
- Do not use sudo. Do not install system packages outside the pinned image.

## Start-of-session protocol
1. git fetch --all --prune and record remote main HEAD as the base commit.
2. Read MISSION_STATE.md, the latest HANDOFF.md entry, BUG_LEDGER.md, QA.md.
3. If another implementation agent holds a live claim, do not write. Report instead.
4. Claim: append your agent name, UTC start time, branch and target milestone;
   commit and push immediately.
5. Create a branch. Never commit to main directly, never force-push, never
   rewrite another agent's commits, never reset over uncommitted work you did
   not create. If the remote moved, rebase your own unpublished commits and
   re-run the gates.

## The work loop
- Read the current milestone card in the plan and select its first unmet criterion.
- Reproduce before fixing: a failing test or a captured log, not a hunch.
- Implement the smallest change that satisfies the criterion.
- Add or update the automated test that would have caught it.
- Run: unit suite, ctest, desktop smoke. For provider work, run the mock-server
  contract tests. For playback work, run the relevant corpus items.
- Commit and push every 5-10 minutes, and always before a long build, corpus run
  or risky refactor. Message format: "M1: guard decoder teardown on open failure [D]".
- After a checkpoint, continue. Do not wait for approval. Approval is only needed
  for the escalation list below.
- Update BUG_LEDGER.md and QA.md as you go, not at the end.

## Evidence discipline
Every claim carries a source tag (F verified repo fact, O owner-reported hardware,
P proposal, R unresolved) and a level (D desktop, S simulated, C packaged,
H hardware with diagnostics). Release notes must not upgrade either one.
"Implemented" is not "fixed". "Packaged" is not "works".
If a hardware result is owner-reported without diagnostics, record O/H and say so.

## Publishing
You may publish an alpha autonomously when all twelve gates in plan §10.2 pass.
Workflow: clean tree, full suite, desktop smoke, PS4 build, pkg_validate,
identity check, fixture/secret scan, evidence-tagged notes, immutable tag,
publish asset and checksum, re-download and verify, update state files,
then continue with the milestone.
Beta and stable are owner-gated: prepare the release candidate and the hardware
checklist, but do not publish.

## Invariants you must not break
- Title PRSM00001, content ID, install/update compatibility, /data/prism_ps4/.
- Credentials never in URLs, logs, diagnostics or cache keys.
- Preserve profiles, collections and progress across update and rollback.
- Never delete server media. Tombstones keep removed items removed.
- No paid dependency, hosting, subscription, companion PC or web rewrite.
- FFmpeg remains the baseline until the player decision record says otherwise;
  libmpv is an open evaluation. Experiments belong outside the release path.
- Add-on "Recommended" is advisory in Play Best, never dominant.
- No APP_VER change until the packaging trace in plan §15.D exists.
- GPL-3.0 compliance on every import; JoPlay has no licence and is read-only.

## Escalate and stop only for
beta or stable publication; title, content ID or APP_VER changes; an incompatible
or unclear licence; a security finding affecting user credentials; deletion of user
data or a branch; a hardware failure that needs the owner's console.

## End of session
Push a final checkpoint. Update MISSION_STATE.md (current milestone, next criterion,
open blockers, agent lease released), HANDOFF.md (what changed, what is proven, what
is not), BUG_LEDGER.md and QA.md. Report four lists: implemented, tested, packaged,
hardware-verified. Leave the tree clean and the remote current.
```

### 17.3 Using the prompts

- Paste §17.1 into Freebuff for routine milestone work; it fits a single message and leaves room for the current task.
- Paste §17.2 into OpenHands for a full session, especially refactors and multi-file provider work.
- Both assume `docs/MASTER_PLAN.md` exists. If it does not, commit this document there first — that is the one documentation task that precedes all others.

---

## 18. Appendices

### A. Candidate fix register — template

Every borrowed fix is recorded before it is ported.

| Field | Content |
|---|---|
| ID | `CAND-<n>` |
| Source | repo, file, commit |
| Licence | SPDX + obligations |
| Symptom | what the user sees |
| Root cause | as stated by the source, or `unknown` |
| Prism reproduction | test name, or `not reproduced` |
| Port decision | port / adapt / read-only / reject |
| Diff | PR link |
| Evidence | D/S/C/H after the change |

A candidate that cannot be reproduced in Prism is marked `read-only` and does not enter the codebase.

### B. Definition of done (per change)

1. The criterion is stated in the milestone's words, not the implementer's.
2. A test fails before the change and passes after it, or the change is documentation-only.
3. Desktop suite and `ctest` are green.
4. No weakened assertion, no skipped test, no suppression added to pass.
5. Evidence tag is recorded in the commit and the ledger.
6. User-facing strings are translatable and do not leak tokens.
7. If it touches identity, collections or policy, the relevant matrix cell is covered.
8. `MISSION_STATE.md` and `BUG_LEDGER.md` are updated in the same session.

### C. Glossary

| Term | Meaning |
|---|---|
| **Add-on** | A Stremio HTTP service providing catalogs and streams |
| **Board** | Stremio's ordered Home configuration for an account |
| **Blending** | Presenting Stremio and server results as one library |
| **Card / CardSource** | One catalogue entry / one playable copy of it |
| **Direct play** | The server sends the original file untouched |
| **Remux** | Container change without re-encoding |
| **Transcode** | Server re-encodes, usually to HLS |
| **Play Best** | Prism's provider-neutral source ranking |
| **Tombstone** | A local record that an item was removed, so sync cannot resurrect it |
| **O/H** | Owner-reported hardware result without diagnostics |
| **D/S/C/H** | Desktop / simulated / packaged / hardware verification |

### D. What changed from the previous edition

| Area | Previous edition | This edition |
|---|---|---|
| Hardware history | Claimed no console testing after 1.8.5 | Records 1.8.17 and 1.9.0 owner results (§3.2) |
| Firmware | 11.02 | 14.02 |
| Execution model | Staffing table and six-week calendar | Milestones and an agent protocol (§9, §12) |
| Release authority | Owner approval for every publish | Alpha autonomous; beta/stable owner-gated (§10) |
| Checkpoints | Stop and wait | Continue; checkpoints are durability (§12.4) |
| Dependencies | Effectively banned | Justified, licensed, measured, removable (§13.4) |
| libmpv | Default decision plus an 8 MB cap | Neutral evaluation, no size cap (§7) |
| Play Best | Recommended was a dominant signal | Advisory worth +3 of 100 (§8.3) |
| Collections | Native sync deferred | Required in 1.2.x (§8.5) |
| NoTorrent | Priority investigation | Low; reproduce first (§15.K) |
| Version/APP_VER | Policy prescribed | Packaging logic must be traced first (§5.4) |
| Roadmap | Three gates to beta | Seven milestones to stable (§9) |

### E. Handoff checklist for a new agent

1. Read this document end to end, then `MISSION_STATE.md`.
2. Confirm the remote HEAD and that no other implementation agent is active.
3. Claim the mission; branch; push the claim.
4. Reproduce the current milestone's first failing criterion.
5. Work, commit, push, continue.
6. Leave the four state files current and the tree clean.
