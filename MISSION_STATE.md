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

## Active work
- Cycle 1: content identity in the shared resolver.

## Next
- Playback/audio decoder lifecycle.
- Jellyfin negotiation and HLS transport.
- Autoplay next episode.
- Screen-by-screen provider matrix.
- Collections, profiles, performance, UI, failure injection.

## Release
- Tag `ps4-alpha-1.2.3`, package `prism-ps4-alpha-1.2.3.pkg`.
