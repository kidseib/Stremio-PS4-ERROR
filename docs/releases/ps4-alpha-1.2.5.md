# Prism Alpha 1.2.5

[Download prism-ps4-alpha-1.2.5.pkg](https://github.com/kidseib/Stremio-PS4-ERROR/releases/download/ps4-alpha-1.2.5/prism-ps4-alpha-1.2.5.pkg)

(41,680,896 bytes, SHA256 `26d4293f47355c84bddab476c9846f7b18e91cd9ce6397bfbb38b9fbc1306f23`).

Alpha 1.2.5 is a collection-parity and universal-Details pass. It keeps the
provider-neutral Play Best work from 1.2.4 and closes gaps where a saved or
watched title could drift away from the service that owns it.

## Collections

- Favorites synchronize with Jellyfin's per-item favourite flag.
- The universal Library action synchronizes with Stremio's own library when the
  title has a Stremio route and the account is signed in.
- Universal Details stores native provider and item routing in every collection
  write, so server-only titles can reopen after a restart.
- Card quick actions keep a native copy on merged cards.
- Details adds `Remove progress`, completing the required collection actions.

## Kids Mode

- Saved collections use the remembered certification for a meta id. A saved
  title with an empty stored rating no longer bypasses an age limit.

## UI and controls

- A title-only server match focuses `Sources` instead of `Watch later`.
- All seven Details actions fit at 1920x1080.
- The footer's Triangle hint now says `Play Best`, matching the handler.

## Provider status by screen

| Screen | Stremio | Jellyfin |
|---|---|---|
| Home shelves | Merged | Merged |
| Discover | Stremio catalogs | Server shortcuts |
| Search | Merged results | Merged results |
| Library | Stremio library | Server libraries |
| Continue Watching | Merged | Merged |
| Watch Later / Favorites | Prism collections | Prism collections + server favourite sync |
| Recently Added | Merged | Merged |
| Movie / series details | Universal | Universal |
| Seasons and episodes | Stremio order | Server order |
| Playback sources | Add-on streams | Direct, remux and HTTPS HLS transcode |

## Tests

Desktop host, not a console:

- 232 unit checks, 0 failed; `ctest` 2/2 passed.
- Desktop build clean.
- Rendered Details at 1920x1080 under Xvfb.
- Release run [47594725407](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47594725407) built and validated the PS4 package, including the published-download check.
- No physical PS4 verification. The owner handles console testing.

## Remaining limitations

- Discover's main grid is not yet blended with native server catalogs.
- Plex, Emby and YouTube are pipeline entries only.
- Sustained playback and console-side collection sync need physical testing.

## Physical PS4 tests recommended

1. Toggle a Jellyfin favourite and confirm it changes on the server.
2. Toggle a Stremio Library title and confirm it changes in Stremio.
3. Restart and reopen a saved server-only title.
4. Remove a title from Continue Watching with `Remove progress`.
5. Confirm a saved mature title stays hidden in a Kids profile.
