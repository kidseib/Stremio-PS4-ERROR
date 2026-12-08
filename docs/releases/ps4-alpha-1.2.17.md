# Prism Alpha 1.2.17, YouTube QR sign-in without setup

Internal package version 1.9.12. Public channel Alpha 1.2.17.

## YouTube

- Cross on the YouTube screen now starts Google's device flow immediately. There
  is no client-ID or client-secret prompt on a fresh install.
- The screen shows a scannable QR for
  `https://www.google.com/device?user_code=...`, the short code and the expiry.
- The built-in identity is the public YouTube TV OAuth client shipped by
  PlayTubePS4 (GPL-3.0). Google restricts it to YouTube's device endpoints and
  the `https://www.googleapis.com/auth/youtube` scope. Prism uses the token only
  for read endpoints.
- A custom TV OAuth client can still be supplied with **Options → Client**, a
  `youtube_oauth_client.json` file in the data folder or USB root, or
  `PRISM_YOUTUBE_CLIENT_ID`/`PRISM_YOUTUBE_CLIENT_SECRET`. Custom clients use
  Google's device endpoints and `youtube.readonly`.
- Fixed the TV token endpoint returning `authorization_pending` with HTTP 200.
  The pending response is now handled instead of being reported as a failure.
- Account playlist and channel-upload videos now open the shared Details page
  and play through the public resolver by video ID. The OAuth token is never
  sent to the media resolver or CDN.

## Verified

- Real Google device-code request with the built-in client succeeded.
- Real QR decoded from the rendered screen at 100% and 130% UI scale.
- 297 unit checks, 0 failed; CTest 3/3.
- PS4 package built and validated in [run 48039881131](https://github.com/kidseib/Stremio-PS4-ERROR/actions/runs/48039881131).
- Published package: `prism-ps4-alpha-1.2.17.pkg`, 42,860,544 bytes,
  SHA256 `0423f2254f4e6d5221ec5333aa64672fb1133ea61e585e9055b3246d2def7df7`.
  Independently downloaded and verified.

## Limitations

- Google can revoke the public TV client. A custom client remains the fallback.
- The built-in client requests broader YouTube account scope than read-only
  because Google rejects the read-only scope for that client.
- Tokens remain session-only; sign-in is required again after a restart.
- No physical PS4 verification is claimed.
