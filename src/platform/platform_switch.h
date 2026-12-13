// Switch-only helpers. The shared platform API is in platform.h; this header
// holds the two facts that only the console can answer about itself, plus the
// start-up trace the console build shows on screen.
#pragma once

namespace platform {

// True when Prism runs as an application (started from a HOME tile, or hbmenu
// started with a title override): the console then gives it about 3.2 GB.
// False in applet mode (hbmenu from the Album): about 425 MB.
bool full_memory();

// A short label for the log and About screen: "application (about 3.2 GB)" or
// "applet (about 425 MB)".
const char *memory_label();

// --- start-up trace --------------------------------------------------------
// One line per start-up step. Each line is printed to the console (libnx's own
// font: no SDL, no GL, no file on the card, so it survives a failed start),
// written to sdmc:/switch/prism/boot.log and flushed at once, and kept so the
// UI can draw the same list over its first frames. A screen that stays black
// then still says where it stopped.
void boot_note(const char *fmt, ...);

// A failed step: the same as boot_note, with the code in decimal and hex.
void boot_fail(const char *what, int code, const char *detail);

int boot_line_count();
const char *boot_line(int index);

// Puts the text console back on screen and prints every line so far. Used when
// a step fails after the console was handed to SDL and nothing can be drawn.
void boot_console_retry();

} // namespace platform
