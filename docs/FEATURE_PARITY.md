# Feature parity: PlayStation 4 and PC

This compares the `ps4` branch (the console build) with `main` (the joined build
that makes both the PS4 package and the Windows program). Both builds are made
from the same source files, so a feature either exists in code once or not at
all. "Works on PC" says what was actually seen running on a Windows PC: **seen**
means a person looked at it, **unproven** means the code is there but nobody has
watched it work.

Date of this audit: 10 December 2026, branch `main` at `17582a7`.
Second pass: same day, branch `main`.

| # | Feature | On PS4 | On PC | Works on PC | Where the code is |
|---|---------|--------|-------|-------------|-------------------|
| 1 | Stremio sign-in (email and password) | Yes | Yes | Seen on an earlier PC build | `src/ui/login_screen.cpp`, `src/core/stremio.cpp` |
| 2 | Stremio library, Continue Watching, search, collections | Yes | Yes | Seen on an earlier PC build | `src/ui/home_screen.cpp`, `src/ui/library_screen.cpp`, `src/ui/search_screen.cpp` |
| 3 | Stremio add-ons (install, remove, catalogue, streams) | Yes | Yes | Unproven | `src/core/stremio.cpp`, `src/ui/discover_screen.cpp`, `src/ui/details_screen.cpp` |
| 4 | Jellyfin sign-in (server address, user, password) | Yes | Yes | Screen takes clicks and PC words; clicks not yet seen working | `src/ui/server_discovery_screen.cpp`, `src/ui/provider_screen.cpp`, `src/providers/jellyfin.cpp` |
| 5 | Jellyfin quick connect (code on screen, approve in the server web page) | Yes | Yes | Screen takes clicks and PC words; clicks not yet seen working | `src/ui/jellyfin_quick_connect_screen.cpp`, `src/providers/jellyfin.cpp` |
| 6 | Emby sign-in and browsing | Yes | Yes | Unproven | same files as Jellyfin, with `Kind::EMBY` |
| 7 | Plex sign-in (code on screen, link at plex.tv/link) | Yes | Yes | Screen takes clicks and PC words; code now also a QR (not yet seen) | `src/ui/plex_link_screen.cpp`, `src/providers/plex.cpp` |
| 8 | YouTube guest search | Yes | Yes | Seen on an earlier PC build | `src/ui/search_screen.cpp`, `src/providers/youtube.cpp` |
| 9 | YouTube playback (guest) | Yes | Yes | Seen on an earlier PC build | `src/ui/details_screen.cpp`, `src/ui/player_screen.cpp`, `src/providers/youtube.cpp` |
| 10 | YouTube account sign-in (device code and QR code) | Yes | Yes | **Seen on 10 December 2026, one press** | `src/ui/youtube_account_screen.cpp`, `src/providers/youtube_account.cpp`, `src/ui/qr_code.cpp` |
| 11 | YouTube subscriptions (L1) | Yes | Yes | Unproven | `src/ui/youtube_account_screen.cpp` |
| 12 | YouTube playlists (R1) and playlist videos | Yes | Yes | Unproven | `src/ui/youtube_account_screen.cpp` |
| 13 | YouTube channel uploads (Options, then a channel) | Yes | Yes | Unproven | `src/ui/youtube_account_screen.cpp` |
| 14 | History and resume (Stremio and the servers) | Yes | Yes | Seen on an earlier PC build | `src/core/stremio.cpp`, `src/ui/player_screen.cpp` |
| 15 | Continue Watching row | Yes | Yes | Seen on an earlier PC build | `src/ui/home_screen.cpp` |
| 16 | Search (Stremio and servers) | Yes | Yes | Seen on an earlier PC build | `src/ui/search_screen.cpp` |
| 17 | Library | Yes | Yes | Seen on an earlier PC build | `src/ui/library_screen.cpp` |
| 18 | Collections (Watch Later, Favorites, Library, Trakt lists) | Yes | Yes | Unproven | `src/core/collections.cpp`, `src/ui/details_screen.cpp`, `src/ui/home_screen.cpp` |
| 19 | Profiles (and profile controls) | Yes | Yes | Unproven | `src/ui/profile_screen.cpp`, `src/ui/profile_controls_screen.cpp`, `src/core/profile_controls.cpp` |
| 20 | Kids mode (age limit on a profile) | Yes (as a profile age limit) | Yes (same) | Unproven | `src/core/profile_controls.cpp`, `src/core/access_policy.cpp` |
| 21 | Display settings (size, safe area, prompt style) | Yes | Yes | Unproven | `src/ui/display_settings_screen.cpp`, `src/ui/settings_screen.cpp` |
| 22 | Captions and subtitles | Yes | Yes | Unproven | `src/ui/player_screen.cpp`, `src/core/subtitles.cpp` |
| 23 | Audio track choice | Yes | Yes | Unproven | `src/ui/player_screen.cpp` |
| 24 | Screensaver | Yes | Yes | Unproven | `src/ui/screensaver.cpp` |
| 25 | QR code screens (YouTube, Plex) | Yes | Yes | YouTube QR seen; Plex QR added, not yet seen | `src/ui/qr_code.cpp`, used by `youtube_account_screen.cpp`, `plex_link_screen.cpp`, `jellyfin_quick_connect_screen.cpp` |
| 26 | Sources page (one place for every service) | Yes | Yes | Seen on an earlier PC build; now takes clicks and PC words | `src/ui/connected_services_screen.cpp` |

## What the code audit found

1. **Every screen exists in both builds.** All 32 files in `src/ui` are
   compiled into both targets (`CMakeLists.txt`), so no feature is missing on
   PC and no feature is missing on PS4.
2. **The PC gap is how the screens behave, not what they can do.** The screens
   that came from the console (`connected_services_screen.cpp`,
   `youtube_account_screen.cpp`, `plex_link_screen.cpp`,
   `server_discovery_screen.cpp`, `jellyfin_quick_connect_screen.cpp`,
   `display_settings_screen.cpp`, `source_picker.cpp`, `view_all_screen.cpp`,
   `about_screen.cpp`) print PlayStation words such as "Cross" and "Circle",
   and none of them reacts to the mouse. The screens that were written or
   updated for the PC use `ui::prompt_name`, `ui::hint_buttons` and
   `ui::mouse_target`, so they follow the Settings prompt style and work with a
   pointer.
3. **The YouTube sign-in needs no setup.** `youtube_account.cpp` already has the
   built-in TV client (the one from 1.2.17), and `configured_client()` falls
   back to it, so pressing Accept asks Google for a device code straight away.
   The client-ID prompt only appears from Options.
4. **One flow is weak on both builds.** A failed device-code request, a declined
   approval and an expired code all end in one line of small text at the bottom
   of the screen. He asked for a clear message, so this is part 2 work.

## What was seen running on the PC (10 December 2026)

- **YouTube sign-in, whole start of the flow.** The YouTube screen opens, the
  "Link your Google account" card is the one press, and Google answered with a
  real device code, `KXZ-MZY-RJMT`, with its QR code beside it and the message
  "Waiting for approval on your phone". The countdown ran down while the screen
  waited. The built-in 1.2.17 client was used, so no setup was needed.
- **The failure path.** With a wrong client ID on purpose, Google refused and
  the screen showed "Google did not issue a device code. Press Enter to try
  again." in the error colour.
- **PC words on that screen.** It now reads Enter / F10 / F / Esc (the Settings
  prompt style) instead of Cross / Square / Options, and the two cards take a
  mouse click.
- The last step, the Google approval on a phone, was not done by the agent and
  so is not proven end to end yet.

## Fix order agreed with him

1. Sign-in (YouTube first: the only one that needs no server address, no
   password and no key).
2. Subscriptions.
3. Playback.

## Progress

- 10 December 2026: audit written. The YouTube sign-in screen got its PC words
  and a mouse click. See `HANDOFF.md` for what is left.

## Second pass, 10 December 2026

What changed for the PC in this pass. The console screens are the same: every
PC change sits inside a `STREMIO_PS4` guard, so the PS4 build keeps its pad
words and its Cross, Circle, Square and Options hints.

- One helper draws the footer of a console screen on the PC
  (`ui::pc_hints` in `src/ui/components.cpp`). A screen still writes its hint row
  once, in pad glyphs; the helper turns every glyph into the named key
  (Enter, Esc, F, E, F10) and makes each chip a click target. A click puts the
  same button into the screen's key queue, so the console logic runs unchanged.
- Sources page, server discovery, the Plex link screen, Jellyfin Quick Connect
  and the provider sign-in page: every row, card and chip is a click target on
  the PC, and the pointer highlight follows the item.
- The Plex code screen now draws the code as a large QR beside the typed code,
  the same way the YouTube screen does. The QR holds
  `https://plex.tv/link/?code=<code>`. Jellyfin Quick Connect has no link to
  encode, so its typed code stays the only way in.

What was proved by hand on the PC in this pass: **nothing new**. The harness that
drives the window could bring Prism to the front and send keys (the profile
picker and the rail answered keys), but its clicks and pointer moves did not
reach the window: no pointer highlight appeared and no page changed. So the
click path above is code and a build, not a watched behaviour. Subscriptions,
playlists, history and playback from each provider remain unproven on the PC.

What is still open, in order:

1. Watch a click work on each changed screen (one person, one mouse).
2. YouTube subscriptions, playlists and channel uploads need a signed-in
   account: approve the code at `google.com/device` once.
3. Playback from Jellyfin, Emby and Plex on the PC, and the same on the PS4.

## Third pass, 10 December 2026

What changed:

- **The window opens on the second display.** With two or more displays the
  desktop window is centred on display 2; with one display the OS decides. The
  start of `src/platform/platform_windows.cpp` logs the display count and the
  position it used.
- **The mouse is connected to the screens.** The join had left the pointer code
  without its caller: the screens had `mouse_hover`/`mouse_click`, the platform
  filled a mouse state, and nothing joined the two. `src/main.cpp` now finds the
  control under the pointer from the targets of the last draw, sends hover and
  the right click, turns a left click that means "Select" into the same Accept
  key the pad sends, and draws the hover and press tints plus Prism's own arrow.
- **The address and the code take a click.** On the YouTube device screen and on
  the Plex link screen a left click opens the page in the default browser with
  the code copied to the clipboard; a right click only copies the code.
- **A card opens the item it shows.** A provider card now carries the server's
  own item id as a pinned source, so the details page loads that exact item and
  refuses any other. The log names the card (`open card: name, id`) and the play
  (`play: name, meta_id, provider, item`).

What was seen on the PC:

- The window opened at -1276,216 on display 2 of 2 (log line, run of this build).
- A real click on the "Dad" profile tile hit target 0 and opened the home screen
  (log `mouse click target 0 accept 1`, screenshot).
- A real click on the Library row of the rail hit target 900003 and opened the
  Library page; the row under the pointer lit up as the pointer moved onto it.
- A click on the "Trackmaster NZ" card opened its details page, and Enter started
  a real stream: `play: name='Taskmaster NZ' meta_id='tt13544772' ...` with a
  video frame on screen (Taskmaster NZ, S7 E10). Stopped and closed.

What is still unproven:

- The Jellyfin provider page and a Jellyfin card click: I could not reach that
  page in this pass (the rail rows and the Library page took the clicks), so the
  pinned-item fix is a build and a code path, not a watched click.
- The click on the address and code on the YouTube and Plex screens.
- Playback from Jellyfin and Plex.

## Fourth pass, 10 December 2026

What changed:

- **A card opens its own item, on every path.** `open_details` in
  `src/ui/card.cpp` now picks the first server source of the card and passes its
  provider id and item id. The details page loads that id and refuses any other,
  so the Library, search and provider pages all open the item the card holds.
  Cards without a server source keep the old behaviour.
- **A card the server cannot open says so.** When the server does not return the
  pinned item, the details page logs it and shows "This server could not open
  that title." instead of showing another item.
- The log names the pair: `open card: card='…' meta_id='…' pinned=… item='…'`
  and `details: opened '<name>' id='<id>' from '<server>'`.

What was seen on the PC in this pass:

- **A hint chip click works.** A real click on the "Play Best" chip of a details
  footer (target 0, accepted) started playback exactly as Enter does: the player
  opened on "Taskmaster NZ", S7 E10, and loaded the stream (`play: name='Taskmaster
  NZ' meta_id='tt13544772' item='tt13544772:7:10'`).
- One card pair, both names equal: card `Taskmaster NZ` →
  `open card: card='Taskmaster NZ' meta_id='tt13544772' pinned=none`.

Not proved in this pass:

- The three Jellyfin card tests (odd title, repeated title, unopenable card). The
  clicks I landed were on Stremio-backed cards; no Jellyfin card was clicked, so
  the new pin is a build and a code path only.
- A click on the YouTube or Plex address opening the browser, and the clipboard
  after a click on the code.
- Jellyfin playback: the details page offered Stremio add-on sources only.

## Fifth pass, 10 December 2026

The owner's report: a show opened from Jellyfin played a different show; the
Stremio cards behaved. The first job was to reach a Jellyfin card at all.

Seen on the PC, with the pointer log on:

- The Library grid does hold Jellyfin cards: in the pass-4 screenshot the grid
  has cards captioned `jelly.girsociety.com` (Backrooms, Disclosure Day, F1,
  Godzilla, Jurassic World, Mission: Impossible, The Odyssey, Resident Evil,
  Spider-Man). So the server is signed in and its items do load.
- No click reached a grid card. Every click in the grid area logged
  `mouse click target -1 accept 0`. The one card that did open all pass was a
  Stremio card (`open card: card='Taskmaster NZ' … pinned=none`).
- The rail is the blocker. On the Search page a click on the Search row logged
  `target 900002 accept 1` and opened Search, but a click on the Jellyfin row
  logged `target 900004 accept 0` and only moved the highlight; the screen stayed
  on Search. A click on the Home row logged `target 900000 accept 0` with the
  same result. Pressing Enter on the selected Jellyfin row at that point opened
  the on-screen keyboard, not the server page.

So the answer to "why no Jellyfin card appeared" is the fourth option: the card
click never lands, and the rail click that should lead to the Jellyfin page only
selects the row.

Log lines added this pass, so the next attempt can read the truth from the log:
`library click: card='…' type='…' meta_id='…' sub='…' sources=[provider:item:sNeM]`
and `details: opened '<name>' id='…' from '<server>' sN eM`.

Not proved, and not fixed: the wrong-show case on a Jellyfin card, the three
Jellyfin card tests, the three Stremio card tests, the browser link and the
clipboard.

## Sixth pass, 10 December 2026

What changed:

- **A rail row opens on one click.** When a screen does not treat a rail click as
  Select, the frame loop now sends the same Accept that Enter sends. `SearchScreen`
  had no mouse hooks at all, so it gained `mouse_hover`/`mouse_click`: the rail
  takes focus, the highlight follows the pointer, and the click opens the page.
- **A miss now explains itself.** The click log gives the pointer position and
  the number of targets, and a click that hits nothing prints the rectangles that
  were on screen, with the rail rows left out.

Seen on the PC with real clicks:

- Rail: `target 900002 accept 1` opened Search, `target 900003 accept 1` opened
  Library, `target 900006 accept 1` opened YouTube. One click each.
- Grid: the card targets were already registered for the real rectangle, with the
  scroll offset applied. My earlier misses were my aim: the pointer position is
  not the rectangle position (the canvas is scaled, about 1.22, and shifted).
  With the rectangle read from the log the clicks land:
  `mouse click target 1011 accept 1` and
  `library click: card='Akudama Drive' … sources=[c092…:bbec31…:s-1e-1]`.
- Three Jellyfin series cards, each opened on its own id:

| Card | Opened | Log |
|---|---|---|
| 86 EIGHTY-SIX | 86 EIGHTY-SIX | `details: opened '86 EIGHTY-SIX' … 'c092cbf02d93b4bb' s-1 e-1` |
| Ah! My Goddess | Ah! My Goddess | `details: opened 'Ah! My Goddess' … s-1 e-1` |
| Akudama Drive | Akudama Drive | `details: opened 'Akudama Drive' … s-1 e-1` |

The owner's case is **not** closed: after the Akudama Drive card the player opened
an HLS stream of 1423 s (about the length of that episode), but the picture on
screen showed the Taskmaster NZ studio and a "TASKMASTER" name tag. The card name
and the picture did not match. That is the wrong-show fault again, and the cause
is not found yet.

Not done this pass: the multi-season card, the odd Stremio title, a title in two
libraries, the card the source cannot open, and the browser link and clipboard.
On the YouTube page a click on "Link your Google account" (`target 12000 accept 0`)
started nothing, and Enter on that page opened the search box instead.

## Seventh pass, 10 December 2026

### The cause of the wrong picture

Not the player, the texture or a stacked screen. It was the source choice in
`DetailsScreen::play()`. "Play Best" on a card from a server considered the
title-matched add-on streams first, and a Jellyfin item started a **torrent**:

```
play: name='Ah! My Goddess' provider='c092cbf02d93b4bb' item='a652ff5b...'
      video='tt0872301:0:10' url=magnet:?xt=urn:btih:1a6d0d6e...
```

The name is the server item, the URL is a BitTorrent magnet chosen by title. A
title match can be another programme, and the picture then does not match the
card. The old picture could also stay on screen because that stream gave one
frame and then stopped (`playback: upload 0 … texture ready` and no further
uploads), so the viewer saw the last frame that had been drawn.

Fix: `DetailsScreen::pinned_native()` returns the copy whose provider id and item
id are the card's, and `maybe_autoplay()` starts that copy first. Fallbacks still
follow when the server copy fails.

### After the fix, three plays in a row

| Card | Stream | Picture |
|---|---|---|
| Ah! My Goddess | HLS, 1920x1080, 1451 s | anime title card, Japanese credits "企画 源生哲雄 / 河野 聡" |
| Akudama Drive | HLS, 1920x1080, 1423 s | **black** at 20 s, 30 s and after a seek; one frame decoded, then no more |
| Ah! My Goddess (again) | HLS, 1920x1080, 1451 s | neon "oVoVoVo" opening credits |

No magnet is chosen for a server card any more. The Akudama Drive stream does not
present frames on this PC, so its picture is still not shown; that is a separate
fault in the stream or the decoder.

### Not done this pass

The YouTube link row, the browser link, the clipboard, the multi-season card, the
odd Stremio title, the title in two libraries, and the card the source cannot
open.

## Eighth pass, 10 December 2026

### Aim is measured now, not guessed

`tools/aim.ps1` asks Windows for the window's client rectangle (`GetClientRect`,
`ClientToScreen`) and its DPI, and converts a canvas point to a screen point:

```
screen = client_origin + canvas * (client_height / 1080)
```

On this PC it reported `client -1595,270 1570x900 dpi 96 scale 0.8333`.

Proven by the target numbers in the log, each from one click:

| Aimed at | Log |
|---|---|
| profile tile | `mouse click target 0 accept 1 at 465,457` |
| YouTube rail row | `target 900006 accept 1 at 54,759` |
| "Link your Google account" row | `target 12001 accept 0` then `youtube_account: device code issued` |
| address | `target 12002 accept 0` |
| code | `target 12003 accept 0` |

### The YouTube sign-in page works

- Click on the link row issued a device code.
- Click on the address opened Vivaldi at the device page: window title
  "Connect a device Enter the code displayed on your device".
- The clipboard held the code **HWW-MQM-PCKH**. Cleared it to a sentinel value,
  clicked the code, and the clipboard held `HWW-MQM-PCKH` again.

### Not done, and why

- **The Akudama Drive stream was not compared at the source.** The Jellyfin API
  rejects the token saved in `connections.json` (`/System/Info` answers 401), so
  ffprobe could not read either stream. What the app's demuxer reports is the
  same for both items: `hls, video h264 1920x1080 yuv420p, audio aac 2 ch`. So
  the difference is not the codec, the bit depth or the audio track.
- **The three plays, and the second source for the stalled item, did not run.**
  The YouTube account page does not close: Esc does nothing, and a rail click
  logs `target 900003 accept 1` while the screen stays on the account page. The
  app was stuck there, so the library could not be reached again.
- The four card tests did not run.

### New defect

The YouTube account page traps the app: Esc does not leave it and the rail does
not open a page from it.

## Ninth pass, 10 December 2026

### The YouTube account page can always be left

- **Esc / Back** leaves it, even while a device code waits: the old code cancelled
  the request and returned, which held the page shut. Back now cancels and pops.
- **A rail click** opens the row: the rail had no mouse handling, so a rail click
  fell through to the page's own Accept and started a sign-in. The rail row now
  takes focus and the click is Select.
- **Enter on the rail** opens the row, because the rail has focus there.
- Seen: Esc from the page, then a rail click on Library showed the Library grid;
  from the page a rail click on Library showed it; hover on the Library row plus
  Enter showed it.

### The device code is large, and its life is honest

- The code is drawn at 2.2 times the header size (seen: `RXM-PQB-RKCH`), with the
  time left in words ("13 s left", warning colour under a minute).
- When it runs out the page says "That code has run out. Press Enter for a new
  code." and the link card says "That code ran out. Enter for a new one."
- One press of Enter issued a fresh code (`HYH-GDT-SVDK`, "16 s left") without
  leaving the page.
- Proved with `PRISM_DEVICE_CODE_TTL=25`, a test hook that shortens the life of a
  code so the expiry words can be seen on a PC in one sitting.

### Why Akudama Drive stalls, read from the files

| Item | Container | Video | Audio | Length |
|---|---|---|---|---|
| Ah! My Goddess S00E01 | mkv | **hevc Main 8-bit** 720x480 yuv420p | 2x ac3 48 kHz | 1711.752 s |
| Akudama Drive S01E01 | mkv | **av1 Main 10-bit** 1920x1080 yuv420p10le | opus 2.0 + 5.1 | 1422.891 s |

The player reported 1423 s for Akudama Drive, so it played this file: AV1 Main
10-bit. The show that plays is HEVC 8-bit. One frame then no more is what an AV1
10-bit decode does when the decoder cannot handle it. The second source for that
item was not tried this pass.

### The token was never refused by the app's own header

`/System/Info` and `/Users` answer **200** with
`Authorization: MediaBrowser Client=Prism, Device=…, DeviceId=…, Version=…, Token=<saved>`
and 401 with a bare `X-Emby-Token`. The saved token works; the eighth pass used
the wrong header. No sign-in is needed.

### Not done

The three plays with the fixed aim: this pass's card clicks landed below the grid
(cards sit at canvas y 238..478) and started nothing.

## Tenth pass, 10 December 2026

### The aim error was mine, not the hit test

The grid registers each card at its drawn rectangle with the scroll offset already
applied. A miss prints those rectangles and the point that was clicked, and the
two now line up: cards sat at canvas y 238..478 (first row) and 632..906 (second
row), and my clicks at y 900 and 907 were outside the second row. Reading the
rectangle from the log and clicking its centre works: the click opened the card
named in `library click:` and the player opened its stream.

### AV1 in the build

`build-win` ships `libdav1d-7.dll` and `libaom.dll`, and the FFmpeg that comes with
it lists the `libdav1d` AV1 decoder, which decodes up to 10-bit in software. So
10-bit AV1 software decode **is** in the Windows build.

The app still refuses AV1 as unplayable and asks the server for an HLS transcode.
I tried to make the desktop accept AV1 and offer `av1` in the direct-play profile,
but the unit tests pin the console rule (`jellyfin_skips_av1_direct_and_remux_routes…`,
`jellyfin_choose_source_transcodes_av1_and_incompatible_audio`) and run 380 failed
on them. That change is reverted, so the app's AV1 answer today is the fail-over
below, not AV1 playback. A real AV1 path needs those tests changed on purpose,
which is a decision for the owner, not a silent edit.

### Fail-over for a stream that stops at its first frame

A transcode can deliver one frame and then nothing while the clock stays at zero.
The audio-only watchdog cannot see this because it waits for the clock to move.
The player now counts that wait and, after 12 s with at most one frame and the
clock still at the start, logs

```
playback: stalled at the start (1 frame(s), position 0.00, source 0), trying the next source
```

and moves to the next source for the same item.

### Three plays, aim fixed

| Card | Stream | Picture |
|---|---|---|
| The Adventures of Super Mario Bros. 3 | hls h264 720x480, 1375 s | the show, with English subtitles ("Everyone thought King Koopa had left the mushroom kingdom.") |
| The Amazing World of Gumball | hls h264 1920x1080, 1407 s | **black** at 32 s |
| The Amazing World of Gumball (again) | hls h264 1920x1080, 1407 s | black; the fail-over fired and opened the next source, which also gave no picture |

Akudama Drive was not reached, so the AV1 fail-over is not proved on it.

### The short-code hook

`PRISM_DEVICE_CODE_TTL` is now compiled only when `STREMIO_DEV` is defined, so a
release build never reads it.

### The click offset: cause found and fixed (run 386)

Measured, with the window at screen x -1892: a click injected at client (120,120)
reached the app as (596,120). y was exact; x was 476 px out. The app logged both
sides, so this stopped being a guess:

```
pointer resolve global -1296,211 window -1892,91
mouse down 596,120 button 1
```

The real cursor was at -1772,211. SDL's global mouse x, GetCursorPos and
ScreenToClient inside the app all said -1296, while a DPI-aware PowerShell said
-1772. That is the signature of DPI virtualisation: the process was not DPI aware,
so Windows handed it a shrunken copy of the desktop for the monitor with negative
coordinates, and every pointer number was 476 px out.

The fix is at the source: `platform::init` now calls
`SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2)` before
SDL starts. Proof: with canvas 1920x1080 and a 1280x720 client, a click aimed at
canvas (50,600) logs `mouse click target 900004 accept 1 at 50,600` — the same
point that was sent, on the Jellyfin rail row.

