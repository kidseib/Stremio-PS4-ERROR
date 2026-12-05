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
