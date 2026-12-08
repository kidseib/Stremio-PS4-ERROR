# YouTube account linking: follow-on implementation contract

This is the supported account-sync design. The YouTube sidebar hub (also under
Connected Services → YouTube) implements Google's device authorization flow.
It ships with a built-in YouTube TV client so signing in needs no Google Cloud
project or client-ID entry. Tokens stay in memory. Account video entries open
the shared Details page and play through the public resolver by video ID; the
OAuth token is never forwarded to a media CDN.

## Built-in client and override

Prism uses the public YouTube TV OAuth client that PlayTubePS4 ships (GPL-3.0,
`src/youtube/auth.cpp`). Google restricts that client to YouTube's own device
endpoints and the `https://www.googleapis.com/auth/youtube` scope, so Prism
requests that scope for the built-in client. Prism only calls read endpoints
(subscriptions, playlists, playlist items, channel uploads) with the token.

An owner can override the built-in client without rebuilding:

1. Put `youtube_oauth_client.json` in `/data/prism_ps4/` or the root of a USB
   drive (also `/Prism/` on USB). Prism accepts `installed`, `web` and flat
   `client_id`/`client_secret` JSON.
2. Or press **Options → Client** on the signed-out YouTube screen and enter a
   TV OAuth client ID and secret. This writes the same file.
3. Or set `PRISM_YOUTUBE_CLIENT_ID` and `PRISM_YOUTUBE_CLIENT_SECRET`.

A custom client uses Google's `oauth2.googleapis.com` device endpoints and the
least-privilege `youtube.readonly` scope. Do not commit credentials or tokens.

Official reference:
https://developers.google.com/identity/protocols/oauth2/limited-input-device

## User experience

Sidebar -> YouTube -> Cross. Cross immediately requests a device code and shows
a locally generated QR for the Google verification URL, plus the short code and
expiry. Scan with a phone, approve, and Prism polls at Google's prescribed
interval. Square opens guest search; Options opens a custom-client override.
Cancellation, pending, slow-down, expiry, refusal, network failure, sign-out and
refresh are explicit states.

After authorization, YouTube lists subscriptions, channel uploads and playlists
belonging to that account, including supported private playlists. Opening a
playlist video pushes the shared Details page; Play Best resolves the video ID
through the public InnerTube provider without sending the OAuth token. Keep the
signed-out public browser as a distinct mode. Never implicitly write a user's
playlists or subscriptions, and never claim an account is synced until
authorized API requests succeed.

References:
- https://developers.google.com/youtube/data/reference/rest/v3/subscriptions/list
- https://developers.google.com/youtube/data/reference/rest/v3/playlists/list
- https://developers.google.com/youtube/data/reference/rest/v3/playlistItems/list

## Scope boundary

The public YouTube Data API does not expose the actual Watch History or
Watch Later entries; those lists return empty, as documented in the API's
revision history (September 15, 2016). Prism should provide its own clearly
labelled local history, Continue Watching, and queue rather than promising
full native YouTube history synchronization. Do not imply an OAuth token
automatically permits playback of restricted or unavailable media.

https://developers.google.com/youtube/data/revision_history

Review the API policies, OAuth compliance, and approved playback methods
before distribution. Device flow authorization is for API access, not a way to
bypass playback restrictions.

## Engineering acceptance criteria

- Device-flow unit fixtures: denied permissions, pending and slow-down,
  expired code, temporary HTTP failure, malformed response, refresh failure,
  and cancellation after leaving the account screen; a cancelled session must
  never relink itself when its late response arrives.
- Store account credentials in an isolated profile-scoped store, use secure
  OS storage where available, never log codes/tokens, bound on-disk data, and
  revoke/delete credentials on unlink. Verify the console storage threat model.
- Auth headers only to the intended official Google API origins, never addon
  hosts, CDN URLs, redirect destinations outside the allowlist or diagnostics.
- Enforce existing profile policy at request and display time; no unrestricted
  recommendations or playlist content should appear on a restricted profile.
- API pagination/quotas, bounded caching, empty and error states, controller
  navigation, offline state, and account switch isolation.
- Live owner test against the configured project, then physical PS4 tests.
  A successful mock request is not evidence of working Google sign-in. Tokens are session-only; sign-in is required again after restarting Prism.
