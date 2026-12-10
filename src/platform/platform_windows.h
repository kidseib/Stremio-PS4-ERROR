// Windows-only helpers. The shared platform API is in platform.h; this file
// holds controls that only the desktop window has.
#pragma once

namespace platform {

// Borderless fullscreen. F11 and Alt+Enter do the same from the input loop.
void set_fullscreen(bool on);
bool fullscreen();

} // namespace platform
