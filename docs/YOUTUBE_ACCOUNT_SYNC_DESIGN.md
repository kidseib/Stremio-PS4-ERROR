# YouTube account linking: follow-on implementation contract

This is the supported account-sync design, **not a completed sign-in feature**. The dev branch contains an experimental, read-only device-flow screen in the YouTube sidebar hub (also under Connected Services → YouTube); it requires an owner-configured OAuth client, retains tokens only in memory, and does not connect account data or credentials to the public playback resolver. Real authentication, PS4 operation, and a compliant playback design remain release gates.
Keep authentication, account data and playback transport separate. Do not
attach credentials to the current public-video resolver or forward OAuth
tokens to a media CDN.

## Owner setup gate

1. Create a Google Cloud project for Prism; enable YouTube Data API v3.
2. Configure OAuth consent, privacy policy, test users, and as applicable
   verification. Create OAuth credentials for TVs and limited-input devices.
3. Download the TV OAuth client JSON, rename it to `youtube_oauth_client.json` and copy it to `/data/prism_ps4/youtube_oauth_client.json` on the PS4. Restart Prism. Both Google’s installed-client JSON and a flat client_id/client_secret JSON are accepted; do not commit credentials or tokens
   to the public repository. An installed client is not a confidential server.
4. Start with the least-privilege `youtube.readonly` scope. No Google password,
   copied browser cookie, third-party client identity, or password entry on PS4.

Official reference:
https://developers.google.com/identity/protocols/oauth2/limited-input-device

## User experience

Sidebar -> YouTube -> Cross to link account (Square opens guest search). On PS4 show the official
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
