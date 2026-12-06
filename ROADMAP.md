# Roadmap

The authoritative completed, partial and outstanding list is
[docs/ROADMAP.md](docs/ROADMAP.md). Release packages and rollbacks are in
[HANDOFF.md](HANDOFF.md); provider work is in
[docs/PROVIDER_PIPELINE.md](docs/PROVIDER_PIPELINE.md).

## Current release

Prism Alpha 1.2.4 (`ps4-alpha-1.2.4`, internal 1.9.3) is published. It adds
verified HTTPS HLS transcoding, 1080p/bitrate-aware Jellyfin copy ranking and
cross-provider fallback after a source is exhausted.

## Next

1. Physical PS4 validation of Alpha 1.2.4.
2. Screen-by-screen provider matrix and rendered UI checks.
3. Extract the server adapter, then Emby and Plex.
4. Port PlayTubePS4's YouTube data layer; muxed/HLS first, separate audio later.
