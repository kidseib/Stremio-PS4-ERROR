# YouTube account linking: follow-on implementation contract

This is the supported account-sync design. The YouTube sidebar hub (also under Connected Services → YouTube) implements the official read-only device flow. It requires a Google TV/limited-input OAuth client, retains tokens only in memory, and never connects account credentials to the public playback resolver. Physical PS4 operation and a compliant account-playback design remain release gates.
Keep authentication, account data and playback transport separate. Do not
attach credentials to the current public-video resolver or forward OAuth
tokens to a media CDN.

## Owner setup gate

1. Create a Google Cloud project for Prism; enable YouTube Data API v3.
2. Configure OAuth consent, privacy policy, test users, and as applicable
   verification. Create OAuth credentials for TVs and limited-input devices.
3. Download the TV OAuth client JSON. Either enter the client ID and secret directly in Prism (YouTube → Cross → setup), or rename the file to `youtube_oauth_client.json` and place it in `/data/prism_ps4/` or the root of a USB drive. Prism also accepts `installed`, `web` and flat client_id/client_secret JSON. Do not commit credentials or tokens to the public repository. An installed client is not a confidential server.
4. Start with the least-privilege `youtube.readonly` scope. No Google password,
   copied browser cookie, third-party client identity, or password entry on PS4.

Official reference:
https://developers.google.com/identity/protocols/oauth2/limited-input-device

## User experience

Sidebar -> YouTube -> Cross. If no OAuth client is saved, Prism asks for the client ID and secret once and writes `youtube_oauth_client.json` to the data folder. With a saved client, Cross starts the device flow (Square opens guest search). The approval screen shows a locally generated QR code for the Google verification URL plus the short code and expiry, so a phone can scan instead of typing the URL. On PS4 show the official
verification URL plus short code and expiry countdown; the user approves on a
phone or PC. Poll Google's token endpoint only at the prescribed interval.
Handle cancellation, pending authorization, slow-down, expiry, refusal,
network unavailability, sign-out and refresh explicitly. Show the actual
channel selected by the user; don't infer a channel solely from email.

After authorization, YouTube lists subscriptions, channel uploads and playlists
belonging to that account, including supported private playlists. Playlist and channel videos are read-only metadata in this build; playback is not connected to account data. Keep the signed-out public
browser as a distinct mode. Never implicitly write a user's playlists or
subscriptions, and never claim an account is synced until authorized API
requests succeed.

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
