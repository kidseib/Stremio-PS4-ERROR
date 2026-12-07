# Playback lifecycle checkpoint (2026-12-07)

Branch: `codex/playback-lifecycle`, based on main at `1cba400` (Alpha 1.2.11).
This is a development candidate, not a release. No VERSION change or installable
PKG is included. Keep main and existing agent branches intact.

## Implemented

- Explicit next-episode IDs take priority over library resume IDs. Namespaced
  video IDs are parsed safely; a stored seek position only transfers to the
  same episode.
- Play Best waits for metadata, add-on streams, native resolver, direct native
  item lookup, and native episode enumeration. Asynchronous callbacks update
  state rather than opening a player from a covered Details screen. Back can
  cancel intent. Per-request generations reject obsolete stream results even
  when a user selects A -> B -> A.
- The screensaver's idle clock excludes playback, buffering and pending
  autoplay/source negotiation. Pausing starts a fresh timeout; an active
  overlay is dismissed automatically when playback starts. Wake presses and
  their repeats are consumed until release.
- Confirmed previous-episode mappings resolve the exact requested episode in
  their series; a missing episode never silently substitutes the previous one.
  The next native episode's provider/item ID is retained as a direct option.
- Completed native shows exit; failed continuation leaves an actionable error.
- Autoplay replaces the prior Details page as well as the completed player,
  preserving surrounding navigation and bounding stack depth. Overlapping
  player instances hold separate catalog-suspension leases. Starting another
  Stremio episode clears the previous episode's seek offset on its first
  progress report.
- YouTube Details playback is identified as YouTube, not as Stremio history.
  YouTube profile attempt and Stremio metadata retry callbacks no longer own
  themselves indefinitely.

## Validation

Fresh native C++17 build of the CMake unit target's sources except
`tests/test_bidi.cpp` and `src/render/bidi.cpp`: **266 tests, 0 failed checks**.
Tests use the existing fake platform/HTTP layer and temporary opaque graphics
type declarations, because this workspace lacks GLES2/FreeType/HarfBuzz headers
and CMake. No rendering or graphics implementation was stubbed into the repo.
C++17 syntax-only checks passed for main, Details, Player, provider play and
media resolver. `python3 tools/check_sources.py` and `git diff --check` passed.

## Hardware acceptance gate (not tested here)

On PS4 GoldHEN, with an accelerated screensaver timeout if available:

1. Play a series episode longer than the configured timeout; let it reach
   natural EOF without touching the controller. The next episode should launch
   exactly once, with correct title/episode and no saver overlay.
2. Repeat with a Stremio series, native server series, merged series, a slow
   server, and a missing next episode. Select a different episode manually and
   verify the previous episode does not play or transfer its resume offset.
3. Pause playback; verify a full timeout before the saver, and that a held
   wake button does not resume or seek. Resume with a new press.
4. Back out during next-source lookup; no player should appear afterward.
5. Play the final episode; return to browsing without an indefinite ended player.
6. Search/play a YouTube video; verify the Stremio library hasn't gained a
   YouTube entry. Repeat multiple times and watch memory.
7. Binge-watch across several episodes and confirm returning to the previous
   browse screen does not require dismissing one Details page per episode.

## Remaining

The full desktop and PS4 package builds, real playback and long-duration tests
must pass before a release. YouTube account linking/sync is not implemented;
design it separately using authorized OAuth and supported YouTube API scopes,
not account cookies, app impersonation or hard-coded secrets. See `YOUTUBE_ACCOUNT_SYNC_DESIGN.md` for the verified OAuth design.
Also remaining: formal cancellation of
all provider requests, persistent local YouTube progress/queue design, UI-level
automated end-to-end fixtures, and other roadmap phases. No version stamp was
changed so this work can be integrated with the owner's release process.
