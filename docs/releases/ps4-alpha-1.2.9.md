# Prism Alpha 1.2.9 (ps4-alpha-1.2.9), actions everywhere

[Download prism-ps4-alpha-1.2.9.pkg](https://github.com/kidseib/Stremio-PS4-ERROR/releases/download/ps4-alpha-1.2.9/prism-ps4-alpha-1.2.9.pkg)

Alpha 1.2.9 closes the last gap in the universal Triangle menu: the dedicated
server browser and its episode list now use the same actions as Home, Discover,
Search, Library, View All and Details.

## Server browser

- Triangle on a server card opens the universal action menu: Play Best, Watch
  Later, Favorites, Library, Remove from Continue Watching, Mark Watched, View
  Details and View All Sources.
- Triangle on an episode opens the same menu for its series, with that episode
  as the playback source.
- Refresh moves to Square on both the server home and the episode list. Nothing
  is lost; the action moved to a free key.
- Provider cards now carry their IMDb id, provider id, item id, library id,
  rating, resume position and overview into the shared card model. Collection
  entries, watched sync, favourite sync and universal Details therefore work
  from the server browser without a special case.
- Adding a title from the server browser updates its card and every collection
  screen immediately, and survives restart in the active profile.

## Tests

Desktop host, not a console:

- 236 unit checks, 0 failed; `ctest` 2/2 passed.
- Rendered the server home at 1920x1080 and opened Triangle: all eight actions
  fit without clipping.
- Chose Add to Watch Later: the toast appeared, the Dune card gained its `Later`
  badge, and the collection file gained the title under the active profile.
- Chose View Details: the universal Details screen opened with both mock servers
  under Sources, the server synopsis and the server resume position.
- Pressed Play Best on the server browser path and opened a real H.264/AAC mock
  clip through the range reader.
- No physical PS4 verification. The owner handles console testing.

## Remaining limitations

- Plex, Emby and YouTube are pipeline entries only.
- The episode-list action menu targets the series for Details; the selected
  episode is the playback source, not a separate episode details page.
- Kids Mode still uses ratings and library allowlists, not per-title approvals.
- Console-side quick actions, sustained playback and controller focus still need
  physical testing.

## Physical PS4 tests recommended

1. Open a server from Discover, press Triangle on a film, and add it to Watch
   Later. Confirm the badge appears and the title is still saved after restart.
2. Press Triangle on an episode and choose Play Best. Confirm the selected
   episode plays, not the first episode of the show.
3. Press Triangle on the server home and choose View Details. Confirm both
   servers appear under Sources and the synopsis matches the server.
4. Use Square to refresh the server home and the episode list.
