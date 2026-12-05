# Prism bug ledger — Alpha 1.2.3

Severity: S1 blocks playback or plays wrong content; S2 major feature broken;
S3 degraded behaviour or edge case; S4 cosmetic.

| ID | Sev | Subsystem | Status |
|---|---|---|---|
| PRISM-123-01 | S2 | Media identity | Investigating |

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
- **Fix:** Pending.
- **Regression test:** Pending.
