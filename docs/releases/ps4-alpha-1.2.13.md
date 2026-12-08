# Playback reliability

- Same-server and exact configured add-on autoplay before universal fallback.
- Bounded continuation waits, cancellation, episode ownership checks.
- Release old decoder before successor opens; detach PS4 workers; surface audio output failures and drain partial final audio buffers.
- Regression fixture for duplicate add-on display names and missing preferred add-on.

- Fixed out-of-order server episode lists: choose the earliest unwatched regular episode and never autoplay backwards or replay duplicate episode numbers. Regression reproduced four failed checks before the fix.

Console endurance and actual transition latency remain unverified. Roll back to Alpha 1.2.12 if necessary.
