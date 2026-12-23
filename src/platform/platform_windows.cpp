// Windows platform: SDL2 window and controller input, ANGLE EGL for OpenGL
// ES 2, UTF-8/wide-safe files under %LOCALAPPDATA%\Prism.
//
// Networking is WinHTTP (src/net/http_windows.cpp). Playback uses a "not
// ready" stub unless PRISM_WINDOWS_FFMPEG is ON; torrents are not ported.
// ANGLE is
// required; without libEGL.dll and libGLESv2.dll, init() fails with a clear
// log line instead of opening a broken window.

#include "platform.h"

#include "cursor_data.h"

#include <cstring>
#include "platform_windows.h"

#include "../render/gl.h"

#include <SDL2/SDL.h>
#include <SDL2/SDL_syswm.h>

#include <EGL/egl.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shellapi.h>

#include <algorithm>
#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "stb_image.h" // implementation in net/images.cpp

namespace {

namespace fs = std::filesystem;

SDL_Window *g_window = nullptr;
EGLDisplay g_display = EGL_NO_DISPLAY;
EGLSurface g_surface = EGL_NO_SURFACE;
EGLContext g_context = EGL_NO_CONTEXT;
EGLConfig g_config = nullptr;
HWND g_hwnd = nullptr;
bool g_debug_done = false;
bool gl_debug_enabled();
SDL_GameController *g_pad = nullptr;
platform::PadKind g_pad_kind = platform::PAD_NONE;

// Opens one pad and records its family, so the prompts can follow it on a first
// run. SDL's built-in controller database supplies the mapping, so no file and
// no setup step is needed.
void open_controller(int index) {
	if (g_pad) return;
	g_pad = SDL_GameControllerOpen(index);
	if (!g_pad) {
		platform::log("controller: open failed: %s", SDL_GetError());
		return;
	}
	const SDL_GameControllerType type = SDL_GameControllerGetType(g_pad);
	const bool sony = type == SDL_CONTROLLER_TYPE_PS3 || type == SDL_CONTROLLER_TYPE_PS4 ||
			type == SDL_CONTROLLER_TYPE_PS5;
	g_pad_kind = sony ? platform::PAD_PLAYSTATION : platform::PAD_XBOX;
	platform::log("controller: %s (%s glyphs)", SDL_GameControllerName(g_pad), sony ? "PlayStation" : "Xbox");
}
FILE *g_log = nullptr;
std::mutex g_log_mutex;
int g_logical_w = 1920, g_logical_h = 1080;
std::string g_base_path;
std::string g_typed;
std::vector<platform::EditKeyEvent> g_edit_keys;
bool g_text_active = false;
platform::Mouse g_mouse;
bool g_fullscreen = false;
bool g_quit = false;
bool g_vsync = false; // eglSwapInterval(1) was accepted

// Global cursor minus the window's own position: both numbers come from SDL, so
// they are in the same space and stay right after the window is moved by another
// program, at any DPI. A cached window origin is what put the click 476 px out.
bool cursor_in_client(int &x, int &y) {
	if (!g_window) return false;
	int gx = 0, gy = 0;
	SDL_GetGlobalMouseState(&gx, &gy);
	int wx = 0, wy = 0;
	SDL_GetWindowPosition(g_window, &wx, &wy);
	x = gx - wx;
	y = gy - wy;
	if (const char *log = std::getenv("PRISM_MOUSE_LOG")) {
		if (log && *log == '1') platform::log("pointer resolve global %d,%d window %d,%d", gx, gy, wx, wy);
	}
	return true;
}

// Map a window-space pointer position through the same letterbox the renderer
// uses, so the UI registry and the drawn arrow share one coordinate space.
void update_mouse_position(int mx, int my) {
	int ww = 0, wh = 0, pw = 0, ph = 0;
	SDL_GetWindowSize(g_window, &ww, &wh);
	SDL_GL_GetDrawableSize(g_window, &pw, &ph);
	if (ww <= 0 || wh <= 0 || pw <= 0 || ph <= 0) return;
	// One scale, applied here only: window points -> drawable pixels, which is the
	// space the whole interface is laid out in.
	const float sx = (float)pw / (float)ww, sy = (float)ph / (float)wh;
	const float x = (float)mx * sx, y = (float)my * sy;
	if (x < 0 || y < 0 || x >= (float)pw || y >= (float)ph) {
		g_mouse.inside = false;
		return;
	}
	g_mouse.x = x;
	g_mouse.y = y;
	g_mouse.inside = true;
}


std::wstring widen(const std::string &text) {	if (text.empty()) return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
	std::wstring out((size_t)n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), n);
	return out;
}

std::string narrow(const std::wstring &text) {
	if (text.empty()) return std::string();
	const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
	std::string out((size_t)n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), n, nullptr, nullptr);
	return out;
}

fs::path path_of(const std::string &text) {
	return fs::path(widen(text));
}

// GLSL equivalents of Sony's precompiled "swordfish" UI shaders, with the
// same attribute and uniform names. Shared with the Linux desktop backend.
const char *VP_BASIC = R"(
attribute vec4 aPosition;
attribute vec2 aTextureCoord;
uniform mat4 uMMatrix;
uniform mat4 uVPMatrix;
varying vec2 vTextureCoord;
void main() {
	gl_Position = uVPMatrix * uMMatrix * aPosition;
	vTextureCoord = aTextureCoord;
}
)";

const std::map<std::string, const char *> FRAGMENT_SHADERS = {
	{ "swordfish/fpSolidColor.frag", R"(
precision mediump float;
uniform vec4 fillColor;
void main() { gl_FragColor = fillColor; }
)" },
	{ "swordfish/fpAlphaTexture.frag", R"(
precision mediump float;
uniform sampler2D texture;
uniform float alpha;
varying vec2 vTextureCoord;
void main() {
	vec4 c = texture2D(texture, vTextureCoord);
	gl_FragColor = vec4(c.rgb, c.a * alpha);
}
)" },
	{ "swordfish/fpAlphaColor.frag", R"(
precision mediump float;
uniform sampler2D texture;
uniform vec4 fillColor;
varying vec2 vTextureCoord;
void main() {
	gl_FragColor = vec4(fillColor.rgb, texture2D(texture, vTextureCoord).a);
}
)" },
};

GLuint compile(GLenum type, const char *src, const char *name) {
	GLuint sh = glCreateShader(type);
	glShaderSource(sh, 1, &src, nullptr);
	glCompileShader(sh);
	GLint ok = 0;
	glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
	if (!ok) {
		char info[1024] = {};
		glGetShaderInfoLog(sh, sizeof(info), nullptr, info);
		platform::log("shader %s failed: %s", name, info);
		glDeleteShader(sh);
		return 0;
	}
	return sh;
}

bool init_egl(HWND window) {
	// ANGLE's default display on Windows uses Direct3D 11.
	g_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
	EGLint major = 0, minor = 0;
	if (g_display == EGL_NO_DISPLAY || !eglInitialize(g_display, &major, &minor)) {
		platform::log("EGL init failed (0x%X). ANGLE libEGL.dll and libGLESv2.dll are required.", eglGetError());
		return false;
	}
	if (!eglBindAPI(EGL_OPENGL_ES_API)) {
		platform::log("eglBindAPI(OpenGL ES) failed");
		return false;
	}
	const EGLint attribs[] = { EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
		EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_NONE };
	EGLConfig config;
	EGLint count = 0;
	if (!eglChooseConfig(g_display, attribs, &config, 1, &count) || count < 1) {
		platform::log("no EGL config for OpenGL ES 2");
		return false;
	}
	g_config = config;
	g_surface = eglCreateWindowSurface(g_display, config, reinterpret_cast<EGLNativeWindowType>(window), nullptr);
	const EGLint context_attribs[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
	g_context = eglCreateContext(g_display, config, EGL_NO_CONTEXT, context_attribs);
	if (g_surface == EGL_NO_SURFACE || g_context == EGL_NO_CONTEXT ||
			!eglMakeCurrent(g_display, g_surface, g_surface, g_context)) {
		platform::log("EGL surface/context failed (0x%X)", eglGetError());
		return false;
	}
	eglGetError();
	const EGLBoolean interval = eglSwapInterval(g_display, 1);
	g_vsync = interval == EGL_TRUE;
	if (gl_debug_enabled()) {
		platform::log("GLDEBUG eglSwapInterval=%d eglError=0x%04X", interval ? 1 : 0, eglGetError());
	}
	return true;
}

bool gl_debug_enabled() {
	static const bool enabled = getenv("PRISM_GL_DEBUG") != nullptr;
	return enabled;
}

// PRISM_GL_DEBUG=1: count pixels that differ from the clear colour in a
// horizontal strip through the middle of the viewport. Reads GL_BACK before
// and after the swap; ES has no front-buffer read.
void debug_read_strip(const char *label) {
	GLint vp[4] = { 0, 0, 0, 0 };
	glGetIntegerv(GL_VIEWPORT, vp);
	if (vp[2] <= 0 || vp[3] <= 0) {
		platform::log("GLDEBUG %s viewport_invalid=%d,%d %dx%d", label, vp[0], vp[1], vp[2], vp[3]);
		return;
	}
	const int strip_h = std::max(1, vp[3] / 8);
	const int strip_y = vp[1] + vp[3] / 2;
	std::vector<unsigned char> pixels((size_t)vp[2] * strip_h * 4);
	GLfloat clear[4] = { 0, 0, 0, 1 };
	glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glFinish();
	glReadPixels(vp[0], strip_y, vp[2], strip_h, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
	const GLenum error = glGetError();
	const unsigned char cr = (unsigned char)(clear[0] * 255.0f + 0.5f);
	const unsigned char cg = (unsigned char)(clear[1] * 255.0f + 0.5f);
	const unsigned char cb = (unsigned char)(clear[2] * 255.0f + 0.5f);
	const unsigned char ca = (unsigned char)(clear[3] * 255.0f + 0.5f);
	int different = 0;
	for (size_t i = 0; i + 3 < pixels.size(); i += 4) {
		if (std::abs((int)pixels[i] - cr) > 1 || std::abs((int)pixels[i + 1] - cg) > 1 ||
				std::abs((int)pixels[i + 2] - cb) > 1 || std::abs((int)pixels[i + 3] - ca) > 1) {
			different++;
		}
	}
	platform::log("GLDEBUG %s nonclear_pixels=%d/%d region=%d,%d %dx%d clear=%d,%d,%d,%d glError=0x%04X",
			label, different, (int)(vp[2] * strip_h), vp[0], strip_y, vp[2], strip_h, cr, cg, cb, ca, error);
}

// PRISM_GL_DEBUG=1: ask Windows for the visible client pixels after the swap.
// PrintWindow(PW_RENDERFULLCONTENT) reads DWM's content for a D3D window; a
// plain BitBlt from the window DC is the fallback. This is the closest thing
// to a front-buffer read on Windows; ES itself has no front-buffer read.
void debug_window_capture(const char *label) {
	RECT client = { 0, 0, 0, 0 };
	if (!g_hwnd || !GetClientRect(g_hwnd, &client) || client.right <= 0 || client.bottom <= 0) {
		platform::log("GLDEBUG %s window_capture=unavailable", label);
		return;
	}
	const int width = client.right, height = client.bottom;
	HDC window_dc = GetDC(g_hwnd);
	if (!window_dc) {
		platform::log("GLDEBUG %s window_capture=no_dc", label);
		return;
	}
	HDC memory_dc = CreateCompatibleDC(window_dc);
	HBITMAP bitmap = memory_dc ? CreateCompatibleBitmap(window_dc, width, height) : nullptr;
	if (!memory_dc || !bitmap) {
		platform::log("GLDEBUG %s window_capture=no_bitmap", label);
		if (bitmap) DeleteObject(bitmap);
		if (memory_dc) DeleteDC(memory_dc);
		ReleaseDC(g_hwnd, window_dc);
		return;
	}
	HGDIOBJ old = SelectObject(memory_dc, bitmap);
	using DwmFlushFn = HRESULT(WINAPI *)();
	HMODULE dwmapi = LoadLibraryW(L"dwmapi.dll");
	if (dwmapi) {
		DwmFlushFn flush = reinterpret_cast<DwmFlushFn>(GetProcAddress(dwmapi, "DwmFlush"));
		if (flush) flush();
		FreeLibrary(dwmapi);
	}
	BOOL captured = PrintWindow(g_hwnd, memory_dc, 0x00000002 /* PW_RENDERFULLCONTENT */);
	const char *method = captured ? "PrintWindow" : "BitBlt";
	if (!captured) captured = BitBlt(memory_dc, 0, 0, width, height, window_dc, 0, 0, SRCCOPY);
	if (old) SelectObject(memory_dc, old); // GetDIBits needs the bitmap unselected
	int different = -1, total = width * height;
	if (captured) {
		BITMAPINFO info = {};
		info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
		info.bmiHeader.biWidth = width;
		info.bmiHeader.biHeight = -height; // top-down rows
		info.bmiHeader.biPlanes = 1;
		info.bmiHeader.biBitCount = 32;
		info.bmiHeader.biCompression = BI_RGB;
		std::vector<unsigned char> pixels((size_t)width * height * 4);
		if (GetDIBits(memory_dc, bitmap, 0, height, pixels.data(), &info, DIB_RGB_COLORS)) {
			GLfloat clear[4] = { 0, 0, 0, 1 };
			glGetFloatv(GL_COLOR_CLEAR_VALUE, clear);
			const int cr = (int)(clear[0] * 255.0f + 0.5f), cg = (int)(clear[1] * 255.0f + 0.5f);
			const int cb = (int)(clear[2] * 255.0f + 0.5f);
			different = 0;
			for (size_t i = 0; i + 3 < pixels.size(); i += 4) {
				// GDI 32bpp often leaves alpha at zero, so compare RGB only.
				if (std::abs((int)pixels[i + 2] - cr) > 1 || std::abs((int)pixels[i + 1] - cg) > 1 ||
						std::abs((int)pixels[i] - cb) > 1) {
					different++;
				}
			}
		}
	}
	platform::log("GLDEBUG %s window_capture=%s nonzero_pixels=%d/%d", label, method, different, total);
	if (bitmap) DeleteObject(bitmap);
	DeleteDC(memory_dc);
	ReleaseDC(g_hwnd, window_dc);
}

void debug_before_swap() {
	GLint vp[4] = { 0, 0, 0, 0 }, scissor[4] = { 0, 0, 0, 0 }, framebuffer = -1;
	glGetIntegerv(GL_VIEWPORT, vp);
	glGetIntegerv(GL_SCISSOR_BOX, scissor);
	glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
	const GLboolean scissor_on = glIsEnabled(GL_SCISSOR_TEST);
	platform::log("GLDEBUG viewport=%d,%d %dx%d scissor=%d,%d %dx%d scissor_test=%d framebuffer=%d", vp[0], vp[1],
			vp[2], vp[3], scissor[0], scissor[1], scissor[2], scissor[3], scissor_on ? 1 : 0, framebuffer);

	RECT client = { 0, 0, 0, 0 };
	GetClientRect(g_hwnd, &client);
	platform::log("GLDEBUG window hwnd=%p visible=%d client=%dx%d",
			(void *)g_hwnd, IsWindowVisible(g_hwnd) ? 1 : 0, client.right - client.left, client.bottom - client.top);

	eglGetError();
	EGLint width = 0, height = 0, config_id = 0, visual = 0, red = 0, green = 0, blue = 0, alpha = 0;
	EGLint depth = 0, stencil = 0, render_buffer = 0;
	if (g_surface != EGL_NO_SURFACE) {
		eglQuerySurface(g_display, g_surface, EGL_WIDTH, &width);
		eglQuerySurface(g_display, g_surface, EGL_HEIGHT, &height);
		eglQuerySurface(g_display, g_surface, EGL_RENDER_BUFFER, &render_buffer);
	}
	if (g_config) {
		eglGetConfigAttrib(g_display, g_config, EGL_CONFIG_ID, &config_id);
		eglGetConfigAttrib(g_display, g_config, EGL_NATIVE_VISUAL_ID, &visual);
		eglGetConfigAttrib(g_display, g_config, EGL_RED_SIZE, &red);
		eglGetConfigAttrib(g_display, g_config, EGL_GREEN_SIZE, &green);
		eglGetConfigAttrib(g_display, g_config, EGL_BLUE_SIZE, &blue);
		eglGetConfigAttrib(g_display, g_config, EGL_ALPHA_SIZE, &alpha);
		eglGetConfigAttrib(g_display, g_config, EGL_DEPTH_SIZE, &depth);
		eglGetConfigAttrib(g_display, g_config, EGL_STENCIL_SIZE, &stencil);
	}
	platform::log("GLDEBUG egl surface=%dx%d config_id=%d visual=0x%X rgba=%d,%d,%d,%d depth=%d stencil=%d render_buffer=0x%X eglError=0x%04X",
			width, height, config_id, visual, red, green, blue, alpha, depth, stencil, render_buffer, eglGetError());

	debug_read_strip("back_before_swap");
}

// Decodes one key press into the field action a PC user expects. False for a
// key the field does not own, so it still reaches the menu bindings.
bool edit_key_of(const SDL_Event &e, std::vector<platform::EditKeyEvent> &queue) {
	const SDL_Keymod mod = (SDL_Keymod)e.key.keysym.mod;
	const bool ctrl = (mod & KMOD_CTRL) != 0;
	const bool shift = (mod & KMOD_SHIFT) != 0;
	if (mod & KMOD_ALT) return false;
	platform::EditKeyEvent event;
	event.shift = shift;
	switch (e.key.keysym.sym) {
		case SDLK_a: if (!ctrl) return false; event.key = platform::EditKey::SelectAll; break;
		case SDLK_c: if (!ctrl) return false; event.key = platform::EditKey::Copy; break;
		case SDLK_x: if (!ctrl) return false; event.key = platform::EditKey::Cut; break;
		case SDLK_v: if (!ctrl) return false; event.key = platform::EditKey::Paste; break;
		case SDLK_INSERT:
			// Shift+Insert pastes and Ctrl+Insert copies, as in every Windows field.
			if (ctrl) event.key = platform::EditKey::Copy;
			else if (shift) event.key = platform::EditKey::Paste;
			else return false;
			break;
		case SDLK_BACKSPACE: event.key = platform::EditKey::Backspace; break;
		case SDLK_DELETE: event.key = platform::EditKey::Delete; break;
		case SDLK_HOME: event.key = platform::EditKey::Home; break;
		case SDLK_END: event.key = platform::EditKey::End; break;
		case SDLK_LEFT: event.key = ctrl ? platform::EditKey::WordLeft : platform::EditKey::Left; break;
		case SDLK_RIGHT: event.key = ctrl ? platform::EditKey::WordRight : platform::EditKey::Right; break;
		default: return false;
	}
	queue.push_back(event);
	return true;
}

} // namespace

namespace platform {

static bool g_mouse_log = false;

bool init(int width, int height) {
	// Without this the process is DPI-virtualised: on a monitor with a negative
	// origin Windows hands the app a shrunken copy of the desktop, so a click at
	// the window's left edge arrives hundreds of pixels to the right, and a 4K
	// screen is drawn at 1080. Per-monitor v2 makes the numbers real.
#if defined(_WIN32)
	if (HMODULE user32 = LoadLibraryA("user32.dll")) {
		using SetCtx = BOOL(WINAPI *)(DPI_AWARENESS_CONTEXT);
		if (auto set = (SetCtx)GetProcAddress(user32, "SetProcessDpiAwarenessContext")) {
			set(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
		} else {
			SetProcessDPIAware();
		}
	}
#endif
	SDL_SetMainReady();
	g_mouse_log = getenv("PRISM_MOUSE_LOG") != nullptr;
	g_logical_w = width;
	g_logical_h = height;
	const std::string dir = data_dir();
	g_log = _wfopen((path_of(dir + "prism_windows.log")).c_str(), L"w");
	log("Prism starting");
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
		log("SDL_Init failed: %s", SDL_GetError());
		return false;
	}
	// A pad that is already plugged in must work out of the box: the device-added
	// event alone is not sent by every driver for a device present at start.
	for (int i = 0; i < SDL_NumJoysticks(); i++) {
		if (SDL_IsGameController(i)) open_controller(i);
	}
	if (!g_pad) log("controller: none connected (plug one in at any time)");
	const char *size = getenv("PRISM_WINDOW");
	int ww = 1280, wh = 720;
	if (size) sscanf(size, "%dx%d", &ww, &wh);
	// With a second display the window opens there, centred on it, so it never
	// covers the owner's work on the main screen. One display: the OS decides.
	int win_x = SDL_WINDOWPOS_CENTERED, win_y = SDL_WINDOWPOS_CENTERED;
	const int display_count = SDL_GetNumVideoDisplays();
	if (display_count > 1) {
		SDL_Rect area;
		if (SDL_GetDisplayBounds(1, &area) == 0 && area.w > 0 && area.h > 0) {
			if (ww > area.w - 40) ww = area.w - 40;
			if (wh > area.h - 90) wh = area.h - 90;
			win_x = area.x + (area.w - ww) / 2;
			win_y = area.y + (area.h - wh) / 2;
		}
	}
	// PRISM_WINDOW_POS="x,y": place the window by hand. It exists so a test can
	// run the real program off screen, without taking over the owner's display.
	if (const char *pos = getenv("PRISM_WINDOW_POS")) {
		int px = 0, py = 0;
		if (sscanf(pos, "%d,%d", &px, &py) == 2) {
			win_x = px;
			win_y = py;
		}
	}
	// 2.0.0: the window title carries the version, so the running build is
	// identifiable from the taskbar and from any screenshot.
	g_window = SDL_CreateWindow("Prism " APP_VERSION, win_x, win_y, ww, wh,
			SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
	log("window: %d display(s), opened at %d,%d %dx%d", display_count, win_x, win_y, ww, wh);
	if (g_window) {
		// 2.0.1: the taskbar button and Alt-Tab take the icon from the window, not
		// from the file, so set both sizes from the icon resource inside prism.exe.
		SDL_SysWMinfo wm;
		SDL_VERSION(&wm.version);
		if (SDL_GetWindowWMInfo(g_window, &wm)) {
			HWND hwnd = wm.info.win.window;
			HINSTANCE instance = GetModuleHandleW(nullptr);
			HICON big = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(101), IMAGE_ICON,
					GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), 0);
			HICON small = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(101), IMAGE_ICON,
					GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
			if (big) SendMessageW(hwnd, WM_SETICON, ICON_BIG, (LPARAM)big);
			if (small) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)small);
			log("window icon: %s", (big && small) ? "set from the program icon" : "not available");
		}
	}
	if (!g_window) {
		log("SDL_CreateWindow failed: %s", SDL_GetError());
		return false;
	}
	// A PC window that cannot be dragged smaller than its content still reads.
	SDL_SetWindowMinimumSize(g_window, 800, 450);
	// 2.0.2: the OS pointer is Prism's own cursor (see set_pointer), so it is
	// shown and shaped here instead of being hidden and drawn by the app.
	SDL_ShowCursor(SDL_ENABLE);
	set_pointer(Pointer::Arrow);
	SDL_SysWMinfo info;
	SDL_VERSION(&info.version);
	if (!SDL_GetWindowWMInfo(g_window, &info)) {
		log("SDL_GetWindowWMInfo failed: %s", SDL_GetError());
		return false;
	}
	g_hwnd = info.info.win.window;
	if (!init_egl(g_hwnd)) return false;
	log("GL_VERSION=%s", reinterpret_cast<const char *>(glGetString(GL_VERSION)));
	if (gl_debug_enabled()) log("GLDEBUG enabled: PRISM_GL_DEBUG is set");
	char *base = SDL_GetBasePath();
	g_base_path = base ? base : ".\\";
	SDL_free(base);
	// Window icon: the PS4 tile, read as UTF-8 path and decoded in memory.
	std::string icon;
	int iw = 0, ih = 0, n = 0;
	if (read_file(g_base_path + "icon0.png", icon)) {
		if (stbi_uc *px = stbi_load_from_memory(reinterpret_cast<const stbi_uc *>(icon.data()), (int)icon.size(), &iw, &ih, &n, 4)) {
			if (SDL_Surface *surface = SDL_CreateRGBSurfaceWithFormatFrom(px, iw, ih, 32, iw * 4, SDL_PIXELFORMAT_RGBA32)) {
				SDL_SetWindowIcon(g_window, surface);
				SDL_FreeSurface(surface);
			}
			stbi_image_free(px);
		}
	}
	return true;
}

bool poll(uint32_t &held) {
	const bool was_held = g_mouse.left_held;
		g_mouse.moved = false;
	g_mouse.left_clicked = false;
	g_mouse.left_up = false;
	g_mouse.right_clicked = false;
	g_mouse.clicks = 0;
	g_mouse.wheel = 0;
	const SDL_Keymod mods = SDL_GetModState();
	g_mouse.ctrl = (mods & KMOD_CTRL) != 0;
	g_mouse.shift = (mods & KMOD_SHIFT) != 0;
	SDL_Event e;
	while (SDL_PollEvent(&e)) {
		if (e.type == SDL_QUIT) {
			g_quit = true;
		} else if (e.type == SDL_MOUSEMOTION) {
			int cx = e.motion.x, cy = e.motion.y;
			if (!cursor_in_client(cx, cy)) { cx = e.motion.x; cy = e.motion.y; }
			update_mouse_position(cx, cy);
			// PRISM_MOUSE_LOG=1 names every pointer event in the log, which is the
			// quickest way to see whether the window hears the mouse at all.
			if (g_mouse_log) {
				// At most 10 lines a second: every motion event writing its own
				// line to the log file stalled the frame loop while the pointer
				// moved, which looked exactly like a freeze.
				static uint32_t last_motion_log = 0;
				const uint32_t ms = SDL_GetTicks();
				if (ms - last_motion_log >= 100) {
					last_motion_log = ms;
					log("mouse motion %d,%d", e.motion.x, e.motion.y);
				}
			}
			if (e.motion.xrel != 0 || e.motion.yrel != 0) {
				g_mouse.moved = true;
				g_mouse.visible = g_mouse.inside;
			}
		} else if (e.type == SDL_MOUSEBUTTONDOWN) {
			int bx = e.button.x, by = e.button.y;
			if (!cursor_in_client(bx, by)) { bx = e.button.x; by = e.button.y; }
			update_mouse_position(bx, by);
			if (g_mouse_log) log("mouse down %d,%d button %d", e.button.x, e.button.y, e.button.button);
			if (e.button.button == SDL_BUTTON_LEFT) {
				g_mouse.left_clicked = true;
				g_mouse.left_held = true;
				// SDL counts a double-click itself, so a word select needs no
				// timing code in the UI.
				g_mouse.clicks = e.button.clicks > 0 ? e.button.clicks : 1;
				g_mouse.visible = g_mouse.inside;
			} else if (e.button.button == SDL_BUTTON_RIGHT) {
				g_mouse.right_clicked = true;
				g_mouse.visible = g_mouse.inside;
			}
		} else if (e.type == SDL_MOUSEBUTTONUP) {
			update_mouse_position(e.button.x, e.button.y);
			if (e.button.button == SDL_BUTTON_LEFT) {
				g_mouse.left_held = false;
				g_mouse.left_up = true;
			}
		} else if (e.type == SDL_MOUSEWHEEL) {
			g_mouse.wheel += (float)e.wheel.y;
			g_mouse.visible = g_mouse.inside;
		} else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_LEAVE) {
			g_mouse.inside = false;
			g_mouse.visible = false;
		} else if (e.type == SDL_WINDOWEVENT && e.window.event == SDL_WINDOWEVENT_ENTER) {
			g_mouse.inside = true;
		} else if (e.type == SDL_TEXTINPUT && g_text_active) {
			// Ctrl+V and the other shortcuts must not also type their letter.
			if ((SDL_GetModState() & KMOD_CTRL) == 0) g_typed += e.text.text;
		} else if (e.type == SDL_KEYDOWN && g_text_active && edit_key_of(e, g_edit_keys)) {
			// An editing key edits the field; it never becomes Back or a menu key.
			g_mouse.visible = false;
		} else if (e.type == SDL_KEYDOWN && !e.key.repeat) {
			const bool alt = (e.key.keysym.mod & KMOD_ALT) != 0;
			if (e.key.keysym.sym == SDLK_F11 ||
					(alt && (e.key.keysym.sym == SDLK_RETURN || e.key.keysym.sym == SDLK_KP_ENTER))) {
				set_fullscreen(!g_fullscreen);
			}
		} else if (e.type == SDL_CONTROLLERDEVICEADDED) {
			open_controller(e.cdevice.which); // hot-plug, also after start
		} else if (e.type == SDL_CONTROLLERDEVICEREMOVED && g_pad) {
			SDL_GameControllerClose(g_pad);
			g_pad = nullptr;
			g_pad_kind = PAD_NONE;
			log("controller: removed");
		}
	}
	const Uint8 *k = SDL_GetKeyboardState(nullptr);
	held = 0;
	if (!g_text_active) {
		// 2.0.10: in a text field the arrows edit the text (edit_key_of above)
		// and must not also reach the screen as navigation. Before this they
		// were left in `held`, so typing Left/Right moved the selection or
		// changed a filter while the caret was in the field.
		if (k[SDL_SCANCODE_UP]) held |= BUTTON_UP;
		if (k[SDL_SCANCODE_DOWN]) held |= BUTTON_DOWN;
		if (k[SDL_SCANCODE_LEFT]) held |= BUTTON_LEFT;
		if (k[SDL_SCANCODE_RIGHT]) held |= BUTTON_RIGHT;
		if (k[SDL_SCANCODE_RETURN] || k[SDL_SCANCODE_SPACE]) held |= BUTTON_ACCEPT;
		if (k[SDL_SCANCODE_Q]) held |= BUTTON_L1;
		if (k[SDL_SCANCODE_E]) held |= BUTTON_R1;
		// Page Up / Page Down move a list by a page; Q / E still change tab.
		if (k[SDL_SCANCODE_PAGEUP]) held |= BUTTON_PAGE_UP;
		if (k[SDL_SCANCODE_PAGEDOWN]) held |= BUTTON_PAGE_DOWN;
		if (k[SDL_SCANCODE_T]) held |= BUTTON_TRIANGLE;
		// 2.0.6: the pad's right stick press has a real key on a PC, so the
		// player's stats page is reachable with the keyboard alone.
		if (k[SDL_SCANCODE_I]) held |= BUTTON_R3;
		if (k[SDL_SCANCODE_F]) held |= BUTTON_SQUARE;
		// Tab / Shift+Tab switch tabs, the same as the shoulder buttons (Q / E):
		// the key a PC user presses first must not be dead code.
		if (k[SDL_SCANCODE_TAB]) held |= (mods & KMOD_SHIFT) ? BUTTON_L1 : BUTTON_R1;
	} else {
		// In a text field, Enter submits and printable keys only type.
		if (k[SDL_SCANCODE_RETURN]) held |= BUTTON_OPTIONS;
		// Tab leaves the field for the next group of controls.
		if (k[SDL_SCANCODE_TAB]) held |= (mods & KMOD_SHIFT) ? BUTTON_SHIFT_TAB : BUTTON_TAB;
		if (k[SDL_SCANCODE_PAGEUP]) held |= BUTTON_PAGE_UP;
		if (k[SDL_SCANCODE_PAGEDOWN]) held |= BUTTON_PAGE_DOWN;
	}
	if (k[SDL_SCANCODE_ESCAPE] || (!g_text_active && k[SDL_SCANCODE_BACKSPACE])) held |= BUTTON_BACK;
	if (k[SDL_SCANCODE_F10]) held |= BUTTON_OPTIONS;
	if (g_pad) {
		auto b = [](SDL_GameControllerButton button) { return SDL_GameControllerGetButton(g_pad, button) != 0; };
		if (b(SDL_CONTROLLER_BUTTON_DPAD_UP)) held |= BUTTON_UP;
		if (b(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) held |= BUTTON_DOWN;
		if (b(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) held |= BUTTON_LEFT;
		if (b(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) held |= BUTTON_RIGHT;
		if (b(SDL_CONTROLLER_BUTTON_A)) held |= BUTTON_ACCEPT;
		if (b(SDL_CONTROLLER_BUTTON_B)) held |= BUTTON_BACK;
		if (b(SDL_CONTROLLER_BUTTON_START)) held |= BUTTON_OPTIONS;
		if (b(SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) held |= BUTTON_L1;
		if (b(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) held |= BUTTON_R1;
		if (b(SDL_CONTROLLER_BUTTON_Y)) held |= BUTTON_TRIANGLE;
		if (b(SDL_CONTROLLER_BUTTON_X)) held |= BUTTON_SQUARE;
		// The left stick drives the same directions as the d-pad. The deadzone is
		// half the axis range: a resting stick must not scroll a list by itself.
		// Holding a direction repeats through the normal held-button repeat.
		const int deadzone = 16384;
		const int stick_x = SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_LEFTX);
		const int stick_y = SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_LEFTY);
		// A resting stick must not steer a screen while a text field has the keys.
		if (!g_text_active) {
			if (stick_x <= -deadzone) held |= BUTTON_LEFT;
			if (stick_x >= deadzone) held |= BUTTON_RIGHT;
			if (stick_y <= -deadzone) held |= BUTTON_UP;
			if (stick_y >= deadzone) held |= BUTTON_DOWN;
		}
	}
	int mx = 0, my = 0;
	const Uint32 buttons = SDL_GetMouseState(&mx, &my);
	g_mouse.left_held = (buttons & SDL_BUTTON_LMASK) != 0;
	if (was_held && !g_mouse.left_held) g_mouse.left_up = true; // release outside the window
	// A controller or keyboard press means the app is pad-driven: no cursor.
	if (held != 0) g_mouse.visible = false;
	return !g_quit;
}

const Mouse &mouse() { return g_mouse; }

bool pointer_now(float &x, float &y) {
	if (!g_window) return false;
	int cx = 0, cy = 0;
	if (!cursor_in_client(cx, cy)) return false;
	int ww = 0, wh = 0, pw = 0, ph = 0;
	SDL_GetWindowSize(g_window, &ww, &wh);
	SDL_GL_GetDrawableSize(g_window, &pw, &ph);
	if (ww <= 0 || wh <= 0 || pw <= 0 || ph <= 0) return false;
	x = (float)cx * ((float)pw / (float)ww);
	y = (float)cy * ((float)ph / (float)wh);
	return x >= 0 && y >= 0 && x < (float)pw && y < (float)ph;
}

namespace {

// The one pointer the window shows, and the window procedure that keeps it.
HCURSOR g_pointer_cursor = nullptr;
WNDPROC g_original_proc = nullptr;

// The window answers its own set-cursor message with the Prism picture and says
// "handled", so Windows never draws its arrow over the mark. The client area,
// the video surface and the empty part of the window all take this path.
// Resize, a new window and a focus change put the same picture back.
int g_pointer_logs = 0;

LRESULT CALLBACK cursor_proc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
	switch (message) {
		case WM_SETCURSOR: {
			const UINT where = LOWORD(lparam);
			const bool ours = where == HTCLIENT || where == HTNOWHERE || where == HTTRANSPARENT;
			if (g_pointer_cursor && ours) {
				SetCursor(g_pointer_cursor);
				if (g_pointer_logs < 8) {
					g_pointer_logs++;
					platform::log("pointer: WM_SETCURSOR location %u -> handle %p, handled so no system arrow", (unsigned)where,
							(void *)g_pointer_cursor);
				}
				return TRUE;
			}
			break;
		}
		case WM_SIZE:
		case WM_ACTIVATE:
		case WM_WINDOWPOSCHANGED:
		case WM_SHOWWINDOW:
			if (g_pointer_cursor) {
				SetClassLongPtrW(hwnd, GCLP_HCURSOR, (LONG_PTR)g_pointer_cursor);
				SetCursor(g_pointer_cursor);
				if (message == WM_ACTIVATE && g_pointer_logs < 8) {
					g_pointer_logs++;
					platform::log("pointer: focus change (%s) -> handle %p",
							LOWORD(wparam) == WA_INACTIVE ? "lost" : "gained", (void *)g_pointer_cursor);
				}
			}
			break;
		default: break;
	}
	return CallWindowProcW(g_original_proc, hwnd, message, wparam, lparam);
}

void install_cursor_proc(HWND hwnd) {
	if (g_original_proc) return;
	g_original_proc = (WNDPROC)SetWindowLongPtrW(hwnd, GWLP_WNDPROC, (LONG_PTR)cursor_proc);
}

// A Windows cursor straight from the baked-in pixels, with the hot spot on the
// pixel the generator chose. One mechanism only: this handle IS the pointer.
HCURSOR build_cursor(const CursorImage &image) {
	BITMAPV5HEADER header = {};
	header.bV5Size = sizeof(header);
	header.bV5Width = image.size;
	header.bV5Height = -image.size; // top-down, like the pixel array
	header.bV5Planes = 1;
	header.bV5BitCount = 32;
	header.bV5Compression = BI_BITFIELDS;
	header.bV5RedMask = 0x00FF0000;
	header.bV5GreenMask = 0x0000FF00;
	header.bV5BlueMask = 0x000000FF;
	header.bV5AlphaMask = 0xFF000000;
	void *bits = nullptr;
	HDC screen = GetDC(nullptr);
	HBITMAP colour = CreateDIBSection(screen, (BITMAPINFO *)&header, DIB_RGB_COLORS, &bits, nullptr, 0);
	ReleaseDC(nullptr, screen);
	if (!colour || !bits) return nullptr;
	unsigned char *out = (unsigned char *)bits;
	const unsigned char *in = image.rgba;
	const int count = image.size * image.size;
	for (int i = 0; i < count; i++) {
		// The array is RGBA; a 32-bit DIB wants BGRA in memory.
		out[i * 4 + 0] = in[i * 4 + 2];
		out[i * 4 + 1] = in[i * 4 + 1];
		out[i * 4 + 2] = in[i * 4 + 0];
		out[i * 4 + 3] = in[i * 4 + 3];
	}
	// The mask is not used when the colour bitmap has an alpha channel, but
	// CreateIconIndirect wants one.
	HBITMAP mask = CreateBitmap(image.size, image.size, 1, 1, nullptr);
	ICONINFO info = {};
	info.fIcon = FALSE;
	info.xHotspot = image.hot_x;
	info.yHotspot = image.hot_y;
	info.hbmMask = mask;
	info.hbmColor = colour;
	HCURSOR cursor = CreateIconIndirect(&info);
	DeleteObject(colour);
	if (mask) DeleteObject(mask);
	return cursor;
}

} // namespace

void set_pointer_shape(Pointer shape, bool from_test);

// PRISM_POINTER_TEST=1 asks the window for each shape once at startup and logs
// the handle it sets, so the three pictures can be checked without a real
// mouse. Nothing else changes, and a normal run never takes this path.
void pointer_self_test() {
	static bool done = false;
	if (done) return;
	done = true;
	const char *flag = std::getenv("PRISM_POINTER_TEST");
	if (!flag || !*flag) return;
	const Pointer order[4] = { Pointer::Arrow, Pointer::Hand, Pointer::Text, Pointer::Arrow };
	const char *names[3] = { "arrow", "hand", "text" };
	for (const Pointer p : order) {
		set_pointer_shape(p, true);
		const HCURSOR now = GetCursor();
		platform::log("pointer test: asked for %s, window now reports handle %p", names[(int)p], (void *)now);
	}
}

// The window's class cursor is the Prism pointer, so Windows asks for it every
// time the pointer enters the app and the system arrow never shows through.
//
// 2.0.4: all three are built once, and the window is only touched when the
// shape actually changes. Rebuilding or resetting the cursor on every frame
// made the pointer flicker while it hovered something clickable.
void set_pointer(Pointer shape) {
	set_pointer_shape(shape, false);
	pointer_self_test();
}

void set_pointer_shape(Pointer shape, bool from_test) {
	static bool built = false;
	static HCURSOR cursors[3] = { nullptr, nullptr, nullptr };
	static int current = -1;
	static const char *names[3] = { "arrow", "hand", "text" };
	int i = (int)shape;
	if (i < 0 || i > 2) i = 0;
	if (!built) {
		built = true;
		for (int k = 0; k < 3; k++) {
			for (const CursorImage &image : kCursorImages) {
				if (strcmp(image.name, names[k]) != 0 || image.size != 32) continue;
				cursors[k] = build_cursor(image);
				break;
			}
			if (!cursors[k]) {
				const char *fallback = k == 2 ? IDC_IBEAM : k == 1 ? IDC_HAND : IDC_ARROW;
				cursors[k] = (HCURSOR)LoadCursorA(nullptr, fallback);
				platform::log("pointer: %s could not be built, using the system one", names[k]);
			}
		}
		platform::log("pointer: three cursors built once (%s, %s, %s)",
				cursors[0] ? "arrow" : "none", cursors[1] ? "hand" : "none", cursors[2] ? "text" : "none");
	}
	static bool class_set = false;
	// 2.0.4: the window procedure below answers WM_SETCURSOR with this handle,
	// so SDL never puts its own arrow back over the Prism picture.
	g_pointer_cursor = cursors[i];
	// Nothing to do only when the shape is the same AND the window already has
	// it. The first call can come before the window exists, so it is repeated
	// until the class cursor really holds the Prism picture.
	if (i == current && class_set) return;
	if (!cursors[i]) return;
	current = i;
	if (!from_test) platform::log("pointer: shape %s, handle %p", names[i], (void *)cursors[i]);
	if (g_hwnd) {
		SetClassLongPtrW(g_hwnd, GCLP_HCURSOR, (LONG_PTR)cursors[i]);
		class_set = true;
		install_cursor_proc(g_hwnd);
	}
	SetCursor(cursors[i]);
}

bool take_edit_key(EditKeyEvent &event) {
	if (g_edit_keys.empty()) return false;
	event = g_edit_keys.front();
	g_edit_keys.erase(g_edit_keys.begin());
	return true;
}

bool read_text(std::string &out) {
	out.clear();
	if (!OpenClipboard(g_hwnd)) return false;
	bool ok = false;
	if (HANDLE handle = GetClipboardData(CF_UNICODETEXT)) {
		if (const wchar_t *text = (const wchar_t *)GlobalLock(handle)) {
			out = narrow(text);
			GlobalUnlock(handle);
			ok = true;
		}
	} else if (HANDLE ansi = GetClipboardData(CF_TEXT)) {
		// An old program put bytes on the clipboard: read them as the ANSI code
		// page, which is what they are.
		if (const char *text = (const char *)GlobalLock(ansi)) {
			const int n = MultiByteToWideChar(CP_ACP, 0, text, -1, nullptr, 0);
			std::wstring wide((size_t)(n > 0 ? n - 1 : 0), L'\0');
			if (n > 1) MultiByteToWideChar(CP_ACP, 0, text, -1, wide.data(), n);
			GlobalUnlock(ansi);
			out = narrow(wide);
			ok = true;
		}
	}
	CloseClipboard();
	// A trailing line break is not part of the value the user meant to paste.
	while (!out.empty() && (out.back() == '\n' || out.back() == '\r')) out.pop_back();
	return ok && !out.empty();
}

void present() {
	const bool debug = gl_debug_enabled() && !g_debug_done;
	if (debug) debug_before_swap();
	eglGetError(); // clear anything older so the swap result is clear
	const EGLBoolean swapped = eglSwapBuffers(g_display, g_surface);
	if (debug) {
		platform::log("GLDEBUG eglSwapBuffers=%d eglGetError=0x%04X", swapped ? 1 : 0, eglGetError());
		debug_read_strip("back_after_swap");
		debug_window_capture("window_after_swap");
		g_debug_done = true;
	}
	// 2.0.10: when the swap really waits for the display's refresh (vsync is on
	// in init), the old extra 16 ms sleep on top of it added judder on 60 Hz
	// screens and held 120/144 Hz screens to 60 fps, so it is skipped. When the
	// driver refused vsync, keep the cap so a frame cannot spin the CPU.
	if (!g_vsync) {
		static auto last = std::chrono::steady_clock::now();
		const auto frame = std::chrono::milliseconds(16);
		const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - last);
		if (elapsed < frame) SDL_Delay((Uint32)(frame - elapsed).count());
		last = std::chrono::steady_clock::now();
	}
}

double now() {
	static const auto start = std::chrono::steady_clock::now();
	const auto d = std::chrono::steady_clock::now() - start;
	return std::chrono::duration<double>(d).count();
}

std::string asset_path(const std::string &relative) {
	return g_base_path + "assets/" + relative;
}


// The drawable is the space the framebuffer really has. Asking GL (not the window's
// point size) keeps the canvas, the projection, the pointer and the hit tests in one
// space at any DPI, and it is re-read every frame so a resize is picked up at once.
void window_pixels(int &w, int &h) {
	int dw = 0, dh = 0;
	SDL_GL_GetDrawableSize(g_window, &dw, &dh);
	if (dw <= 0 || dh <= 0) { dw = g_logical_w; dh = g_logical_h; }
	w = dw;
	h = dh;
}

// The interface is laid out in the drawable's own pixels, so the viewport is the
// whole drawable: no letterbox, no stretch, nothing outside the window.
void viewport(int &x, int &y, int &w, int &h) {
	window_pixels(w, h);
	x = 0;
	y = 0;
}

void set_logical_size(int w, int h) {
	if (w <= 0 || h <= 0) return;
	g_logical_w = w;
	g_logical_h = h;
}

void log(const char *fmt, ...) {
	char text[1024];
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(text, sizeof(text), fmt, ap);
	va_end(ap);
	{
		std::lock_guard<std::mutex> lock(g_log_mutex);
		if (g_log) {
			fprintf(g_log, "[prism] %s\n", text);
			fflush(g_log);
		}
	}
	// 2.0.10: the log file already has the line. Writing every line to stderr
	// and the debugger as well cost three more formatted/converted writes per
	// line on the UI thread under the same lock. Opt in when a console run
	// wants them (PRISM_LOG_VERBOSE=1).
	static const bool verbose = std::getenv("PRISM_LOG_VERBOSE") != nullptr;
	if (verbose) {
		fprintf(stderr, "[prism] %s\n", text);
		OutputDebugStringA("[prism] ");
		OutputDebugStringA(text);
		OutputDebugStringA("\n");
	}
}

unsigned int load_program(const char *vertex_name, const char *fragment_name) {
	auto it = FRAGMENT_SHADERS.find(fragment_name);
	if (strcmp(vertex_name, "swordfish/vpBasic.vert") != 0 || it == FRAGMENT_SHADERS.end()) {
		log("no Windows GLSL for %s + %s", vertex_name, fragment_name);
		return 0;
	}
	GLuint vs = compile(GL_VERTEX_SHADER, VP_BASIC, vertex_name);
	GLuint fs = compile(GL_FRAGMENT_SHADER, it->second, fragment_name);
	if (!vs || !fs) return 0;
	GLuint prog = glCreateProgram();
	glAttachShader(prog, vs);
	glAttachShader(prog, fs);
	glBindAttribLocation(prog, 0, "aPosition");
	glBindAttribLocation(prog, 1, "aTextureCoord");
	glLinkProgram(prog);
	glDeleteShader(vs);
	glDeleteShader(fs);
	GLint ok = 0;
	glGetProgramiv(prog, GL_LINK_STATUS, &ok);
	if (!ok) {
		log("link %s + %s failed", vertex_name, fragment_name);
		glDeleteProgram(prog);
		return 0;
	}
	return prog;
}

std::string data_dir() {
	if (const char *custom = getenv("PRISM_DATA_DIR")) {
		fs::path dir = path_of(custom);
		std::error_code error;
		fs::create_directories(dir, error);
		return narrow(dir.wstring()) + "/";
	}
	const wchar_t *local = _wgetenv(L"LOCALAPPDATA");
	fs::path base = local && *local ? fs::path(local) : fs::current_path();
	fs::path dir = base / L"Prism";
	std::error_code error;
	fs::create_directories(dir, error);
	return narrow(dir.wstring()) + "/";
}

// The Windows profile already restricts this folder to the signed-in user;
// there are no POSIX mode bits to set.
void harden_data_dir(const std::string &) {}

std::string legacy_data_dir() {
	return std::string(); // no PS4 folder to migrate on Windows
}

bool list_dir(const std::string &path, std::vector<std::string> &names) {
	names.clear();
	std::error_code error;
	fs::directory_iterator it(path_of(path), error);
	if (error) return false;
	for (const fs::directory_entry &entry : it) {
		names.push_back(narrow(entry.path().filename().wstring()));
	}
	return true;
}

PadKind pad_kind() {
	return g_pad_kind;
}

bool open_url(const std::string &url) {
	if (url.empty()) return false;
	// The default browser, exactly as Explorer opens a link: no automation and
	// no bundled browser.
	const HINSTANCE result = ShellExecuteW(g_hwnd, L"open", widen(url).c_str(), nullptr, nullptr, SW_SHOWNORMAL);
	const bool ok = reinterpret_cast<INT_PTR>(result) > 32;
	if (!ok) platform::log("open_url failed (%lld): %s", (long long)reinterpret_cast<INT_PTR>(result), url.c_str());
	return ok;
}

bool copy_text(const std::string &text) {
	const std::wstring wide = widen(text);
	if (!OpenClipboard(g_hwnd)) return false;
	EmptyClipboard();
	const size_t bytes = (wide.size() + 1) * sizeof(wchar_t);
	HGLOBAL block = GlobalAlloc(GMEM_MOVEABLE, bytes);
	bool ok = false;
	if (block) {
		void *dst = GlobalLock(block);
		if (dst) {
			memcpy(dst, wide.c_str(), bytes);
			GlobalUnlock(block);
			ok = SetClipboardData(CF_UNICODETEXT, block) != nullptr;
		}
		if (!ok) GlobalFree(block);
	}
	CloseClipboard();
	if (!ok) platform::log("copy_text failed (%zu bytes)", text.size());
	return ok;
}

int64_t unix_time() {
	const auto now = std::chrono::system_clock::now().time_since_epoch();
	return (int64_t)std::chrono::duration_cast<std::chrono::seconds>(now).count();
}

bool read_file(const std::string &path, std::string &out) {
	std::ifstream f(path_of(path), std::ios::binary);
	if (!f) return false;
	out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
	if (f.bad()) {
		out.clear();
		return false;
	}
	return true;
}

bool write_file(const std::string &path, const std::string &data) {
	std::ofstream f(path_of(path), std::ios::binary | std::ios::trunc);
	if (!f) return false;
	f.write(data.data(), (std::streamsize)data.size());
	f.close();
	return !f.fail();
}

bool remove_file(const std::string &path) {
	std::error_code error;
	return fs::remove(path_of(path), error) && !error;
}

bool replace_file(const std::string &source, const std::string &destination) {
	return MoveFileExW(widen(source).c_str(), widen(destination).c_str(),
			MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

bool should_quit() {
	return g_quit;
}

bool take_text_input(std::string &text) {
	if (g_typed.empty()) return false;
	text = std::move(g_typed);
	g_typed.clear();
	return true;
}

void set_text_input_active(bool active) {
	if (active == g_text_active) return;
	g_text_active = active;
	g_typed.clear();
	g_edit_keys.clear(); // a stale key must not edit the next field
	if (active) SDL_StartTextInput();
	else SDL_StopTextInput();
}

void set_fullscreen(bool on) {
	g_fullscreen = on;
	if (SDL_SetWindowFullscreen(g_window, on ? SDL_WINDOW_FULLSCREEN_DESKTOP : 0) != 0) {
		log("fullscreen change failed: %s", SDL_GetError());
	}
}

bool fullscreen() {
	return g_fullscreen;
}

std::string exe_dir() {
	wchar_t buffer[MAX_PATH * 4];
	const DWORD n = GetModuleFileNameW(nullptr, buffer, (DWORD)(sizeof(buffer) / sizeof(buffer[0])));
	if (n == 0) return std::string();
	std::wstring path(buffer, n);
	const size_t slash = path.find_last_of(L"\\/");
	if (slash == std::wstring::npos) return std::string();
	path.erase(slash);
	return narrow(path);
}

bool run_detached(const std::string &command) {
	std::wstring cmdline = widen(command);
	if (cmdline.empty()) return false;
	STARTUPINFOW si = {};
	si.cb = sizeof(si);
	PROCESS_INFORMATION pi = {};
	const BOOL ok = CreateProcessW(nullptr, &cmdline[0], nullptr, nullptr, FALSE,
			DETACHED_PROCESS | CREATE_NEW_PROCESS_GROUP, nullptr, nullptr, &si, &pi);
	if (!ok) {
		log("run_detached failed: error %lu", (unsigned long)GetLastError());
		return false;
	}
	CloseHandle(pi.hThread);
	CloseHandle(pi.hProcess);
	return true;
}

bool install_package(const std::string &, std::string &why) {
	why = "the PC installs Prism with its setup program";
	return false;
}

} // namespace platform
