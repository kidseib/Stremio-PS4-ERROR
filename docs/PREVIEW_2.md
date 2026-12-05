# Catalog Stream 1.2.0 Preview 2

> **Historical.** This was the Catalog Stream package under title `CSTV12642`.
> From Prism 1.6.0 the app has its own title, `PRSM00001`, and installs beside
> Catalog Stream. The steps below still describe the 1.2.0 package.

## Board synchronization

Preview 1 could discard a received Board vector when the catalog feature
field was absent or false. Preview 2 reads an explicit vector already
returned by the authenticated user API and never attempts to unlock or
write account features.

The official Board settings assign ordinal IDs by descriptor and manifest
order. The sign is visibility, the array index is display order, and an
optional string replaces the display name. IDs and types distinguish
catalogs that share a name. Required extras, calendar and episode notification
catalogs are excluded from the current ordinal sequence. Duplicate manifest
IDs use the first entry. The older ordinal sequence is accepted only when
a complete legacy permutation can be remapped. [Official Board plan](https://github.com/Stremio/stremio-core/blob/4c1afd424e758c72e36f7a7c647f3b4aa740629c/src/models/common/board.rs) · [Official ordering and migration](https://github.com/Stremio/stremio-core/blob/4c1afd424e758c72e36f7a7c647f3b4aa740629c/src/types/content_settings/content_settings_bucket.rs)

Missing preferences produce a visible fallback status. Partial preferences
show unmatched catalogs. Duplicate, invalid, or out-of-range weights are
reported and never silently applied. On a transient failure a complete,
profile-matched snapshot can be reused only with the same ordered inventory.
When the inventory changes and the server returns exactly the same saved
weights, the app holds the Board and reports a suspected stale sequence.
The API supplies ordinal IDs without an inventory version, so the client
cannot independently recognize every same-count reorder on first sign-in.

Profiles are selected in **Settings → Add-ons & Catalogs → Switch Stremio
profile**. Authentication uses the official profile endpoint and the returned
profile token supplies both library and catalog requests. Profile caches and
in-flight callbacks are cleared at a switch. PINs are sent to Stremio and are
never stored. The picker does not implement inactivity re-locking or validate
Kids profile restrictions. [Official profile switch](https://github.com/Stremio/stremio-core/blob/4c1afd424e758c72e36f7a7c647f3b4aa740629c/src/models/ctx/update_profile.rs)

## Reproduce and export

1. Install **Catalog Stream - Unofficial**, title ID `CSTV12642`, beside the
   original and sign in again. The old install and its files are independent.
2. In official desktop Stremio, confirm the active profile. Hide some Board
   catalogs while leaving others from the same add-ons visible. Rename and
   move a visible catalog. On PS4 press Square on Home or use **Refresh
   Add-ons & Catalogs**.
3. In **Check Catalog Status** record the source, last complete live sync,
   installed/visible/hidden/unmatched/failed counts, and the signed weight and
   configured order of the rows you changed.
4. If results differ, choose **Export sanitized diagnostics**. Retrieve
   `/data/catalog_stream_ps4/diagnostics.txt` using your existing PS4 file
   transfer method. The export includes counts, ordinals, timestamps,
   sanitized HTTP status and playback state events. It omits catalog names,
   profile identifiers, URLs, headers, tokens, PINs, and body/error text.
5. For NoTorrent, open a title, try a source, note the on-screen provider
   error, and export again. Stream HTTP events describe request status.
   Range probes indicate whether the provider supplied a length and returned
   a byte range. HTTP 401/403 and 429 are reported as denial or rate limits.
   For comparison, try the same file using the base app's same decoder choice.

## Playback

The PS4 range reader now resolves scheme-relative and query-only redirects.
Automatic reattempts stop on authorization failures and rate limits. Board
request scheduling and artwork upload work pause while playing. Preview 1
did not change the decode pipeline relative to upstream v1.1.0. The NoTorrent
service and console frame pacing still need physical comparison.

**Settings → Playback → Smart Stream Selection** controls compatibility
sorting, preferred resolution, visibility of known unsupported streams, and
optional source fallback. Ratings use advertised tags when evidence is weak.
FFmpeg gathers actual format parameters during normal asynchronous opening,
so recommendation history can correct mislabeled sources without prefetching
stream URLs. AV1, 10-bit or HDR and high-resolution/high-frame-rate software
streams can be playable with more decode or display overhead. Unproven
performance concerns appear as **May Stutter**. Fallback is off by default
and tries at most two other available streams from the active add-on view.
This is original code informed by JoPlay's public description. [JoPlay](https://github.com/JVK3R/JoPlay#readme)

Fixtures cover successful and malformed account replies, cache and profile
isolation, hidden rows, redirects, mislabeled or incomplete streams, and
compatibility history. A complete live Stremio or NoTorrent comparison and
physical testing of this build remain pending.
