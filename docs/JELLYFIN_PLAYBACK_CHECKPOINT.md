# Remote Jellyfin playback checkpoint

Reports from alpha 1.2.12: picture and audio lag on remote servers, with one
server substantially worse than another. This does not establish a root cause:
server-side transcoding, source format, bandwidth, latency and PS4 decoding
all need to be distinguished.

Dev fixes: honor configured playback height when requesting Jellyfin/Emby
PlaybackInfo, advertise matching maximum streaming bitrates (480p 2.5 Mbps,
720p 5 Mbps, 1080p/default 12 Mbps), prefer compatible bounded sources, and
request a server HLS transcode when an oversized copy and supported backend
make that appropriate. Same-source alternate delivery routes are eligible for
fallback. Hardware-only playback cannot consume HLS. Servers that cannot
transcode may still return an oversized direct source; the limit is not a
guarantee of network performance.

Physical console test matrix:
- Compare the same title/codec on each server, with the same PS4 and network.
- Start with 720p, then 480p on the worse server. Record whether both A/V lag
  and whether Jellyfin dashboard identifies Direct Play or Transcoding.
- Compare with an official Jellyfin client on the same network; if the server
  owner can help, check transcode speed, resource use and outbound bandwidth.
- Export Prism diagnostics after a failed/laggy session; keep credentials and
  server identifiers private.
- Confirm seek/restart, next episode, same-source fallback and no regressions
  on the better server. A sustained-playback test is required before beta.
