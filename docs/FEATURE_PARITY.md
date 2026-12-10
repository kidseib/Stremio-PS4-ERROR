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
