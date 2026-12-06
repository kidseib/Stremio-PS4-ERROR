# Roadmap

The current release and rollback packages are in
[HANDOFF.md](HANDOFF.md). Provider work is described in
[docs/PROVIDER_PIPELINE.md](docs/PROVIDER_PIPELINE.md).

## Now

- Physical PS4 validation of Alpha 1.2.3: direct play, HLS transcode, DTS audio,
  autoplay and multi-server Play Best.
- Screen-by-screen provider matrix and rendered UI checks on a desktop display.

## Next

1. Extract the server adapter used by the resolver and play path.
2. Emby through that adapter (closest to Jellyfin).
3. Plex through the same adapter.
4. YouTube data layer ported from PlayTubePS4; muxed/HLS playback first, then a
   second audio input for separate 1080p streams.
5. Re-evaluate libmpv only if FFmpeg cannot meet the 1080p target.

No paid dependency, mandatory hosting or web rewrite is planned.
