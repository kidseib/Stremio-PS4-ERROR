# Prism Alpha 1.2.16, scannable YouTube login

Internal package version 1.9.12. Public channel Alpha 1.2.16.

## YouTube device login QR

- The Google device-authorization screen now shows a QR code beside the short
  code. Scanning it opens `https://www.google.com/device?user_code=...` with the
  code prefilled where Google supports it.
- The short code and expiry countdown remain visible for manual entry.
- The QR is generated locally from the official Google verification URL. No
  third-party QR image service is contacted.
- The QR matrix is cached until the device code changes; it is not rebuilt every
  frame.
- Vendored Nayuki `qrcodegen` (MIT) under `third_party/qrcodegen`.

## Verified

- 295 unit checks, 0 failed; CTest 3/3.
- Generated QR decoded with `zbarimg` to
  `https://www.google.com/device?user_code=AB-CD`.
- Rendered the device-login screen at 100% and 130% UI scale; the QR decoded
  directly from both screenshots.
- PS4 package build and validation run in GitHub Actions.

## Known limitations

- A Google Cloud OAuth client for TVs and limited-input devices is still
  required. The QR removes typing the URL; it does not remove Google's OAuth
  client requirement.
- No physical PS4 verification is claimed.
- Tokens remain session-only.
