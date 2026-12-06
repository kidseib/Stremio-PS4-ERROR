# Roadmap

The authoritative completed, partial and outstanding list is
[docs/ROADMAP.md](docs/ROADMAP.md). Release packages and rollbacks are in
[HANDOFF.md](HANDOFF.md); provider work is in
[docs/PROVIDER_PIPELINE.md](docs/PROVIDER_PIPELINE.md).

## Current release

Prism Alpha 1.2.10 (`ps4-alpha-1.2.10`, internal 1.9.9) is the
provider-unification package. Plex and Emby join Jellyfin in the native server
pipeline, every screen merges Stremio and server copies, and native YouTube
search and playback use a visitor-aware InnerTube client. The universal
Triangle menu reaches the server browser and its episode list.

## Unreleased on `main`

Connection onboarding: Jellyfin Quick Connect and LAN discovery, Emby discovery,
Plex short-code and token sign-in, service-aware default ports, and a Connected
Services layout that keeps status and hints separate. Desktop verification is
262 unit checks and `ctest` 3/3; console validation is still outstanding.

## Next

1. Physical PS4 validation of Alpha 1.2.10: sustained playback, transitions,
   network recovery, decoder cleanup and controller focus.
2. Validate Plex and Emby against real servers, including two servers of
   different kinds, token refusal and reconnect.
3. Add a second audio input to the FFmpeg player for YouTube separate video and
   audio; keep HLS and muxed as the reliable routes until then.
4. Bound resident search memory and page Stremio add-on results.
5. Native collection sync, a season picker and next-episode autoplay.
