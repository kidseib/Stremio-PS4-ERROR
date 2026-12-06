# Provider pipeline

Prism already stores a provider as data, not as a special case. This note records
what an additional service needs, so Plex, Emby and YouTube can be added without
turning every screen into a provider switch.

## What is already provider-neutral

| Layer | Contract |
|---|---|
| `providers::Connection` | stable id, kind, base URL, account, token, enabled/rail/unified flags |
| `providers::capabilities()` | browse, play, progress, unified, search; unimplemented kinds report zero |
| `media_resolver` | one `Target` in, ranked `Source` list out; identity first, then strict title/year |
| `Card` / `CardSource` | one card with every playable source; `CardSource` names the provider and item |
| `provider_play` | negotiation, codec policy, fallback and progress for one chosen source |
| `collections` | per-profile saved state keyed by the shared meta id, independent of any account |
| `Discover` | one poster grid; server latest titles merge into Stremio catalogue cards with every source |

Plex, Emby and YouTube are already names in `providers::Kind` and report no
capability until a client exists. A stored connection of one of those kinds is
parsed but never routed, which is the same safe answer as a disabled service.

## Adapter contract for a new server (Plex, Emby)

A server adapter must provide these operations; the existing Jellyfin client is
the reference implementation.

1. **Authenticate** and keep the token out of URLs, labels and logs.
2. **List libraries** and items with provider ids (IMDb/TMDB/TVDB), year, type,
   certification, runtime, artwork tags and user progress.
3. **Fetch one item** and a series' episodes in server order.
4. **Search** by title and by IMDb id, with the same strict validation used for
   Jellyfin (never send an episode id as an IMDb lookup).
5. **PlaybackInfo**: direct play, direct stream/remux and a real HLS transcode
   route; report codecs and height so `jellyfin::choose_source`-style policy can
   reject AV1 or unplayable audio before opening the player.
6. **Progress**: read resume position; write progress, stop and played state
   where the API supports it. Prism's collection record remains authoritative.
7. **Artwork**: a URL plus the headers the image loader needs; never a token in
   a cache key.

Emby is close to Jellyfin's API; Plex needs its own `X-Plex-Token` header,
rating-key mapping and XML/JSON differences. Neither should be added by copying
Jellyfin screens: the adapter returns the shared `Card`, `jellyfin::Item`-shaped
metadata and `MediaSource` routes, and the existing screens stay unchanged.

## YouTube through the PlayTube fork

[PlaytubePS4](https://github.com/LowganDev/PlaytubePS4) is a GPL-3.0 C++17
YouTube client for PS4 (1.3.0 at the time of this review). Prism is also
GPL-3.0, so code can be reused with attribution and source availability. Its
useful layers are:

- `src/youtube/client.*`, `parse.*`, `streams.*`: InnerTube requests, format
  selection, H.264 video plus AAC audio, muxed 360p fallback, HLS for live, and
  caption tracks.
- `src/youtube/account.*`, `auth.*`: optional Google sign-in, history and
  playlists.
- `src/player/engine.*`: libmpv with a PS4 software renderer. It opens a
  separate `audioUrl` beside the video URL and permits HLS playlists.

Integration options, in order of risk:

1. **Port the YouTube data layer only.** Keep Prism's `FfmpegPlayer`; add a
   YouTube provider that returns a `StreamItem` with the video URL, required
   User-Agent and caption tracks. This is viable for muxed 360p and HLS live
   today. Separate 1080p video + AAC audio needs two-input playback, which the
   current single-input FFmpeg player does not provide.
2. **Add a second audio input to `FfmpegPlayer`.** Open the audio URL in a
   second `AVFormatContext`, keep its own clock, and feed the existing audio
   queue. This preserves Prism's renderer and avoids libmpv.
3. **Vendor libmpv and the PlayTube engine.** Most compatible with PlayTube's
   behaviour, but adds a large GPL dependency and a second rendering/audio
   stack to the PS4 package. Only after options 1 and 2 are measured.

YouTube should be a provider with `CAP_BROWSE | CAP_SEARCH | CAP_PLAY`, but not
`CAP_UNIFIED` until its metadata can be matched to the shared identity without
false merges. It must not become mandatory, and no Google account is required
for local history or subscriptions.

## Order of work

1. Extract a provider adapter interface from the Jellyfin calls used by
   `media_resolver`, `provider_play` and the library screens.
2. Add Emby as the first second server (closest API), behind the same adapter.
3. Add Plex (token header, rating keys, XML/JSON).
4. Port PlayTube's InnerTube/stream selection into a YouTube adapter and test
   muxed playback with the existing FFmpeg player.
5. Add the second audio input only if separate 1080p streams are required.
6. Evaluate libmpv only if the FFmpeg route cannot meet 1080p reliability.

No provider is enabled by this note. Each step needs its own tests, a capability
gate and a fallback that still works when the service is removed.
