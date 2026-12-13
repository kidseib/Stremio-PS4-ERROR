// Switch-only helpers. The shared platform API is in platform.h; this header
// holds the two facts that only the console can answer about itself.
#pragma once

namespace platform {

// True when Prism runs as an application (started from a HOME tile, or hbmenu
// started with a title override): the console then gives it about 3.2 GB.
// False in applet mode (hbmenu from the Album): about 425 MB.
bool full_memory();

// A short label for the log and About screen: "application (about 3.2 GB)" or
// "applet (about 425 MB)".
const char *memory_label();

} // namespace platform
