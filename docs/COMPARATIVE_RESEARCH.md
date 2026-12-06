# Comparative PS4 media-player research

Inspected 5 December 2026. Each clone is shallow but the cited files are the
actual implementation, not README claims.

| Project | Commit | Licence | What was inspected |
|---|---|---|---|
| PlayfinPS4 | `7d9233e` | GPL-3.0 | `src/player/engine.cpp`, `src/player/profile.cpp`, `src/player/session.cpp`, `src/jellyfin/client.cpp`, `scripts/ps4/ffmpeg/PKGBUILD`, `scripts/ps4/mbedtls/PKGBUILD` |
| PlaytubePS4 | `ab9c121` | GPL-3.0 | `src/youtube/client.cpp`, `streams.cpp`, `parse.cpp`, `src/player/engine.cpp` |
| pPlay | `0399546` | GPL-3.0 | `src/player/mpv.cpp`, `src/player/player.cpp`, `src/media_info.cpp` |
| OrbisMozi | `4cc2bae` | MIT | `src/player.c`, `src/plat_ps4.c`, `docs/how-it-works.md`, `docs/formats.md` |
| JoPlay | `a11e83f` | closed source | repository contents only (README, notices, images); no player source published |
| jtplay | `037a1c4` | GPL-3.0 | README and build tree; no playback source found in the published tree |
| PStream | `d143057` | MIT | `ps4/src/server.cpp` (local HLS/TLS proxy), `ps4/src/main.cpp` |
| GMCA (kidseib fork) | `ab0618f` | GPL-3.0 | `MULTI_BACKEND.md`, `app/src/api/jellyfin/backend.cpp`, `app/src/api/plex/backend.cpp`, `app/src/view/mpv_core.cpp`, `docs/ps4-libtorrent.md` |
| PlaytubePS4 kids fork | `2c8d3b9` | GPL-3.0 | tree, `docs/SYNCING.md`, build scripts |
| Navinas3460/Stremio-PS4 | `6187b8d` | GPL-3.0 | tree, `docs/ARCHITECTURE.md`, `tools/build_ffmpeg_ps4.sh`, tests |

## Matrix

| Area | Reference implementation | Prism today | Evidence / risk | Adapt? |
|---|---|---|---|---|
| Hardware and software decode | Playfin and pPlay use libmpv; OrbisMozi uses FFmpeg with four threads and software decode; Playfin claims H.264/HEVC/VP9/AV1 direct | Custom FFmpeg decode thread; AV1 rejected; HEVC 10-bit software | OrbisMozi documents a PS4 Pro test and a base-PS4 report for 1080p H.264; Playfin's AV1 claim is a project claim, not hardware evidence in the tree | No wholesale change; keep FFmpeg |
| FFmpeg build | Playfin's `ffmpeg/PKGBUILD` enables `mbedtls`, `https`, `tls`, `tcp`, `hls`, `crypto`, `httpproxy` and uses a CA bundle | `tools/build_ffmpeg_ps4.sh` enables only `file,http`; HLS is HTTP-only | Playfin's recipe is concrete and GPL-compatible; Prism's own comment admits HTTPS HLS is unavailable | Yes: add mbedTLS and TLS protocols |
| libmpv | Playfin/Playtube/pPlay all use libmpv; Playfin enables `tls-verify`, `tls-ca-file`, `http-header-fields`, `access-references` for HLS, and a separate `audioUrl` | No libmpv; one input, one audio queue | libmpv solves HLS, TLS, separate YouTube audio, tracks and subtitles at once; it is a large second rendering/audio stack | Evaluate only after FFmpeg route; do not add now |
| Native AvPlayer | Prism has `video_avplayer.cpp`; Playfin does not use it for network HLS | AvPlayer is hardware H.264/MP4 only; HTTPS `AddSource` fails on FW 11.02 (Prism comment) | Keep as an optional fast path, never for HLS | No |
| Audio output/resampling | OrbisMozi converts every frame to 48 kHz stereo with swresample and rebuilds the resampler on rate/layout change; Prism has the same model | FFmpeg backend converts DTS/TrueHD/FLAC/Opus to PCM | OrbisMozi's code is simple and hardware-reported; Prism's resampler recovery was already fixed in 1.9.2 | No new change |
| A/V sync | OrbisMozi: audio is master, frames >100 ms late dropped, diagnostics show A/V offset | Audio queue is master; one late frame retained, older dropped; diagnostics log skew | Equivalent design; no evidence Prism's threshold is wrong | Compare measurements, not code |
| Multiple audio/subtitles | libmpv exposes tracks; Playfin adds external subtitles | Prism has its own track/cue handling | Both work; Prism's image subtitle path is narrower | No |
| Separate audio/video | Playtube `Engine::load(url, start, audioUrl)`; Playfin uses it for YouTube-like sources | Prism opens one URL only | Required for YouTube 1080p; not required for Jellyfin | Later, as a second audio input |
| HLS/HTTPS | Playfin: mbedTLS + CA file. PStream: local `sceHttp` HLS proxy, but its `skipSslCallback` returns success for every error, which disables verification | FFmpeg HTTP HLS only; direct HTTPS files go through SceHttp/curl | PStream's TLS bypass is unacceptable; Playfin's verified route is the model | Yes: verified mbedTLS, never disable validation |
| Buffering/recovery | Playfin sets `stream-lavf-o reconnect=1,reconnect_streamed=1,reconnect_delay_max=5`; GMCA adds read-ahead and torrent prefetch | RangeReader retries; FFmpeg HLS has no reconnect options | Playfin's options are concrete; HLS recovery is missing in Prism | Yes: HLS reconnect options and tests |
| Seeking/resume | Playfin uses mpv `start`; OrbisMozi seeks by flushing queues; Prism uses `av_seek_frame` with fallback | Prism already handles failed seeks and resume past end | Comparable | No |
| Decoder lifecycle | Playfin frees render context before mpv core; OrbisMozi joins threads and frees all contexts | Prism aborts reader, joins decode thread, frees contexts/IO | Prism's cleanup is explicit; leak test still needed | Add regression instrumentation |
| Jellyfin auth/PlaybackInfo | Playfin `client.cpp` sends `EnableDirectPlay`, `EnableDirectStream`, `AllowVideoStreamCopy`, `AllowAudioStreamCopy`, device profile limits 1080p | Prism sends PlaybackInfo and parses MediaSources | Prism lacks Playfin's explicit 1080p device profile; it can select 4K direct | Yes: quality-aware choice |
| Direct/remux/transcode | Playfin device profile: direct containers/codecs, HLS H.264/AAC fallback, `MaxWidth/Height` | Prism picks DirectPlay first, only rejects AV1, then HLS | A 4K HEVC DirectPlay can beat a 1080p copy; no bitrate/resolution ranking | Yes: rank copies |
| Stremio add-ons | JoPlay supports add-ons; GMCA has a Stremio backend with account/addons; Navinas is the Stremio PS4 ancestor | Prism has a mature Stremio client, Board, torrents | Prism is ahead here | No |
| Metadata/episode matching | GMCA pivots on `guid` (Plex/Jellyfin provider ids/Stremio IMDb); Playfin uses Jellyfin ids | Prism has `media_resolver` with IMDb then strict title/year and confirmed matches | Prism's rules are stricter than GMCA's | Keep; add conflicting-id tests |
| Source ranking/fallback | GMCA sorts quality then torrents, falls back up to 3; Playfin chooses direct then transcode | Prism ranks Stremio streams and has same-server copy/transcode fallback | Cross-provider fallback is missing | Yes, if feasible |
| Library/collection sync | GMCA maps Plex watchlist, Jellyfin favorites, Stremio library behind capabilities | Prism has per-profile collections and mirrors watched to Stremio/Jellyfin | Prism is provider-independent; no evidence of a sync bug | Test only |
| Controller UI | All references are controller-first; Prism has a custom UI | Prism has four themes and focus handling | No headless screenshots in this environment yet | Xvfb checks |
| Artwork/cache | Playfin caches images and uses server trickplay | Prism has artwork cache | Not compared deeply | No |
| Provider architecture | GMCA `media::Backend` + `Capabilities` is the clearest published contract | Prism `providers::Kind` + `capabilities()` + `CardSource` is similar but server client is Jellyfin-specific | GMCA is a useful blueprint for Plex/Emby | Document only in this stability mission |
| Crash diagnostics | Playfin/Playtube write `/data/<app>/...log` and crash reports; OrbisMozi logs every start | Prism writes diagnostics and logs | Equivalent | No |

## Confirmed versus claimed

- **Hardware-reported:** OrbisMozi says tested on a PS4 Pro and reported on a base
  PS4 for 1080p H.264 over Samba. GMCA says its PS4 features were tested on
  GoldHEN. These are project claims, not evidence reproducible here.
- **Source-verifiable:** Playfin's mbedTLS/FFmpeg configure line, CA file,
  HLS `access-references`, reconnect options and 1080p device profile; PStream's
  local proxy and its verification bypass; OrbisMozi's audio-master clock and
  100 ms drop; Playtube's separate `audioUrl`.
- **Not verifiable:** JoPlay and jtplay playback internals; JoPlay publishes no
  source, and jtplay's published tree has no player source.
- **No physical PS4 testing was performed for this report.**

## Adopted this pass

1. Verified HTTPS for FFmpeg HLS using mbedTLS (Playfin's recipe), with a
   bundled Mozilla CA list and `tls_verify=1`; never a verification bypass.
2. HLS reconnect options for transient segment/network failures.
3. Resolution/bitrate-aware Jellyfin copy choice: prefer a reliable 1080p copy
   over a 4K direct copy when both are offered.
4. Fail clearly when a stream has audio but no decodable video, instead of
   showing a black picture.
5. Regression tests for each pure decision.
6. Switchfin PS4 device profile: 1080p height cap and a bounded streaming
   bitrate, so a 4K-only copy becomes a 1080p transcode rather than a direct
   stream the console cannot sustain. Implemented in `jellyfin::fetch_playback`
   with `jellyfin_playback_profile_caps_ps4_to_1080p`; Switchfin revision
   `b0512dd` inspected 2026-12-06.

## Rejected

- libmpv as a wholesale replacement in this pass: large dependency and a second
  renderer/audio stack, with no hardware measurement available.
- PStream's certificate bypass: it defeats the purpose of HTTPS.
- Copying Playfin/Playtube applications wholesale: both are GPL-3.0, but their
  UI, storage and platform layers are not Prism's architecture.
