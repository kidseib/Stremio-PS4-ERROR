# Provider port map — what came from PS4Flix, and what did not

The 1.5.0 mission allows reusing the earlier multi-provider work as source
material. This is the honest record of what was read, what was adapted and
what was written fresh, so a reviewer can check the provenance of every
provider rule in Prism.

- Reference repository: `kidseib/gamepad-media-center-aggregator`
- Branch inspected: `cinema-development`
- Pinned commit inspected: `13f45eea4fad55778419944cb285e58f5d55d6c2`
  (`git -C /tmp/ps4flix rev-parse HEAD` after checking that commit out)
- Licence: Apache-2.0 (`LICENSE` at that commit). Prism is GPLv3; only the
  rules and API shapes below were adapted, and no PS4Flix file, asset, class or
  UI code was copied into Prism. Nothing was pushed to the reference repo.

## Adapted (rule, not code)

| Reference | What it pins down | Prism equivalent |
|---|---|---|
| `app/include/api/aggregate/identity.hpp` | Index-based source ids break when sources reorder; ids must name a stable source, and a missing source must never resolve to whoever now holds the old position (`kMissingSource`, no credential borrowing). | `src/providers/connection_store.*`: a connection has a generated stable `id` that survives renaming, reordering, disabling and reconnect. `find(id)` returns `nullptr` — never the next connection — and the rail order is separate from identity. |
| `app/include/api/aggregate/fanout.hpp` | A multi-source request completes exactly once: either every source answers or a deadline expires, and a late/duplicate callback must not finish it early. | Not shipped in 1.5.0 (no unified views yet). The invariant is recorded for Milestone D; the independent path never fans out. |
| `app/include/api/aggregate/merge.hpp` | Merge on identity, never on a bare title; episodes need season/episode; later sightings only enrich and append sources. | Not shipped yet (opt-in unification is Milestone D). Current provider pages are strictly source-scoped. |
| `app/src/api/aggregate/source_routing.cpp` | A source-scoped route: no playback URL and no credentials for a source that is switched off. | `ProviderScreen` holds its own `Connection` copy and builds playback only for that connection; the player receives the token header of the connection that was played and reports progress there. |
| `app/include/api/jellyfin/auth.hpp`, `app/src/api/jellyfin/backend.cpp`, `types.hpp` | API shapes: `POST /Users/AuthenticateByName` with `MediaBrowser Client/Device/DeviceId/Version`, `/Users/{id}/Views`, `/Users/{id}/Items`, `/Shows/{id}/Episodes`, `POST /Items/{id}/PlaybackInfo`, `/Sessions/Playing[/Progress|/Stopped]`, 10,000 ticks per millisecond. | `src/providers/jellyfin.*` implements the same endpoints, mapped to Prism types and milliseconds. |
| Reference playback comment: `parts[0].key = /Videos/{id}/stream?static=true...` | Direct play is the default; transcode is best-effort. | Direct play only: the first source with a direct URL is used, and the UI says when a server offers none. |

`src/ui/provider_details_screen.*` follows the same source-scoped rule for one
title: it fetches that server's `GET /Users/{id}/Items/{id}` for the synopsis
and wide-artwork tag, draws the artwork with that connection's token header,
and offers only that server's play/episode actions. It never merges in a
second connection, and Back returns to the grid it was opened from. The rail's
ordered item list (`src/ui/tab_bar.cpp`) likewise keeps service rows bound to
connection ids, never to positions, and scrolls instead of running under the
profile card.

## Deliberately different

- **Token placement.** The reference appends `api_key=` to playback URLs.
  Prism sends `X-Emby-Token` on every authenticated request, including the
  video stream (`ByteSource` forwards request headers), so tokens never appear
  in URLs, redirect chains or logs.
- **Per-connection state.** The reference reads a global active server through
  `AppConfig`. Prism has no global active server: each page carries the
  connection it belongs to, which is what makes two independent servers safe.
- **UI and playback engine.** Prism keeps its own renderer, controller
  navigation, theme and FFmpeg/AvPlayer player. Borealis, MPV and the PS4Flix
  screens were not brought over.

## Referenced tests (rules re-tested in Prism)

| Reference test | Prism test |
|---|---|
| `tests/test_aggregate_identity.cpp` | `provider_store_removes_only_the_named_connection`, `provider_store_adds_two_servers_with_distinct_ids` |
| `tests/test_aggregate_source_runtime.cpp` (source scope) | `jellyfin_requests_use_the_header_not_the_url`, `jellyfin_playback_turns_server_paths_into_full_urls` |
| `tests/test_aggregate_fanout.cpp` | not ported: unification is not implemented in 1.5.0 |
| `tests/test_aggregate_merge.cpp` | not ported: unification is not implemented in 1.5.0 |

## Still to port when unification lands (Milestone D)

`fanout` exactly-once completion, `identity` escaping for merged ids,
`merge`/`match` conservative rules (media kind + namespaced external ids,
season/episode identity, preserve distinct cuts), and the source-badge
rendering rules. None of them is claimed today.
