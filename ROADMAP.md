# Roadmap

The authoritative completed, partial and outstanding list is
[docs/ROADMAP.md](docs/ROADMAP.md). Release packages and rollbacks are in
[HANDOFF.md](HANDOFF.md); provider work is in
[docs/PROVIDER_PIPELINE.md](docs/PROVIDER_PIPELINE.md).

## Current release

Prism Alpha 1.2.8 (`ps4-alpha-1.2.8`, internal 1.9.7) is the next package. It
finishes the Discover blending pass: provider changes refresh the grid,
duplicate copies carry a source count, server-only Details shows server
metadata without a false add-on error, and merged watched state reaches Stremio.

## Next

1. Physical PS4 validation of Alpha 1.2.8.
2. Page every native library into Discover with a combined sort.
3. Screen-by-screen provider matrix and rendered UI checks.
4. Extract the server adapter, then Emby and Plex.
5. Port PlayTubePS4's YouTube data layer; muxed/HLS first, separate audio later.
