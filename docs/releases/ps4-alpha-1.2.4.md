# Prism Alpha 1.2.4

[Download prism-ps4-alpha-1.2.4.pkg](https://github.com/kidseib/Stremio-PS4-ERROR/releases/download/ps4-alpha-1.2.4/prism-ps4-alpha-1.2.4.pkg)

(41,680,896 bytes, SHA256 `1cd8c5a96d5f253e6ce94f235fc873ca4e7a93eaadf1761d73f39cc2fc7c7499`).

Alpha 1.2.4 is the playback-reliability pass after 1.2.3. It completes the
verified HTTPS HLS route, ranks Jellyfin copies by what the console can decode,
and keeps trying other copies and providers when a source fails.

## Playback

- FFmpeg is built with mbedTLS, HTTPS and the TLS protocols. HLS playlists and
  segments use verified certificates and the bundled Mozilla CA list. The CA
  file lives in `assets/misc/` so the PS4 packer actually includes it.
- Jellyfin PlaybackInfo now exposes the media bitrate and the first real video
  stream. Direct copies are scored by method, resolution, codec and bitrate: a
  reliable 1080p H.264 copy wins over a 4K HEVC remux.
- Audio with a black picture is detected after eight seconds without a presented
  frame. Prism stops the audio, records diagnostics, and tries the next copy.
  If the server has no copy left, it continues with the next provider.
- A source that fails after local copies and transcode are exhausted now
  continues to another provider before reporting that nothing could play.
- Direct play, direct stream/remux and server HLS transcoding keep their
  existing order. Seeking, resume, tracks, subtitles and progress are unchanged.

## Identity and collections

- The console title is `Prism - Media Center`. The title ID, content ID,
  credentials, profiles and data directory are unchanged.
- Settings and About describe Prism as a unified media centre. Stremio remains
  optional.

## Provider status by screen

| Screen | Stremio | Jellyfin |
|---|---|---|
| Home shelves | Merged | Merged |
| Discover | Stremio catalogs | Server libraries |
| Search | Merged results | Merged results |
| Library | Stremio library | Server libraries |
| Continue Watching | Merged | Merged |
| Watch Later / Favorites | Prism collections | Prism collections |
| Recently Added | Merged | Merged |
| Movie / series details | Universal | Universal |
| Seasons and episodes | Stremio order | Server order |
| Playback sources | Add-on streams | Direct, remux and HTTPS HLS transcode |

Plex, Emby and YouTube are pipeline entries only. They report no capability and
cannot be created or routed in this build.

## Tests

Desktop host, not a console:

- 229 unit checks, 0 failed; `ctest` 2/2 passed.
- GitHub Actions run
  [47589090477](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/47589090477)
  built and validated the PS4 package, including `PkgTool.Core pkg_validate`.
- `tools/check_sources.py` and `tools/check_version.py` pass.
- No rendered UI run and no physical PS4 verification. The owner handles
  console testing.

## Remaining limitations

- AV1-only titles need a server transcode or another copy.
- Cross-provider fallback follows the resolver's ranked server list; it never
  substitutes a different title.
- Plex, Emby and YouTube are not implemented.
- Sustained playback, repeated transitions, network interruption recovery and
  memory cleanup still need physical PS4 testing.

## Physical PS4 tests recommended

1. Direct-play a Jellyfin H.264/AAC film; seek, pause, resume and exit.
2. Play an AV1-only title with server transcoding; confirm HTTPS HLS and seek.
3. Compare a 4K HEVC remux with a 1080p H.264 copy; confirm Play Best picks the
   1080p copy.
4. Play a stream with audio but no picture; confirm Prism leaves it for another
   copy or provider.
5. Stop the first of two servers holding the same film; confirm Play Best
   continues on the second.
6. Restart and confirm collections, resume positions and profiles survive.
