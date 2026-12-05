# Prism bug ledger — Alpha 1.2.3

Severity: S1 blocks playback or plays wrong content; S2 major feature broken;
S3 degraded behaviour or edge case; S4 cosmetic.

| ID | Sev | Subsystem | Status |
|---|---|---|---|
| PRISM-123-01 | S2 | Media identity | Fixed |

## PRISM-123-01 — IMDb ids with suffixes accepted as exact ids

- **Severity:** S2.
- **Subsystem:** `media_resolver`, Details target construction.
- **Reproduction:** An episode or custom meta id shaped like `tt1234567:1:2`
  passes the current `rfind("tt", 0)` check. The resolver then queries the
  server for `Imdb.tt1234567:1:2`, which no server stores, so a title that does
  exist is reported as absent. The inverse risk is accepting a malformed id and
  marking the first server result `IDENTIFIED` without checking the returned
  item's id.
- **Root cause:** Id validity is a prefix check, not `tt` + digits, and the
  id-lookup result is not re-validated against the requested id.
- **Fix:** `media_resolver::valid_imdb_id` now requires `tt` plus 7-10 digits.
  Details only passes a validated id. Identifier lookups are re-checked: a
  returned item with a conflicting id is rejected, and an item without ids is
  accepted only on exact title + year and is marked `TITLE_ONLY`, not
  `IDENTIFIED`. The first agreeing item is chosen instead of the first item.
- **Regression test:** `resolver_accepts_only_a_bare_imdb_id` and
  `resolver_does_not_send_an_episode_meta_id_as_an_imdb_id`.
- **Verification:** 219 checks, 0 failed; desktop build clean.

### PRISM-123-02 — DTS/TrueHD copies refused as unplayable (S2, playback)

- **Symptom:** A Jellyfin movie whose only audio track is DTS, TrueHD, FLAC or
  Opus is rejected with "the PS4 cannot output" even though the default player
  is FFmpeg software decoding, which includes those decoders.
- **Root cause:** `audio_codec_playable()` was written for the optional
  sceAvPlayer backend but applied to every backend.
- **Fix:** The FFmpeg list accepts the decoders the console build includes.
  A separate hardware list (AAC/MP3/AC-3/E-AC-3) is used only when
  `backend=avplayer` is selected. Hardware video checks also require MP4/H.264.
- **Regression test:** DTS source is playable in software, not on hardware;
  TrueHD/DTS audio codec assertions.

### PRISM-123-03 — Jellyfin transcodes were never playable (S1, playback)

- **Symptom:** A source the server must transcode only produced "this player
  cannot open HLS yet". AV1-only titles had no route at all.
- **Root cause:** The player fed every network URL through a byte-range reader.
  An HLS playlist is a list of separate segment requests, so it cannot be read
  that way; no transcode profile was advertised either.
- **Fix:** PlaybackInfo now advertises an HLS/H.264/AAC transcode profile.
  `choose_source()` prefers DirectPlay, then DirectStream, then a transcode (not
  on the AvPlayer backend, which has no HLS reader). The FFmpeg player detects
  `.m3u8` and lets FFmpeg fetch the playlist and segments itself, passing the
  provider's auth headers. PS4 FFmpeg builds enable HTTP for this path.
- **Regression test:** `jellyfin_choose_source_prefers_direct_and_falls_back_to_hls`,
  `jellyfin_choose_source_transcodes_av1_and_incompatible_audio`.
- **Transport check:** generated a real HLS playlist/TS segment from the repo
  fixture, served it over HTTP requiring an auth header, and opened it with
  libavformat using the same `headers` option: 2 streams, 213 packets, segment
  request carried the header. This is a desktop transport check, not a PS4
  playback verification.
