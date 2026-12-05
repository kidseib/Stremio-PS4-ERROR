# Board synchronization

> **Historical.** This records the Catalog Stream 1.2.0 baseline and the Board
> behaviour it introduced. Board sync now lives in Prism's Stremio facade (see
> `ARCHITECTURE.md`), and the 1.2.0 package installed under Catalog Stream's
> title `CSTV12642`; it is not a Prism build.

The package is based on Navinas3460's v1.1.0 tag at `7dc904c`. The
tag was used even though its checked-in VERSION still read 1.0.6. The
preview reports 1.2.0 and uses the existing PS4 title ID so it can be
tested as an update. [Upstream v1.1.0](https://github.com/Navinas3460/Stremio-PS4/releases/tag/v1.1.0)

## Official client behavior

- Stremio core sends `POST /api/getUser` with `type: "GetUser"` and the
  active session's `authKey`. The successful result is a user object.
  For accounts with catalog customization, the Board weights are in
  `premiumPrefs.catalogWeights.board`. A live request with an invalid
  key returned error code 1, `Session does not exist`. Success payloads
  were checked against the upstream source and tests and exercised with
  fixtures. [API requests](https://github.com/Stremio/stremio-core/blob/4c1afd424e758c72e36f7a7c647f3b4aa740629c/src/types/api/request.rs) · [User preferences](https://github.com/Stremio/stremio-core/blob/4c1afd424e758c72e36f7a7c647f3b4aa740629c/src/types/profile/premium_prefs.rs)
- A weight is a one-based ID in the eligible add-on and manifest order.
  A negative value hides that row and a pair `[id, title]` stores its
  custom display title. The array position gives display order. The
  Board list omits catalogs with required parameters, episode-notification
  catalogs and calendar catalogs. The client also translates complete
  older weight lists that included certain catalogs with required
  parameters. [Weight format and migration](https://github.com/Stremio/stremio-core/blob/4c1afd424e758c72e36f7a7c647f3b4aa740629c/src/types/content_settings/content_settings_bucket.rs) · [Official Board selection](https://github.com/Stremio/stremio-core/blob/4c1afd424e758c72e36f7a7c647f3b4aa740629c/src/models/common/board.rs)
- Stremio now offers up to three profiles on free accounts. Its core
  switches profiles through `premiumPrefs/authenticateProfile`, sending
  the master session key, the profile ID and the PIN when needed.
  The returned profile key is the session for its add-ons, preferences
  and library. Cinemeta Kids is documented under Enhanced Cinemeta.
  This preview reads preferences for the current authenticated user.
  A native profile picker, PIN and lock handling, and live Kids profile
  isolation remain unverified and are outside this preview.
  [Profile switch implementation](https://github.com/Stremio/stremio-core/blob/4c1afd424e758c72e36f7a7c647f3b4aa740629c/src/models/ctx/update_profile.rs) · [Free profiles announcement](https://blog.stremio.com/black-friday-deal-and-new-free-features/) · [Cinemeta Kids announcement](https://blog.stremio.com/stremio-supporters-a-way-to-sustain-our-development/)

## PS4 implementation comparison

| Implementation | Relevant findings |
| --- | --- |
| [Navinas3460 v1.1.0](https://github.com/Navinas3460/Stremio-PS4/tree/v1.1.0) | GPLv3 native client with asynchronous HTTP, working account-backed add-on catalogs and existing artwork eviction. Its Board originally enumerated the add-on manifests directly. |
| [porttaco v1.03 source archive](https://github.com/porttaco/unofficial-stremio-ps4/releases/tag/v1.03) | The archive includes GPLv3. It uses generation checks to discard stale work and limits artwork requests to nearby cards. It schedules one job per catalog and rebuilds the card model on each result. It calls `getUser` but its Board ignores catalog weights. |
| [JavaScript-X public source](https://github.com/JavaScript-X/stremio-ps4/tree/391575efb057f88394f22e9cea8cdb91a75ae207) | PolyForm Noncommercial. It uses a fixed Cinemeta and Public Domain catalog fetch path while loading account add-on URLs separately. An exact public v4.04 tag was unavailable, so the audit uses the cited main revision. |

No reference implementation code was imported. The Board mapping follows the
MIT-licensed Stremio core, whose attribution is bundled with the base client.

## Physical testing on PS4

1. Set several duplicate catalog names, reorder rows and hide some in
   desktop Stremio. Install the preview, sign in and compare Home.
2. Change the settings on desktop while the PS4 app is open and press
   Square on Home to refresh. Confirm the new order, names and visibility.
3. Compare startup, D-pad navigation and late rows with 16, 32, 64 and
   100+ eligible catalogs. Open Discover and search, resume a video,
   and check the resulting progress on desktop.
4. Restart and try a temporary network failure. A user-record failure can
   reuse the saved preferences against the same catalog inventory.
   Whole add-on sync failures show an error with a retry prompt.
5. Sign out and sign in with a different account. Verify that its Board
   and library are independent of the previous session.

The desktop tests cover account data loading with fixtures. They cannot
measure console frame times, validate a live paid or feature-enabled
account, or verify installation and playback on the target PS4.
