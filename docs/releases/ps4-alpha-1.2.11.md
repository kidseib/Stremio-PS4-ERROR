# Prism 1.9.10 — Alpha 1.2.11

Alpha 1.2.11 is the connection-onboarding pass. Adding a media server no
longer starts with typing an address and a password on a controller.

## Jellyfin

- **Quick Connect**: Prism asks the server for a short code, shows it on the
  console, and polls until the code is approved in Jellyfin. No password is
  typed on the PS4.
- **LAN discovery**: Prism broadcasts the Jellyfin discovery probe on UDP 7359
  and lists the servers that answer by their advertised name. Manual address
  entry remains available for remote servers and networks where broadcast is
  blocked.
- Password sign-in is still one button away if Quick Connect is disabled or
  unavailable.

## Emby

- Emby uses its own discovery probe and lists servers by name.
- Sign-in uses the Emby account and password, with manual address entry as a
  fallback.

## Plex

- The short `plex.tv/link` account code remains the first option.
- A server token remains available for token-only sign-in.
- Bare hostnames now receive Plex's default port 32400; Jellyfin and Emby use
  8096.

## Connected Services

- Fixed the status line and token note overlapping the controller hints when a
  sixth service row is present.
- Row capacity now measures the full card height, so a focused row is never
  clipped.
- Discovery cards show the server name above its address, consistent with every
  other Prism card.
- YouTube remains a built-in service; opening it goes straight to Search with
  the YouTube source selected.

## Tests

Desktop host, not a console:

- 262 unit checks, 0 failed; `ctest` 3/3 passed (`unit`, `http_transport`,
  `plex_live`).
- Jellyfin Quick Connect exercised end to end against a local fake server:
  initiate, approval poll, session exchange and restart persistence.
- LAN discovery exercised against the same responder; the advertised server
  name was saved and shown in Connected Services.
- Emby discovery screen, Connected Services layout and the YouTube Search
  hand-off rendered under Xvfb without crashes or overlap.
- Plex link-code request and server-token paths covered by the existing Plex
  live tests.
- No physical PS4 verification. The owner handles console testing.

## Remaining limitations

- Emby and Plex are still covered by fixtures and shared-client tests, not by a
  real third-party server in this build.
- Jellyfin Quick Connect requires the server to have Quick Connect enabled.
- YouTube separate video/audio streams are not muxed; HLS or a muxed copy is
  required.
- Sustained playback, decoder cleanup and controller focus still need physical
  console testing.

## Physical PS4 tests recommended

1. Open **Settings → Connected services → Add Jellyfin server** and confirm the
   server appears by name without typing an address.
2. Approve the Quick Connect code in Jellyfin and confirm Prism signs in and
   keeps the server after a restart.
3. Repeat with Emby; confirm discovery lists the server and password sign-in
   succeeds.
4. Try Plex with the short code and with a server token.
5. Add a sixth service row and confirm the status line, token note and
   controller hints do not overlap.
6. Open YouTube from Connected services and confirm Search opens with the
   YouTube source selected.
