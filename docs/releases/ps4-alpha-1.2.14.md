# Prism Alpha 1.2.14, UI scale and playback QA

Internal package version 1.9.12. Public channel Alpha 1.2.14.

## Fixed

- Details action row no longer runs off-screen at the 130% UI scale. All seven
  actions fit at 100% and 130%: Play Best, Sources, Watch later, Favorite,
  Library, Watched and Remove progress.
- YouTube account page status, page hints and controller footer stay on-screen
  at 130%. The signed-in list shows only the rows that fit and scrolls with the
  selection.
- Fixed the PS4-only AvPlayer diagnostics log call that passed atomics to a
  variadic logger, which stopped the PS4 package build.

## Verified

- Desktop build and unit tests: 292 checks, 0 failed; CTest 3/3.
- Rendered UI checks at 100% and 130% for Details, YouTube account, Connected
  Services, Settings, Plex sign-in and Jellyfin add-server screens.
- Desktop playback against a local HTTP-range fixture (1280x720 H.264/AAC,
  60 s): open, decode, seek, pause/resume, Stats for nerds pages and
  end-of-episode auto-advance. No crash.
- PS4 package built in GitHub Actions with the pinned OpenOrbis toolchain and
  passed `PkgTool.Core pkg_validate` and the title/content ID checks.

## Known limitations

- No physical PS4 verification is claimed. The owner handles console testing.
- YouTube account linking still needs a Google TV OAuth client file named
  `youtube_oauth_client.json` in the Prism data folder. Guest YouTube search
  and playback work without it.
- Headless desktop playback needs `SDL_AUDIODRIVER=dummy`; without an audio
  device the player reports a failed audio open.

## Install

1. Copy the `.pkg` to the root of a USB drive as `prism-ps4.pkg` (FAT32, exFAT).
2. On the PS4, enable GoldHEN and open Settings → Debug Settings → Game →
   Package Installer.
3. Install, then launch Prism from the home screen.

Keep the previous package available for rollback.
