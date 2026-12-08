# Prism Alpha 1.2.15, YouTube account setup

Internal package version 1.9.12. Public channel Alpha 1.2.15.

## YouTube account linking

- Pressing Cross on YouTube with no OAuth client now opens a two-step setup:
  enter the Google TV/limited-input client ID, then its client secret. Prism
  saves `youtube_oauth_client.json` in the Prism data folder and starts the
  device flow immediately.
- The setup is also available when `youtube_oauth_client.json` is placed in
  `/data/prism_ps4/` or at the root of a USB drive. Prism copies a USB file into
  the data folder.
- Google `installed`, `web` and flat `client_id`/`client_secret` JSON shapes are
  accepted. Surrounding whitespace is trimmed before validation.
- The device flow still uses the official read-only `youtube.readonly` scope.
  Tokens remain session-only and are revoked on sign-out.

Google does not permit anonymous device sign-in. A Google Cloud OAuth client
for TVs and limited-input devices is still required; Prism now guides the
one-time setup instead of requiring an FTP copy and restart.

## Verified

- 293 unit checks, 0 failed; CTest 3/3.
- Rendered the YouTube account screen and the new client-ID keyboard screen at
  130% UI scale.
- PS4 package built in GitHub Actions and passed `PkgTool.Core pkg_validate`
  and the title/content ID checks.

## Known limitations

- No physical PS4 verification is claimed. The owner handles console testing.
- A real Google account sign-in has not been exercised from this environment
  because it needs the owner's Google Cloud OAuth client and account approval.
- Account video playback remains read-only metadata; public YouTube search and
  playback are unchanged.
