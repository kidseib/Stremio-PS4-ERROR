# YouTube quality follow-up — Alpha 1.2.12 feedback

Owner reports 360p as the only playable option. Source review confirmed the
single-input decoder cannot consume separate audio/video formats, and the
resolver kept the first muxed response regardless of later higher heights.
The Details UI also constructed just one source.

Changes on dev:
- Rank the already-returned muxed responses across existing requests rather
  than retaining the first one; prefer the highest within the requested cap.
- List each distinct playable muxed H.264/AAC height up to 1080p in Sources.
  Preserve the URL/header pairing. Expose an offered HLS manifest separately
  for FFmpeg without claiming a specific resolution or automatic ABR.
- Do not mistake an HLS route for an unsupported separate audio/video pair.
- No new client identities, restriction bypasses or account credentials.
  Separate audio/video playback remains unimplemented.

Local fake HTTP fixtures: 12 YouTube tests passed, including 360p first/720p
later, multiple source choices, and HLS combined with adaptive-only formats.
Syntax checks and full CI are separate gates. No live provider or physical PS4
HD playback verified. If a video still has only a compatible 360p route, show
only what is actually playable; do not advertise unavailable HD.
