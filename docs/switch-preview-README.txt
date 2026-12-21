Prism for Nintendo Switch - preview 0.1 (TEST BUILD)

This is a test build of the Switch port. It is not a finished version, and it
is not the PS4 or Windows 2.0.8 release. It is a homebrew .nro: it cannot
install over a PS4 package or a Windows install.

On the SD card, keep this layout:

  sdmc:/switch/prism/prism.nro      this app
  sdmc:/switch/prism/assets/        the contents of prism-switch-assets.zip

The assets are the fonts. A copy of the interface fonts is also built into
the .nro, so a missing assets folder no longer blanks the screen, but the SD
copy is the one to keep: it is the one you can replace.

To load it: start the homebrew menu and hold R on any game for full memory
(about 3.2 GB). The Album gives applet mode (about 425 MB), which draws and
browses but is not enough for video.

Video test: copy an H.264 file to sdmc:/switch/prism/test.mp4 and press + on
the Home screen. There is no sound yet.

Known limits: no audio output, no network video (Jellyfin, Stremio and YouTube
cannot play yet), frames are copied and converted on the CPU, and no build has
run on a real console.

prism-switch-debug.nro is the same app under another name: it draws one line
on screen for every start-up step (SD card, assets, memory mode and heap,
window, GL context, shaders, renderer, first frame, or the failure and its
code) for the first seconds. Use it when the screen stays black.

Logs: sdmc:/switch/prism/prism.log and sdmc:/switch/prism/boot.log
