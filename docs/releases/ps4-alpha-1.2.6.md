# Prism Alpha 1.2.6

[Download prism-ps4-alpha-1.2.6.pkg](https://github.com/kidseib/Stremio-PS4-ERROR/releases/download/ps4-alpha-1.2.6/prism-ps4-alpha-1.2.6.pkg)

(41,680,896 bytes, SHA256 `cb85782cf7f17b71fc615a28b037dc428fc4e83a78efa70c918a2b4958862b9c`).

Alpha 1.2.6 closes two universal-action gaps found while rendering the 1.2.5
collection work at 1920x1080.

## Quick actions

- Every View All screen now opens the shared Triangle card menu: Continue
  Watching, Movies, Shows, Recently Added, Watch Later and Favorites.
- Actions use the same path as Home, Discover, Library and Details.
- Removing a title from Watch Later or Favorites re-reads the collection and
  removes the card at once.
- The shared menu is positioned against the real 1920x1080 surface. It previously
  ran past the right edge at the console UI scale.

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
- Rendered Continue Watching at 1920x1080 and exercised the Triangle menu.
- Release run [47596416357](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47596416357) built and validated the package and re-checked the public download.
- No physical PS4 verification. The owner handles console testing.

## Remaining limitations

- Discover's main grid is not yet blended with native server catalogs.
- Plex, Emby and YouTube are pipeline entries only.
- Sustained playback and console-side collection sync need physical testing.

## Physical PS4 tests recommended

1. Open Continue Watching through View all and press Triangle; confirm the menu
   fits and every action is reachable.
2. Remove a title from Watch Later while viewing Watch Later; confirm it
   disappears immediately.
3. Repeat the menu on Discover and Library at the console's UI scale.
4. Confirm a saved server-only title still reopens after a restart.
