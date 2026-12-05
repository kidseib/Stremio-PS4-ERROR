# Prism — QA reports

## 1.9.2 — Operation Bug Hunt (5 December 2026)

Scope: find, reproduce, fix and prevent playback, synchronization, parental
control and general usability defects without adding features or providers.
Five cycles were completed; each one found the cause before changing code, added
a regression test, and re-ran the whole suite. Everything below is a desktop
result; the PS4-specific gaps are listed at the end of this section.

- **Baseline:** `b6e6ace` (phase 2); phase 3 started at `8cbf27c` on `main`.
- **Environment:** Ubuntu 24.04 x86-64, RelWithDebInfo, zero-warning build;
  206 unit checks, 2/2 CTest fixtures after phase 3.

### Bug ledger

| # | Severity | Defect | Reproduction | Root cause | Fix | Verification |
|---|---|---|---|---|---|---|
| 1 | Crash (P1) | A certification with an overlong digit run threw `std::out_of_range` inside every rating-filtered screen | Unit test with `"999999999999999999999999"`; any add-on or server returning such a field | `rating_age` called `std::stoi` on untrusted metadata without a bound | Hand-parsed, two-digit bound; anything longer or above 21 is unknown | `hostile_and_missing_certifications_never_throw` |
| 2 | Safety (P0) | `NC-17` was read from its digits as 17, so a 17-year-old profile could play an adults-only title | `rating_allowed` with `max_age = 17` and `NC-17` | Digit extraction ran before the named-label table | Named labels are checked first (`NC17` → 18); a year like `2024` is not an age | `named_labels_beat_digit_extraction` |
| 3 | Kids Mode (P0) | All-ages titles disappeared under an age limit when the source used `All`, `All Ages`, `Everyone`, `E`, `EC`, `General`, `Kids` or `Suitable for all ages` | Restricted profile, any Jellyfin item with `OfficialRating = "All"` | Those labels were unknown, and unknown ratings are blocked fail-closed | All-ages labels map to 0; unknown and unrated values still fail closed | `all_ages_certifications_are_zero_not_unknown` |
| 4 | Safety/usability (P1) | A multi-value certification took the first or lowest value (`TV-14, TV-MA` → 14, `FSK 12/16` → 12) | Certification fields joined with `,`, `;`, `|` or `/` | All digits were concatenated into one number | Split into values and take the strictest recognized age | `multi_value_certifications_take_the_strictest` |
| 5 | Usability (P1) | `Rated PG-13` / `Rating: TV-14` were unknown | Normalization table lookup | The phrase prefix was never stripped | `RATED`/`RATING` stripped before matching | Same cycle-1 tests |
| 6 | Play Best (P1) | Hiding one Jellyfin library disabled Play Best for every service and title, including titles in allowed libraries | Profile with one blocked library → Play Best on any title | `media_resolver::resolve` returned early whenever `any_library_restricted` | Early-out removed; the per-item allowlist check (and fail-closed unknown provenance) remains | Existing `resolver_*` and `library_allowlists_fail_closed_when_the_library_is_unknown` tests |
| 7 | A/V sync (P0) | An audio frame without a timestamp set the master clock to about −1 s (position jumped to 0); a timestamp restart moved it backwards; both look like a frozen picture | Decode a frame with `pts < 0`, or a container whose timestamps restart | `audio_end_ = pts + duration` with no continuity rule | Clock advances by the written samples when the timestamp is missing or jumps back > 0.5 s | `tests/test_audio_timing.cpp` (6 checks) |
| 8 | Audio dropout (P1) | If a stream changed sample rate/layout, or one conversion failed, audio stopped for the rest of the film | Stream with a format change or a failed `swr_convert` | `SwrContext` was built once from the first frame and never rebuilt | Rebuild on input-format change and after a failed conversion | Compiled/tests only; no end-to-end audio run in this pass (see unverified) |
| 9 | Play Best (P1) | Sources named by frame size (`1920x1080`, `3840x2160`) instead of `1080p`/`2160p` were Unknown and never offered | `advertised_format` on such a name | Only `NNNp` tags and `4k` were recognised | Plausible `WxH` pair read as height; `UHD` counts as 2160p | `stream_selection_reads_frame_dimensions_from_release_names` |
| 10 | Subtitles (P2) | An SRT `\N` and a WebVTT/HTML `<br>` were dropped, joining two lines into one run-on line | Subtitle with `First\NSecond` or `One<br>Two` | Tag stripping removed every `<…>` and left `\N` as literal text | `\N`/`\n` and `<br…>` become a newline; styling tags and entities behave as before | `tests/test_subtitles_markup.cpp` (3 checks) |
| 11 | Regression, parental controls (P0) | The first fix split `M/12` on the slash and read `M` as 15, over-restricting Portuguese ratings | `rating_age("M/12")` returned 15 | A slash was treated as a list separator everywhere | A slash separates values only between two numbers (`12/16`, `FSK 12/16`); `M/12` stays one value | `national_ratings_with_a_slash_are_one_value` |
| 12 | A/V sync (P1, review) | A forward timestamp jump is followed rather than clamped. Clamping was tried and rejected: video frames keep their original pts, so holding the clock back queues every picture until media time catches up (a freeze). | Audio pts jumps from 30 s to 100 s | Only a backward jump is a continuity error; a forward one is a gap in the delivered media | Keep the backward clamp, document the forward case and test it | `audio_clock_follows_a_forward_gap` |
| 18 | Kids Mode bypass (P0) | A confirmed (or title-searched) episode was checked against its season's ParentId, so an episode of a blocked library could play; the confirmed mapping was also shared by every profile | Confirm an episode, block its library, play it, or switch profile | Episodes carry a season parent, and remembered matches had no library, rating or profile | The series' library and rating travel with the episode in both paths; confirmed mappings store provenance and are ignored by another profile | Compile + 199 checks; no live server |
| 19 | Safety (P0) | `Rated M` was read as Australia's M (15) after the `RATED` prefix was stripped; ESRB Mature is 17+ | `rating_age("Rated M")` | Single-letter ESRB labels were not distinguished from national ones | A `RATED` prefix selects ESRB ages (E 0, E10 10, T 13, M 17, AO 18); bare `M` stays 15 | `rated_prefix_uses_esrb_ages` |
| 13 | Kids Mode (P0) | A title that exists only on a server was gated on the Stremio meta's certification, which is empty; Play Best and Servers refused a `G`-rated Jellyfin title while “Unrated titles” was blocked | Jellyfin-only title with `OfficialRating = G`, age limit on | `DetailsScreen::playable_rating` used `meta_.certification` only, and the resolver discarded the rating it had checked | The resolver carries the server rating through `CardSource`; the play gate falls back to it when the meta has none | Compile + 198 checks; no live Jellyfin server in this pass |
| 14 | Diagnostics (P2) | When every server match was hidden by the profile's rules, Play Best said “None of your services has this title” | Age limit or library allowlist blocks the only match | The resolver had no state for a policy-filtered match | The note now says the match exists but this profile's rules hide it | Compile + review |
| 15 | Library bypass (P0) | A library blocked after the title's source list was built could still be played from that list | Open a title, block its library in Profile controls, return and play | The play path re-checked service and rating, not the library | The resolver carries `library_id` (the series' library for an episode) into `CardSource`, and `provider_play::negotiate` re-checks it when known | Compile + 198 tests; no live server |
| 16 | Per-copy rating (P1) | Duplicate versions of a title with different ratings were gated on the card's summary rating, not the copy being played | Strict rules, two copies with different ratings | `provider_play::open` copied `card.age_rating` | It uses the chosen source's rating, falling back to the card | Compile |
| 17 | Stale policy (P1) | The native source list on Details outlived a rules change made while it was open | Change a rating/library rule with Details open | No fingerprint check, unlike Home/Search/Library/Discover | Details re-resolves when the policy fingerprint changes | Compile |
| 20 | Playback, black screen (P0) | Resuming a stream showed no picture for 3–5 s at 5/20/30 s and for the whole 6 s test at 15 s, while the clock and audio ran | `bench2 repeat` opening the same H.264 stream at 0, 5, 10, 15, 20, 25 s over HTTP | The custom AVIO context never advertised `AVIO_SEEKABLE_NORMAL`, so `avformat_seek_file` returned success without moving the demuxer; it re-read from the header and the player dropped every frame before the resume point. A timestamp seek with `stream_index = -1` also fell back to a generic read-forward search | Mark the custom IO seekable; seek the video stream with `av_seek_frame(..., AVSEEK_FLAG_BACKWARD)` so the MP4 index is used; on failure restart at 0 rather than drop to an unreached target | 0.035–0.193 s first frame across repeated 7- and 4-cycle runs (was 4.1 s or never); byte seeks logged; H.264 50 s soak 0 stalls, 0.18 s longest gap |
| 21 | A/V sync at seek (P0) | Audio from the keyframe before the resume point was clamped forward by the discontinuity rule and written to the 1 s queue, which throttled demuxing to real time while video was still dropping pre-target frames | Same repeat run: first frame at 10 s target took 1.1 s, at 15 s never arrived | `advance_audio_clock` applied the backward-jump clamp before the seek drop test, so pre-target audio looked like a forward jump and was queued | Frames ending before `skip_until` are dropped before the clamp, leaving the clock untouched | `audio_before_a_seek_target_is_not_clamped_into_the_queue`; integration first frame 0.07–0.16 s at every target |
| 22 | Profile UI (P1) | The profile picker sat on "Loading your profiles…" forever when the account returned no roster, or when the roster request never answered | Open Switch profile with no profiles (demo); hold `getUser` | The empty grid always rendered the loading line and there was no timeout; `getUser` failure did not set the picker's error | Loading only while a request can still fill the grid (10 s); a failure or timeout says the profiles could not be loaded and keeps Continue as …; no roster says none were returned | Rendered empty-roster screenshot; 201 checks; timeout path code-reviewed |
| 26 | Playback backpressure (P1) | A full decoder's `EAGAIN` discarded the video packet (and audio packet), losing pictures under 1080p HEVC load | Decoder returns EAGAIN on send | The send result was only logged; no drain-and-retry | Drain and retry the same packet up to 100 times, for video and audio | Build + 7-cycle integration run; no forced-EAGAIN fixture |
| 27 | Playback state (P2) | A failed seek reset the clock to 0 without proving a rewind, and returned before flushing decoders/subtitles | Force `av_seek_frame` to fail on a video-only source | The fallback assumed the restart worked | A verified rewind may reset clock and target; otherwise the target is kept and only the decoders/cues are flushed | Build + tests; no unseekable-source fixture |
| 23 | Diagnostics (P2) | Board revisions could not be tied to a profile without logging the profile id | Read the log after switching profiles | No profile-safe tag existed | `profile_fingerprint` (FNV-1a, 8 hex) and a `board:` line with fingerprint, revision, catalogue/row counts, hidden count and source | `profile_fingerprint_is_stable_and_hides_the_id` |
| 24 | Kids Mode (P1) | Jellyfin's legacy `Approved` certification was unknown, so a restricted profile hid an all-ages film | `rating_age("Approved")` | Not in the all-ages table | `APPROVED` → 0 with `U`; unknown values still fail closed | `all_ages_certifications_are_zero_not_unknown` |
| 25 | HTTP errors (P2) | A source that ignores byte ranges surfaced FFmpeg's "Invalid data found" instead of the reader's "This server doesn't support seeking in the video" | Serve a full 200 to every Range request | The open path reported only FFmpeg's error and discarded the reader's message | Open/stream-info failures prefer the reader's error when it has one | Local server ignoring Range; log shows the reader message |

### What changed, and what did not

The fail-closed rule is intact: an empty certification, `NR`, `Not Rated`,
`Unrated` and values the app cannot interpret are still blocked while an age
limit is on, and the profile's "Unrated titles" switch remains the only way to
allow them. Play Best still refuses an item whose library cannot be proven; it
only stopped refusing every server on the household's behalf. A server-only
title is now gated on the rating the server reported, so a correctly rated
`G`/`TV-Y` title plays while an unrated one is still refused. The play path
also re-checks the chosen copy's rating and its library when the source knows
it, so a rule changed while a screen is open still applies. No new provider,
screen, setting or dependency was added.

### Retest

`cmake --build` with zero warnings, 201 unit checks and 2/2 CTest fixtures after
the last change; `tools/check_version.py` and `tools/check_sources.py` pass with
`VERSION` = 1.9.2.

### Rendered and integration results (Phase 2)

The SIGILL is environmental. This VM's **llvmpipe** (LLVM 20) JIT emits an
instruction the restored Xeon does not support and kills the process right
after "ready", on fresh and pre-existing build trees; Mesa's scalar **softpipe**
renders the same binary correctly, so the app was not weakened for the VM. With
`GALLIUM_DRIVER=softpipe` a scripted session rendered Home, Details, Discover,
Search (empty state and source chips), Settings (rail labels, Switch profile),
the profile picker with Kids' PIN dialog, and the empty-roster state fixed in
row 22. Library was not captured: the attempted navigation landed back on
Search and then on the picker, so no Library screenshot is claimed.

Playback integration used the real FFmpeg player and texture path over HTTP with
byte ranges: H.264 720p 50 s soak with a 30 s seek — first frame 0.05 s, 0
stalls, longest progress gap 0.18 s, seek landed 55 s and reached 80 s, RSS
272 MB; HEVC 1080p 40 s with deliberate network jitter — first frame 1.05 s, 1
progress gap 0.69 s, RSS 353 MB; repeated open/seek/close runs (7 and 4 cycles) — first frame
0.035–0.193 s, 0 failed. A four-way
seek probe (1 → 10 → 5 → 30 s) returned 3.00/12.00/6.98/31.94 s. A 302 redirect source played 3/3 cycles; a server that
ignores Range made the player report the reader's clear message (the wrapper
used for that run stayed alive on its own HTTP server after the player exited,
which is a harness artifact, not a player hang).

### Package

`ps4-1.9.2-preview.8` from `dc4a05f` (run 47487633783) published
`prism-ps4-1.9.2.pkg`: 40,370,176 bytes, SHA256
`a5f81cd36732262003afdcc7c344286419490c30c6fb3d070f6fa47e202af955`. The
run's own published-download verification passed, and an independent download
was hashed against the published `SHA256SUMS.txt`. Preview 7 (`fb134f79…`,
from `c6ad51d`) and Preview 6 (`6655620d…`, from `5a856e5`) are retained for
rollback; Preview 5 (`9dbb11de…`), Preview 4 (`d87dce2f…`), Preview 3
(`4cf1346a…`) and Preview 1 (`d08a1406…`) were also published and superseded;
Preview 2 was cancelled. See [package-history.txt](releases/package-history.txt).

### Phase 3 — five more cycles (Preview 6)

Phase 3 started from `8cbf27c`. Each row below was reproduced before the code
changed; the rendered and endurance evidence follows the table.

| # | Severity | Defect | Reproduction | Root cause | Fix | Verification |
|---|---|---|---|---|---|---|
| 28 | Profile sync (P0) | The demo picker could not switch profiles at all, so no harness could show ordering, names or visibility changing; a second demo profile also shared the owner's Board | Select Alex in the demo picker | `ProfileScreen::activate` called `finish()` for every demo tile, and `Stremio::switch_profile` returned early in demo mode | Demo tiles go through the real busy/switch path; demo profiles get deterministic weights (owner manifest order, Alex reversed with one hidden and one renamed, Kids one visible), and a wrong/missing Kids PIN is refused | Rendered owner Home (4 rows, "Popular - Movie") vs Alex Home (3 rows, "Alex Picks", "Featured - Movie", one hidden); picker shows the Kids PIN dialog and "Wrong PIN"; integration A > B > A, restart-as-child and stale-response-after-logout tests |
| 29 | Kids Mode (P0) | A Stremio library item with no certification stayed hidden for a restricted profile forever, even when the title's meta had a rating | Age limit on, library item with empty certification | Library entries often carry no certification, and nothing ever requested the title's meta unless Details was opened (which the row was already hidden from) | Library sync asks meta for up to 24 unrated items per pass even before an age limit is set, so enabling Kids Mode needs no extra sync; the answer goes into a 256-id FIFO, the item and the policy cache, the rebuilt library map preserves certifications already learned, and transport failures retry; a genuinely unrated title stays unknown and blocked | `stremio_unrated_library_items_get_a_bounded_certification_fetch` (2 requests, PG-13 admitted, unrated refused, rating survives a second refresh); cache eviction test |
| 30 | Settings (P2, preventive) | Row labels and values had no width bound, so a long value could collide with its label; no such row was reproduced with the shipped strings | Review of the row layout at 130 % | Both texts were positioned from measured widths but never ellipsized to a shared budget | Value capped at 46 % of the row and ellipsized; label ellipsized into the remainder | Rendered Settings at 130 % (scrolled, focused UI scale, no overlap or clipping) |
| 31 | Playback endurance (P1) | No new black screen or pause reproduced in ten-minute runs; HEVC under two concurrent software decoders showed 16 stalls and a 1.53 s worst gap | `bench2 endurance <url> 600` on H.264 720p and HEVC 1080p | The HEVC run shared the CPU with a second softpipe renderer and decoder. The logs show no decode/send failure, but this is not a controlled comparison, so software-decoder contention remains the likely explanation rather than a proven root cause | No production change; the local benchmark harness (gitignored QA tools, not shipped) loops playback with a reopen, logs each cycle's RSS and reports first-frame, stalls and longest gap | H.264 600 s: 3 opens, first frame 0.074 s, 6 stalls, 0.751 s longest gap; HEVC 600 s: 7 opens, first frame 1.234 s, 16 stalls, 1.526 s longest gap |
| 32 | Performance (P2) | RSS grew from 159 MB to 244 MB across the H.264 endurance run, which could be a leak | Ten-minute loop, RSS at start/end | The end sample is taken while a decoder and its frame queues are alive; a destroyed player returned memory in a 150 s probe (281 MB after a cycle, 198 MB after teardown) | No leak fix claimed; the harness prints RSS per cycle so a future run can distinguish growth from working-set | 150 s H.264: first frame 0.050 s, 0 stalls, 0.307 s gap, RSS 159 → 198 MB after teardown |
| 33 | Whole-app QA (P1) | Library had never been captured in phase 2 | Rail → Library in the demo session | The earlier script's navigation landed elsewhere; not an app defect | No code change | Rendered Library: All/Continue/Watch later/Favorites/Movies/Series chips, sort controls, three cards, `20 new` badge, progress bars, no clipping |

**Phase 3 scope limits.** The live second-profile catalog defect was not
reproduced against a real account: the account switch path itself was not the
broken part, and the new fake-API tests prove the Board mapping, cache isolation
and stale-response guards, not a household's server-side data. The demo
switching is a harness proof. PIN-protected approved titles and per-library
unrated permission asked for in the brief were **not implemented**; the global
\"Unrated titles\" switch remains the only way a restricted profile admits
unrated content.

**Phase 3 rendered results.** Under Mesa softpipe, scripted sessions captured
Library, Settings at the default and 130 % scales, the profile picker with the
Kids PIN dialog and its "Wrong PIN" error, owner Home scrolled to the catalogue
rows, and Alex Home scrolled to the renamed "Alex Picks" row. The demo roster's
Kids PIN is `1234`; the picker accepts it only for the Kids tile. The Alex run's
Board log shows 8 catalogues, 3 rows and 1 hidden; the owner shows 4 rows and 0
hidden. Two profile-switch runs were repeated to confirm the row difference was
not a frame caught mid-transition.

**Phase 3 endurance.** The benchmark harness itself lives in the gitignored
`.qa-tools/`, so these numbers are the record rather than a repo-runnable
benchmark. The fixtures are looped at end of stream, so the runs
also measure repeated open/close transitions rather than one continuous
200-second file: H.264 720p 600 s, HEVC 1080p 600 s, both over HTTP with byte
ranges and a mid-stream seek. The H.264 run had a 0.074 s average first frame
and no failure; the HEVC run decoded only ~1500 frames in ten minutes while
sharing the CPU, which is a software-decoder contention result, not a console
prediction. The 130 % Settings render and Library render are in the phase-3
artefact set; no PS4 frame-rate claim is made from either.

### Not verified in 1.9.2 (updated after phase 3)

- No PS4 hardware: decoder behaviour, AvPlayer, HDMI, controller and sustained
  console playback are owner tests.
- No real Stremio account or Jellyfin server: profile switching is exercised by
  the demo roster and the fake API, not a live account. Kids Mode's
  certification retrieval is tested against fake meta responses.
- No live Jellyfin proof: the resolver copies the series' library and rating
  onto an episode whose own `OfficialRating` is empty before the policy check,
  and the series page is gated on the series rating. That fallback is
  code-reviewed and unit-covered only; no real server was run to show how it
  reports inherited ratings.
- No live Kids Mode session on a real account: PIN protection and visibility
  rules are tested, but a household's actual library was not available.
- No continuous ten-minute single file: the endurance fixture is looped, so
  transitions are included and the longest continuous segment is the fixture
  length. HEVC numbers are from concurrent software decoding, not hardware.
- No HTTP timeout or automatic source fallback run: redirects, byte ranges,
  wrong offsets, ignored ranges and denied ranges are covered; a stalled server
  and play-best fallback were not exercised in this pass.
- No end-to-end audio-device run: the clock rule is unit-tested; the resampler
  rebuild compiles but was not heard.

---

The 1.9.1 pass below is kept as history.

## 1.9.1 — QA report

The 1.9.1 pass was a quality-control release: no new providers, no player
rewrite, no feature expansion. It compared the playback path against 1.9.0 and
1.8.17, fixed the reported hardware bugs, and put regression coverage around
what could break silently.

Everything below was run on the desktop build. Nothing here is a claim about a
PS4 console; the gaps are listed in [Not verified](#not-verified).

- **Baseline:** 1.9.0 Preview 2 (`c757426`).
- **Compared:** 1.8.17 (`b89ee73`), 1.9.0 (`c757426`), the 1.9.1 playback change
  (`cbd7968`) and the audit fixes (`07aa89c`). `bfe7fb2` is a later refactor
  that renders byte-identical frames and was not benchmarked.
- **Environment:** Ubuntu 24.04 x86-64, SDL2 2.30, Mesa 25.2 (llvmpipe),
  960x540 window, software GLES, FFmpeg 60.31.
- **Fixtures:** local H.264 720p/90 MB (`sustained.mp4`), HEVC 1080p/88 MB
  (`jitter-hevc.mp4`), served over HTTP with byte ranges.

## Playback performance (P0)

A harness opens a real stream through `video_ffmpeg`, presents every decoded
frame and reports first-frame latency, playback position, progress stalls,
longest gap between progress updates, 95th-percentile frame time and RSS. Each
build played the same 70-second stream on the same machine:

| Build | First frame | Position at 70 s | Stalls | Longest gap | Frame p95 | RSS at 10 s → end |
|---|---|---|---|---|---|---|
| 1.9.0 (`c757426`) | 0.064 s | 70.44 s | 0 | 0.158 s | 16.9 ms | 219.9 → 226.4 MiB |
| 1.9.1 (`cbd7968`) | 0.094 s | 70.41 s | 0 | 0.034 s | 16.9 ms | 216.6 → 225.7 MiB |
| 1.8.17 (`b89ee73`)* | 0.147 s | 70.03 s | 0 | 0.107 s | 27.5 ms | 217.3 → 226.7 MiB |

Both 1.9.x builds decode in real time: the position tracks wall clock within
0.5 s over 70 s and neither stalls. Frame time is identical (the software
renderer, not the player, sets the floor). 1.9.1's longest progress gap is 4.6
times shorter in this trial; that figure is jitter-sensitive and should be read
as "no regression", not as a speed-up. Memory growth is comparable (6.5 vs
9.1 MiB over the minute, peak 2.6 MiB lower on 1.9.1). The 30 ms first-frame
difference is inside run-to-run noise.

\* The 1.8.17 row is an earlier trial from the same harness and fixture, run on a
machine that was also doing other work (its frame p95 is 10 ms worse for that
reason). Use its stall and position figures, not its timing.

What changed in the playback path:

- Board, catalogue and artwork work is suspended for the whole playback lease,
  not just for Stremio playback; the lease is nested so a second begin does not
  end the first (epoch guards unchanged).
- Play Best skips a source that recently failed and only records success after
  a verified picture. A watchdog failure supersedes an earlier success, and
  when every candidate recently failed it says so instead of relaunching a dead
  link.
- The player reports upload count, skipped late frames and clock-vs-picture
  drift in the FFmpeg diagnostics, behind a read-only Square overlay. This is
  the evidence a hardware run needs; it changes no timing.

Not changed: watchdog thresholds, the 96 MiB artwork budget, decoder thread
choice, buffering policy. No measurement justified touching them.

## Stress matrix (P4)

| Case | Result |
|---|---|
| H.264 720p, 70 s, seek to 65 s at half time | 0 stalls, longest gap 0.079 s, position 100.03 s after the 70 s window, frame p95 17.0 ms, RSS 229 MiB |
| H.264 720p, five open/close cycles (0, 5, 10, 15, 20 s offsets) | first frame 0.072–0.290 s, 0 stalls in every cycle, RSS 218 → 223 MiB with a 228 MiB peak; no monotonic climb across the five opens |
| HEVC 1080p, 60 s | opened in 1.0 s, 0 stalls, position 58.82 s, longest gap 0.050 s, frame p95 17.4 ms, 1200 texture uploads with 0 failures, RSS 301 MiB |
| H.264 720p over a jittered server (8–40 ms sleep per 64 KiB) | 0 stalls, position 59.05 s of 60, longest gap 0.073 s, frame p95 17.0 ms, RSS 224 MiB |

The jitter server delivers roughly 1.6–8 MB/s with continuous variance, so the
range reader spends the whole run chasing the buffer; playback still tracked
the clock. The HEVC run shows the decoder's larger working set (≈300 MiB) but
no drift and no failed uploads.

Not exercised: subtitle rendering during playback (the subtitle parser is unit
tested, but no rendered subtitle run), a large populated catalogue in the UI, a
network drop and reconnect mid-stream, and DVD/AVI or 4K/60 fps fixtures.

## Account and catalogue sync (P1)

The report was "a second Stremio account does not get its categories/rows". The
login and profile identity path was traced end to end: account session, profile
id, add-on manifests, Board order and visibility, per-profile settings, cache
keys and refresh. Two distinct accounts with different catalogues were exercised
through the Stremio facade with different Board payloads.

One real defect was found and fixed: a Board payload that arrives *after* cached
rows were built (a fresh login, an account switch, or a remote Board reset) left
the previous ordering and visibility in place, so the second account could show
the first account's rows. A live Board reset now clears the obsolete cached
ordering and visibility before the new rows are built, and per-profile settings
are keyed by the active profile so they cannot cross accounts.

The user-side cause is still **unconfirmed**: without the tester's account there
is no way to prove their specific case was this cache path rather than, for
example, an add-on missing from the second account's manifest. What is now
guaranteed is that a Board answer replaces stale state instead of being merged
into it, and that switching profiles re-reads the per-profile settings.

## Hardware bug fixes (P2)

**Jellyfin backdrops.** Every browse and metadata request now asks for
`EnableImageTypes=Primary,Backdrop` (`items`, `latest`, `resume`, `episodes`,
`item`, `search`, `provider_lookup`), so Jellyfin returns
`BackdropImageTags`. The server home and the poster grid draw the focused
item's wide artwork through its connection headers instead of the empty native
backdrop. Unit tests assert every path, and the live client checks the returned
tag against the mock server.

**Screensavers.** Inactivity is wall-clock (`idle_seconds(now, last_activity)`),
not accumulated frame time, so a stalled or slow frame no longer postpones the
screensaver. Activation is one pure `should_activate()` covering the timeout,
the splash gate, the paused-video rule and the disabled mode; it is gated on an
actually paused player, not on Stremio's `playing()` flag, so a native Jellyfin
video blocks it too. All seven modes draw and the first wake press is consumed.
Rendered check: with Light selected, Black screen writes 518,400 pixels of
exactly `#000000` (it used to paint the light canvas colour).

**Library.** The title, the type chips and the sort control are three separate
rows, the grid starts below them, and the chip row windows by whole chips. At
130 % UI scale the header no longer overlaps the grid.

**Search keyboard.** Circle closes the controller keyboard, keeps the typed
query, runs the search and then returns focus to the search field; the next
Circle reaches the rail. Password and address fields keep Circle as backspace.

**Recently Added.** Uses Jellyfin `DateCreated` or Stremio `_ctime` only;
`_mtime` (which moves on every progress write) is never an addition date.
Entries without a date are omitted, the row sorts newest first and deduplicates
by id.

**Themes.** Stock, Light, Dark and Purple Nebula are four palettes over the same
mutable tokens; Settings → Appearance · Theme applies and saves on Left/Right
and Cross restores Stock. The choice persists in `theme.txt`. Every palette is
now checked for WCAG AA contrast on body, muted, primary, accent, warning and
error roles by `tests/test_theme.cpp`.

**Server categories.** The server screen used to stop drawing at the first chip
that did not fit and never scrolled, so with many libraries the focused category
could be off-screen. It now windows by whole chips (`src/ui/chip_window.h`,
unit-tested), and the labels are measured once per library list and UI scale
rather than every frame. Rendered check: nine libraries at 130 % scale, focus
moved to the ninth — the row scrolled to `Movies … Foreign` with the focused
pill fully visible and nothing clipped. A server that renamed its three
libraries without changing how many there are was reproduced too: after a
refresh the chips and the row title showed the new names instead of the old
labels.

## Regression coverage added

| Area | Test |
|---|---|
| Screensaver timing and gating | `tests/test_screensaver.cpp` (monotonic idle, every boundary, paused video) |
| Theme round-trip and contrast | `tests/test_theme.cpp` (new) |
| Chip-row windowing | `tests/test_chip_window.cpp` (new) |
| Jellyfin artwork request on every path | `tests/test_providers.cpp` |
| `_ctime` vs `_mtime` | `tests/test_models.cpp` |
| Play Best failure memory | `tests/test_stream_selection.cpp` |
| Board reset and profile cache | `tests/test_stremio.cpp` |

`stremio_ps4_tests`: **182 checks, 0 failed**. `ctest`: 2/2. Live HTTP client
against two local Jellyfin mocks: `PASS (0 failures)`. Desktop build: zero
warnings. `tools/check_version.py`, `tools/check_sources.py` and
`git diff --check` pass.

## Delivery

Two 1.9.1 previews were published from this pass; the checksum record lives in
[`releases/package-history.txt`](releases/package-history.txt) and the package
table in [`../HANDOFF.md`](../HANDOFF.md). Preview 1 (`83a8cba`) was superseded
within the hour by Preview 2 (`07aa89c`), which carries the audit fixes and the
corrected release note. Both are 40,304,640 bytes with APP_VER `01.09` and title
`PRSM00001`. Two later commits are in neither package: `bfe7fb2` caches the
chip layout (its rendered frame is byte-identical) and `38b3653` moves that
cache's invalidation to the library callback after a same-count rename was
reproduced as stale. Because the package measures every frame, neither commit
changes what it does.

CI builds and validates the package with `PkgTool.Core pkg_validate` before
publishing; each release job re-checks the public download against its checksum.

## Not verified

- Any PS4 hardware behaviour: controller input, HDMI output, AvPlayer, thermal
  and sustained console performance, install on firmware. The owner tests these.
- A real Jellyfin server: everything here uses the repository's mock. HTTPS,
  self-signed certificates, a slow server and a large real library are untested.
- The tester's second Stremio account. The cache-reset fix addresses a defect
  that can produce the reported symptom; it is not proof of their root cause.
- The stress cases listed as not exercised above: rendered subtitles, a large
  populated catalogue in the UI, a mid-stream network drop, and DVD/AVI or
  4K/60 fps fixtures.
- YouTube or any other provider work: out of scope for this pass.
- The desktop numbers use llvmpipe software rendering at 960x540. They compare
  builds to each other; they are not a frame-rate prediction for the console.
