# Prism Alpha 1.2.8 (ps4-alpha-1.2.8), provider refresh and universal details polish

[Download prism-ps4-alpha-1.2.8.pkg](https://github.com/kidseib/Stremio-PS4-ERROR/releases/download/ps4-alpha-1.2.8/prism-ps4-alpha-1.2.8.pkg)

Alpha 1.2.8 follows the Discover blending pass with fixes found while rendering
the two-server fixture at 1920x1080 and opening a real H.264 source.

## Provider refresh

- Removing, disabling or renaming a server now refreshes Discover instead of
  leaving that server's cards in the grid until restart. The refresh signature
  covers the policy fingerprint and each eligible connection's identity.
- Two servers can use the same local item id. Discover focus and selection now
  include the provider id, so two different titles called `7` stay apart.

## Universal details

- A server-only title no longer shows `Couldn't load details: No add-on can
  show details for this title`. That message is reserved for a title with no
  server source and no Stremio metadata.
- A server title now shows its server synopsis when Stremio has no metadata.
- Mark Watched on a merged title opened from Details now updates the Stremio
  flag as well as every server copy. The old provider guard skipped Stremio when
  the card had a server source. Only a valid IMDb id is sent.
- Discover cards that carry more than one server copy show a `2 sources` badge
  (or the matching count) without overwriting a Stremio new-episode badge.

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
- Rendered Discover at 1920x1080 with two live mock Jellyfin servers carrying
  the same library. Each title appeared once with a `2 sources` badge.
- Opened a server-only title's universal Details screen: no false add-on error,
  both servers listed under Sources, and server synopsis where the fixture had
  one.
- Pressed Play Best on Dune: Part Two. The player opened the mock's H.264/AAC
  clip through the real range reader, resumed from the server position, played,
  and returned to Details without a crash.
- The release workflow builds and validates the PS4 package and re-checks the
  public download.
- Published package: `prism-ps4-alpha-1.2.8.pkg`, 41,746,432 bytes, SHA256
  `f2a511073c268a321ab6eb5a64f2c22132627a1c417b11705207395fa19e548d`.
  Downloaded again after publication; `sha256sum -c SHA256SUMS.txt` passed.
- No physical PS4 verification. The owner handles console testing.

## Remaining limitations

- Plex, Emby and YouTube are pipeline entries only. PlayTubePS4 remains the
  reference for a future YouTube provider; no new provider is enabled.
- Play Best ranks native copies from metadata and resume state before playback
  negotiation. An AV1-only copy can be chosen first; Prism refuses direct AV1
  playback and falls back, but a pre-play compatibility probe is not yet done.
- Discover blends each server's latest titles, not every server library page.
- Kids Mode still uses ratings and library allowlists, not per-title approvals.
- Sustained playback and console-side collection sync need physical testing.

## Physical PS4 tests recommended

1. Connect two servers that hold the same film. Confirm Discover shows one card
   with `2 sources`, and Details lists both servers.
2. Remove one server from Connected services. Return to Discover and confirm its
   cards are gone without restarting Prism.
3. Open a server-only title with no Stremio metadata. Confirm the synopsis comes
   from the server and no add-on error is shown.
4. Mark Watched on a merged movie, restart, and confirm Stremio and both servers
   agree.
5. Play Best the merged title and confirm the chosen copy plays; then repeat with
   an AV1-only copy and confirm Prism refuses direct AV1 and offers another
   source.
