# Provider pipeline: how a new service joins Prism

Prism talks to services through one small contract, so a screen never asks
"is this Stremio or Jellyfin?" before deciding what to show. This note records
what that contract is, what each candidate provider needs, and what was
researched for the 1.2.2 alpha. No provider below is implemented in this
release.

## The contract Prism already uses

| Layer | File | Responsibility |
|---|---|---|
| Kind and capabilities | `src/providers/provider.h` | `Kind`, `CAP_BROWSE/PLAY/PROGRESS/UNIFIED/SEARCH`, `supports()` |
| Stored connection | `src/providers/connection_store.{h,cpp}` | stable id, base URL, account id, token, rail order, enabled |
| Provider client | `src/providers/jellyfin.*` | auth, libraries, items, artwork, playback negotiation, progress |
| Identity and merge | `src/core/unified.*` | IMDb/TMDb/TVDB identity, conservative title/year fallback, source lists |
| Resolution and ranking | `src/core/media_resolver.*`, `stream_selection.*` | one resolver, provider-neutral Play Best |
| Playback | `src/net/range_reader.*`, `src/video/*` | byte-range source, decode, progress |

A new provider is a `Kind` plus a client that fills the same shapes. The
screens, the merged rows, the quick-action menu and the player then work
without provider-specific branches. `Kind::PLEX`, `Kind::EMBY` and
`Kind::YOUTUBE` exist in 1.2.2 only as named, capability-less slots:
`supports()` refuses every route for them, so a stored or injected entry can
never be played by accident.

## What each service would need

### Plex (server)

- Auth: `X-Plex-Token` header or PIN-linked account token; a stable
  `X-Plex-Client-Identifier` per install (the analogue of Jellyfin's DeviceId).
- Browse: `/library/sections`, `/library/sections/{key}/all` with
  `X-Plex-Container-Start/Size`; details by rating key.
- Identity: `Guid` list (`imdb://tt…`, `tmdb://…`, `tvdb://…`) — maps directly
  onto `unified::Item`.
- Playback: `GET /library/metadata/{key}` lists `Media/Part` with direct
  file URLs; the universal transcoder is
  `/video/:/transcode/universal/start.m3u8`, the same HLS problem as Jellyfin.
- Progress: `/:/progress` and `/:/timeline` (position in ms).

### Emby (server)

- Auth: Jellyfin's ancestor. `X-Emby-Token` and `/emby/Users/...` paths;
  Jellyfin's MediaBrowser `Authorization` header is also accepted by recent
  Emby. A client can therefore share most request-building code with Jellyfin
  if the base path and token header are configuration, not assumptions.
- Identity, artwork and playback negotiation mirror Jellyfin (`PlaybackInfo`,
  `MediaSources`, `TranscodingUrl`).

### YouTube via PlayTube

PlayTube is a PS4 homebrew YouTube client. It does not expose a local server;
it speaks YouTube's InnerTube API from the console. Integrating it means
treating YouTube as a *catalog and stream* provider, not as a media server:

- Browse/search: InnerTube `browse`/`search` with a client context and the
  visitor data that YouTube issues. No account is required for public content;
  signing in needs OAuth device flow and brings region/age restrictions.
- Playback: progressive or DASH URLs expire, are tied to the requesting
  client and may require a PO token. A native PS4 client must therefore
  negotiate per play, not cache a URL.
- Codecs: most YouTube renditions are VP9/AV1; the PS4 decoder handles H.264
  and HEVC. Only the AVC renditions are candidates, capped at 1080p.
- Recommendation: a future `Kind::YOUTUBE` client that presents channels and
  playlists as catalogs and AVC renditions as sources. It should be opt-in,
  never mandatory, and must not require hosting or a paid key.

## What was deliberately not done in 1.2.2

- No Plex, Emby or YouTube client, no new dependency, no hosted service.
- No HLS playback for servers yet: the Jellyfin path still refuses a
  transcode-only title with a clear message. The HLS transport is the next
  playback task because both Plex and Emby need it too.
- No provider-specific UI. The quick-action menu and the universal details
  page are provider-neutral by construction.

## Research sources

- Jellyfin API reference (`/Items`, `/Videos/{id}/master.m3u8`, PlaybackInfo,
  DeviceProfile) and the jellyfin-web and Kodi add-on clients for how a client
  negotiates direct play versus transcode.
- Plex API documentation (`X-Plex-Token`, sections, universal transcoder) and
  the Plex Kodi plugin for container/start/size paging.
- Emby API documentation (`X-Emby-Token`, `/emby/Users`) for the shared
  lineage with Jellyfin.
- PlayTube (PS4 homebrew) and InnerTube client behaviour for YouTube: expiring
  media URLs, visitor data, AVC-only renditions on console hardware.
