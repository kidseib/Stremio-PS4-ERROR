# Prism 1.9.11 — Alpha 1.2.12

Public test build focused on playback lifecycle. Based on the previously validated Alpha 1.2.11 and the playback changes in PR #1.

## Changes

- Improved automatic next-episode selection across Stremio and supported native servers; exact episode ID takes precedence over saved progress.
- Screensaver idle time excludes active playback and pending source negotiation; waking consumes held button repeats.
- Play Best waits for all source-resolution paths and avoids stale responses.
- Correct per-episode resume offsets and confirmed source matching; no silent fallback to the previous episode.
- Bounded autoplay navigation and catalog-suspension leases during player transitions.
- Fixed YouTube resolver callback retention and history attribution.

## Testing requested

On a GoldHEN PS4, let an episode end without touching the controller, test slow sources and the last episode, pause until the screensaver starts, and test switching episodes manually. Repeat with Stremio and native servers. Report title, provider, steps, firmware, and exact error; attach sanitized diagnostics if available.

This is an Alpha test build. Desktop and package validation do not replace physical console testing. YouTube account linking is not included; the supported OAuth design is documented separately.

## Rollback

Keep Alpha 1.2.11 available. This patch retains APP_VER 01.09 and the existing Prism title ID; use Package Installer to reinstall over the same title. Keep your existing data and settings.
