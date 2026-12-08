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

## Follow-up: wired gigabit and suspected 4K original

Owner reports the slower movie may have been its 4K version. Native
negotiation now rejects direct copies over 1920x1088 (1088 is coded padding)
regardless of the preference or bitrate. Cropped UHD is caught by width.
A bounded HD route or server-provided HLS transcode may still be attempted;
raw UHD is excluded from every fallback list, and the PS4 decoder checks
actual dimensions if a server or add-on misreports them. Plex quality
targets use kbps and explicit resolution. Explicit 480p/720p preferences
do not silently fall back to larger native copies; at 1080p, the bitrate
target remains advisory if the only dimension-safe copy exceeds it.
Old saved 2160p preferences load as 1080p. Play Best will never select a
known oversized add-on stream, even with prior success history.

Diagnostics: native-route fields are original source width, height and route
(1 direct, 2 remux, 3 transcode); provider-attempt logs each actual opening,
with provider kind, route and backend. No title, server URL, or credentials
are included. Actual transcode output dimensions are verified at playback.
Retest the exact movie on both servers; if transcode fails, check whether the
server account is allowed to transcode and whether it can sustain real time.
