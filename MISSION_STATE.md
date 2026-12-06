# Mission state — Prism Alpha 1.2.3 bug hunt

Updated: 2026-12-05

## Goal
Find and fix reliability defects across identity, playback, Jellyfin
compatibility, autoplay, unification, collections, profiles, performance,
controller UI and failure recovery. Publish Alpha 1.2.3 after PS4 build,
package validation and regression tests.

## Baseline
- HEAD at mission start: `bf8ba72` (Alpha 1.2.2).
- Desktop build and 217 unit checks green before changes.
- No physical PS4 access in this environment.

## Completed
- Cycle 1: content identity in the shared resolver.
- Cycle 2: Jellyfin negotiation, codec policy and HLS transport.
- Cycle 3: cross-provider saved titles.
- Cycle 4: universal next-episode autoplay.
- Cycle 5: same-server copy/transcode fallback after a failed source.
- Cycle 6: provider-neutral Play Best with multi-server support.
- Regression suite: 225 unit checks, 0 failed; CTest 2/2.

## Next
- Screen-by-screen provider matrix on hardware.
- Profiles, performance, rendered UI and failure injection on a desktop display.
- Physical PS4 playback validation by the owner.

## Release
- Tag `ps4-alpha-1.2.3`, package `prism-ps4-alpha-1.2.3.pkg`.
