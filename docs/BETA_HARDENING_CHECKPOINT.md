# Beta hardening checkpoint (8 December 2026)

Development only; public Alpha 1.2.12 (internal 1.9.11) remains unchanged.

- Confirmed cross-server matches are now keyed by title, connection and
  profile. Another viewer cannot overwrite or inherit a viewer's choice.
  Legacy unowned mappings remain stored but require reconfirmation.
- Atomic replacement of the confirmed-match file uses the platform helper
  and reports replacement failure rather than falling back to truncation.
- Episode lookup rejects a mismatched series ID even when season/episode
  numbers coincide, across exact-ID, remembered and title-match paths.
- Shareable failure-attempt diagnostics use fixed provider categories, not
  arbitrary server/add-on names that could contain personal information.

Verification: 268 tests, zero failures in a fresh C++17 unit build of the
CMake unit sources except the bidi suite and implementation (graphics/text
dependencies unavailable locally; opaque header declarations only in scratch).
Syntax checks for Details and provider playback passed. Source/version
policy checks and diff checks passed. The full CI and PS4 hardware gates
remain pending; no version stamp or package change is included.

Hardware check: confirm the same TV series through two servers, let a next
episode advance, then switch profiles and confirm choices remain separate.
Review a diagnostic export after a forced source error: it should contain
provider categories only, not custom server names. Continue the 1.2.12
hardware acceptance checklist before beta.
