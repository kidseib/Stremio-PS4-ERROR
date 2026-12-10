# Artwork: where every picture comes from

One module, `src/net/artwork.cpp`, decides which picture a screen shows. The PC
and PS4 builds compile the same file, so there is no second path.

## What each screen does

| Screen | Picture source | When there is no picture |
|---|---|---|
| Home rows | the card's fallback chain (below) | generated tile: initials on a title-stable colour |
| Home hero | the focused title's backdrop | a poster-shaped tile at the right of the hero |
| Library grid | poster sizes, then the chain | generated tile |
| Search results | the server's poster at 960 then 480, then the chain | generated tile |
| Details (add-on) | poster/backdrop from the meta answer, then the chain | poster-shaped tile beside the text |
| Details (a server) | the server's backdrop or poster, then the chain | poster-shaped tile beside the text |
| View All | the group's poster, then its backdrop, then the chain | generated tile |
| Player | none, on purpose: it releases the art textures before playback so the console can decode video | title text on the theme background while the stream opens |

All cards draw the generated tile as soon as they are visible, so a picture
never pops in from a black box; the tile is replaced when the real picture
arrives.

## The fallback order

1. the item's own poster, at the sizes the source offers, largest first
   (Jellyfin `maxWidth` 960 then 480; Metahub large, medium, small);
2. its logo, then its background, when there is no usable poster;
3. the same id, as another add-on answered it (every meta answer is filed by
   id);
4. a saved picture file whose name matches the title;
5. a generated tile: up to two initials on a colour that is stable for the
   title. Never a black box, never a broken image.

## Counts from the test library

The local mock library (41 Jellyfin items, 20 add-on items) is built to look
like a real one:

- 21 of 41 Jellyfin items have no usable poster;
- 6 of 20 add-on items have no picture at all.

The three most common reasons:

1. the server has no `Primary` image tag for the item (no poster at all);
2. the item has a backdrop but no poster (the poster field is empty);
3. the tag exists but the image request fails (HTTP 404).

On a normal library the same three explain most gaps; a missing or stale
add-on answer is a fourth.

## The cache on disk

Every downloaded picture is saved in the app data folder as
`art-<hash>.<ext>`, indexed in `artwork-index.json`. A picture on disk is read
on one small worker thread and is never requested again. The folder is capped
by the start-up profile's `art_disk_mb` (48/96/192/384 MB on PC, 64 MB on
PS4); the least recently used files are removed first. `0` turns the cache
off.

## Speed

Measured on the desktop build (Linux, llvmpipe software GL) against the local
mock servers:

- first picture: 0.42-0.62 s after the first request;
- 22 pictures ready for the first Home screen; 40 after scrolling through the
  catalogs;
- warm start (pictures already on disk): 17-22 pictures all from disk, 0
  downloads, first picture 0.47 s;
- two pictures fail in the fixture (the deliberate 404 cases), and each failed
  link is not retried.

Screenshots: `docs/screenshots/artwork/` (`home-before`, `home-after`,
`details-before`, `details-after`).

## Limits

The fallbacks, the cache and the screenshots were run on the Linux desktop
build only. The Windows `.exe` and the PS4 package were compiled by the same
sources but were not run for this pass.
