# Prism Alpha 1.2.7 (ps4-alpha-1.2.7), Discover blending and merged-card actions

[Download prism-ps4-alpha-1.2.7.pkg](https://github.com/kidseib/Stremio-PS4-ERROR/releases/download/ps4-alpha-1.2.7/prism-ps4-alpha-1.2.7.pkg)
(41,746,432 bytes, SHA256 `828c26d1dd590105d388d517a1868a1c6c00abe3fe5c8c203f8bea365bdb0942`).

Alpha 1.2.7 closes the last provider gap on Discover and fixes a collection-sync
case introduced by merging server sources into Stremio cards. Alpha 1.2.2 was
published earlier; this is the next unused public alpha after 1.2.6.

## Discover is one grid

- Native server titles are no longer hidden when Stremio has the same film or
  show. The Stremio catalogue card stays in its original order and carries the
  server copy as an additional source.
- Server copies are merged with each other by IMDb, TMDB or TVDB id first, then
  by exact title, type and year. A missing year never matches, so remakes and
  unrelated titles are not combined.
- A title that exists only on a server still appears as a normal Discover card
  and opens the universal Details screen.
- The card source list, Play Best and the source picker see every merged copy.
- Stremio cards now carry their IMDb id, so the same title from an add-on and a
  server deduplicates without relying on title text alone.

## Collection actions

- Mark Watched on a merged movie card now updates both the Stremio watched flag
  and each server's played state. A server-only local id is never sent to
  Stremio.
- Watch Later, Favorites, Library, Remove from Continue Watching and View All
  Sources keep using the shared quick menu on every screen.

## Provider status by screen

| Screen | Stremio | Jellyfin |
|---|---|---|
| Home shelves | Merged | Merged |
| Discover | Stremio catalogs | Merged into the same grid, plus server shortcuts |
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

- 236 unit checks, 0 failed; `ctest` 2/2 passed.
- Rendered Discover at 1920x1080 under Xvfb with a demo Stremio session and a
  live mock Jellyfin server. The server-only title and the Stremio catalogue
  shared one grid without duplicate cards.
- Release run [47611637384](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47611637384)
  built and validated the package from `e853bfa`, published it, and re-checked
  the public download. An independent download matched `SHA256SUMS.txt`.
- No physical PS4 verification. The owner handles console testing.

## Remaining limitations

- Plex, Emby and YouTube are pipeline entries only. `docs/PROVIDER_PIPELINE.md`
  records the adapter contract and the PlayTubePS4 data-layer option; no new
  provider is enabled in this release.
- Discover blends each server's latest titles, not every server library page.
  The full library remains available from the server shortcut.
- Kids Mode does not yet have per-title parent approvals; it uses ratings and
  library allowlists.
- Sustained playback, console-side collection sync and controller navigation
  still need physical testing.

## Physical PS4 tests recommended

1. Open Discover with Stremio and one server connected. Confirm a title held by
   both appears once, with the server listed under its sources.
2. Open a server-only Discover card and confirm the universal Details screen
   shows its synopsis and resume position.
3. Press Triangle on a merged movie card, choose Mark Watched, restart Prism and
   confirm the state remains on both services.
4. Play Best a merged title and confirm the selected copy is playable; if it
   fails, confirm Prism tries the other copy before showing an error.
