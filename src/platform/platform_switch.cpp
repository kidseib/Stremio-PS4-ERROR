// Nintendo Switch platform layer (devkitA64 + libnx + SDL2 + Mesa GLES2).
//
// Same contract as platform_ps4.cpp and platform_desktop.cpp: one window, one
// GLES2 context, pad input, file helpers and a log. Everything above this file
// is shared and unchanged.
//
// Layout on the SD card (sdmc:/switch/prism/):
//   prism.nro        this program (built by Makefile.switch)
//   assets/          fonts and misc/ copied from the repository's assets/
//   prism.log        written at every start
//   ...              every setting and cache, through platform::data_dir()
//
// Memory: hbmenu started from the Album runs this NRO as an applet (~425 MB).
// Started from a HOME tile, or from hbmenu with a title override, it runs as an
// application (~3.2 GB). system_profile reads that through full_memory().
#define SDL_MAIN_HANDLED

#include "platform.h"
#include "platform_switch.h"
#include "threads.h"

#include "../render/gl.h"

#include <switch.h>
#include <SDL2/SDL.h>

#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

namespace {

const char *DATA_DIR = "sdmc:/switch/prism/";
const char *LOG_NAME = "prism.log";
const double FRAME_SECONDS = 1.0 / 60.0;
const int LOGICAL_W = 1920, LOGICAL_H = 1080;

FILE *g_log = nullptr;
SDL_Window *g_window = nullptr;
SDL_GLContext g_context = nullptr;
SDL_GameController *g_pad = nullptr;
int g_width = 1920, g_height = 1080;
double g_last_present = 0.0;
std::string g_base_path;   // folder of the running NRO, with a trailing '/'
bool g_full_memory = false;
bool g_ready = false;

void ensure_dir(const std::string &path) {
	if (path.empty()) return;
	mkdir(path.c_str(), 0777); // SD card has no POSIX modes; failure is not fatal
}

// Every parent of `path`, in order, so mkdir can create a nested folder.
void ensure_folder_of(const std::string &path) {
	for (size_t i = 1; i < path.size(); i++) {
		if (path[i] != '/') continue;
		const std::string part = path.substr(0, i + 1);
		if (part == "sdmc:/" || part.size() <= 6) continue;
		ensure_dir(part);
	}
}

std::string folder_of(const std::string &path) {
	const size_t slash = path.find_last_of('/');
	return slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
}

// --- shaders -------------------------------------------------------------
// The same three programs the desktop build compiles at run time; Mesa on the
// Switch compiles GLSL ES 1.00, so no offline shader step is needed.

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

struct Fragment {
	const char *name;
	const char *source;
};

const Fragment FRAGMENTS[] = {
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
		char info[512] = {};
		glGetShaderInfoLog(sh, sizeof(info), nullptr, info);
		platform::log("switch: shader %s failed: %s", name, info);
		glDeleteShader(sh);
		return 0;
	}
	return sh;
}

} // namespace

namespace platform {

bool full_memory() { return g_full_memory; }

const char *memory_label() { return g_full_memory ? "application (about 3.2 GB)" : "applet (about 425 MB)"; }

void log(const char *fmt, ...) {
	static threads::Mutex mutex;
	static char buf[1024];
	threads::Lock lock(mutex);
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(buf, sizeof(buf), fmt, ap);
	va_end(ap);
	printf("[prism] %s\n", buf);
	if (g_log) {
		fprintf(g_log, "%s\n", buf);
		fflush(g_log);
	}
}

void set_program_path(const char *path) {
	if (path && *path) {
		g_base_path = folder_of(path);
		if (!g_base_path.empty()) return;
	}
	g_base_path = DATA_DIR;
}

// Creates the window, the GLES2 context and the pad. The window is the console's
// own canvas: 1280x720 in handheld, 1920x1080 docked.
bool init(int width, int height) {
	(void)width;
	(void)height;
	ensure_folder_of(std::string(DATA_DIR) + "x");
	// A copy of the log that survives a crash is worth more than the old one.
	const std::string log_path = std::string(DATA_DIR) + LOG_NAME;
	const std::string old_log = log_path + ".old";
	rename(log_path.c_str(), old_log.c_str());
	g_log = fopen(log_path.c_str(), "w");
	if (g_log) setvbuf(g_log, nullptr, _IOLBF, 0);
	log("Prism %s starting (Switch)", APP_VERSION);

	g_full_memory = appletGetAppletType() == AppletType_Application;
	log("switch: %s, applet type %d", memory_label(), (int)appletGetAppletType());

	socketInitializeDefault();

	const AppletOperationMode mode = appletGetOperationMode();
	g_width = mode == AppletOperationMode_Console ? 1920 : 1280;
	g_height = mode == AppletOperationMode_Console ? 1080 : 720;
	log("switch: %s mode", mode == AppletOperationMode_Console ? "docked" : "handheld");

	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS) != 0) {
		log("SDL_Init failed: %s", SDL_GetError());
		return false;
	}
	SDL_SetMainReady();
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
	SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);

	g_window = SDL_CreateWindow("Prism", 0, 0, g_width, g_height, SDL_WINDOW_OPENGL | SDL_WINDOW_SHOWN);
	if (!g_window) {
		log("SDL_CreateWindow failed: %s", SDL_GetError());
		return false;
	}
	g_context = SDL_GL_CreateContext(g_window);
	if (!g_context) {
		log("SDL_GL_CreateContext failed: %s", SDL_GetError());
		return false;
	}
	SDL_GL_MakeCurrent(g_window, g_context);
	SDL_GL_SetSwapInterval(1);
	if (SDL_NumJoysticks() > 0) g_pad = SDL_GameControllerOpen(0);
	log("switch: pad %s", g_pad ? "open" : "not open");
	log("GL_VERSION=%s", (const char *)glGetString(GL_VERSION));
	g_last_present = now();
	g_ready = true;
	return true;
}

namespace {

uint32_t pad_buttons() {
	uint32_t held = 0;
	if (!g_pad) return held;
	auto b = [](SDL_GameControllerButton button) { return SDL_GameControllerGetButton(g_pad, button) != 0; };
	if (b(SDL_CONTROLLER_BUTTON_DPAD_UP)) held |= BUTTON_UP;
	if (b(SDL_CONTROLLER_BUTTON_DPAD_DOWN)) held |= BUTTON_DOWN;
	if (b(SDL_CONTROLLER_BUTTON_DPAD_LEFT)) held |= BUTTON_LEFT;
	if (b(SDL_CONTROLLER_BUTTON_DPAD_RIGHT)) held |= BUTTON_RIGHT;
	// Nintendo face labels run A (right), B (bottom), X (top), Y (left). Prism's
	// logical ACCEPT stays A and BACK stays B, which is how the console's own
	// menus read.
	if (b(SDL_CONTROLLER_BUTTON_A)) held |= BUTTON_ACCEPT;
	if (b(SDL_CONTROLLER_BUTTON_B)) held |= BUTTON_BACK;
	if (b(SDL_CONTROLLER_BUTTON_X)) held |= BUTTON_SQUARE;
	if (b(SDL_CONTROLLER_BUTTON_Y)) held |= BUTTON_TRIANGLE;
	if (b(SDL_CONTROLLER_BUTTON_START)) held |= BUTTON_OPTIONS;
	if (b(SDL_CONTROLLER_BUTTON_LEFTSHOULDER)) held |= BUTTON_L1;
	if (b(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) held |= BUTTON_R1;
	if (b(SDL_CONTROLLER_BUTTON_LEFTSTICK)) held |= BUTTON_R3;
	// The left stick works like the D-pad, as on the PS4.
	const int sx = SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_LEFTX);
	const int sy = SDL_GameControllerGetAxis(g_pad, SDL_CONTROLLER_AXIS_LEFTY);
	if (sx < -16384) held |= BUTTON_LEFT;
	if (sx > 16384) held |= BUTTON_RIGHT;
	if (sy < -16384) held |= BUTTON_UP;
	if (sy > 16384) held |= BUTTON_DOWN;
	return held;
}

} // namespace

bool poll(uint32_t &held) {
	held = 0;
	SDL_Event e;
	while (SDL_PollEvent(&e)) {
		if (e.type == SDL_QUIT) return false;
		if (e.type == SDL_CONTROLLERDEVICEADDED && !g_pad) g_pad = SDL_GameControllerOpen(e.cdevice.which);
		if (e.type == SDL_CONTROLLERDEVICEREMOVED && g_pad &&
				e.cdevice.which == SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_pad))) {
			SDL_GameControllerClose(g_pad);
			g_pad = nullptr;
		}
	}
	// libnx reports here when the user closes the applet or the HOME menu asks
	// the app to go away.
	if (!appletMainLoop()) return false;
	held = pad_buttons();
	return true;
}

void present() {
	if (g_window) SDL_GL_SwapWindow(g_window);
	const double elapsed = now() - g_last_present;
	if (elapsed < FRAME_SECONDS) SDL_Delay((Uint32)((FRAME_SECONDS - elapsed) * 1000.0));
	g_last_present = now();
}

double now() {
	return (double)armGetSystemTick() / (double)armGetSystemTickFreq();
}

std::string asset_path(const std::string &relative) {
	return (g_base_path.empty() ? std::string(DATA_DIR) : g_base_path) + "assets/" + relative;
}

void viewport(int &x, int &y, int &w, int &h) {
	int dw = 0, dh = 0;
	if (g_window) SDL_GL_GetDrawableSize(g_window, &dw, &dh);
	if (dw <= 0 || dh <= 0) {
		x = 0;
		y = 0;
		w = g_width;
		h = g_height;
		return;
	}
	// Letterbox the 16:9 logical space into the console canvas.
	const float target = (float)LOGICAL_W / LOGICAL_H;
	if ((float)dw / dh > target) {
		h = dh;
		w = (int)(dh * target);
	} else {
		w = dw;
		h = (int)(dw / target);
	}
	x = (dw - w) / 2;
	y = (dh - h) / 2;
}

void window_pixels(int &w, int &h) {
	w = g_width;
	h = g_height;
}

void set_logical_size(int w, int h) {
	(void)w;
	(void)h;
}

PadKind pad_kind() { return PAD_XBOX; }

void set_pointer(Pointer) {}

bool open_url(const std::string &) { return false; }
bool copy_text(const std::string &) { return false; }
void set_fullscreen(bool) {}
bool fullscreen() { return true; }
bool should_quit() { return false; }

std::string data_dir() {
	ensure_folder_of(std::string(DATA_DIR) + "x");
	return DATA_DIR;
}

std::string legacy_data_dir() { return std::string(); }

void harden_data_dir(const std::string &) {
	// The SD card is FAT32 or exFAT: it has no POSIX modes to tighten.
}

bool list_dir(const std::string &path, std::vector<std::string> &names) {
	names.clear();
	DIR *dir = opendir(path.c_str());
	if (!dir) return false;
	while (dirent *entry = readdir(dir)) {
		const std::string name = entry->d_name;
		if (name == "." || name == "..") continue;
		names.push_back(name);
	}
	closedir(dir);
	return true;
}

int64_t unix_time() { return (int64_t)time(nullptr); }

bool read_file(const std::string &path, std::string &out) {
	FILE *f = fopen(path.c_str(), "rb");
	if (!f) return false;
	out.clear();
	char buffer[8192];
	size_t n = 0;
	while ((n = fread(buffer, 1, sizeof(buffer), f)) > 0) out.append(buffer, n);
	fclose(f);
	return true;
}

bool write_file(const std::string &path, const std::string &data) {
	ensure_folder_of(path);
	FILE *f = fopen(path.c_str(), "wb");
	if (!f) return false;
	const bool ok = data.empty() || fwrite(data.data(), 1, data.size(), f) == data.size();
	return fclose(f) == 0 && ok;
}

bool remove_file(const std::string &path) { return ::remove(path.c_str()) == 0; }

bool replace_file(const std::string &source, const std::string &destination) {
	return ::rename(source.c_str(), destination.c_str()) == 0;
}

std::string exe_dir() {
	if (g_base_path.empty()) return std::string();
	return g_base_path.substr(0, g_base_path.size() - 1);
}

bool run_detached(const std::string &) { return false; }

bool install_package(const std::string &, std::string &why) {
	why = "this build cannot install an update; replace prism.nro on the SD card and start it again";
	return false;
}

bool take_text_input(std::string &) { return false; }
void set_text_input_active(bool) {}

unsigned int load_program(const char *vertex_name, const char *fragment_name) {
	const GLuint vs = compile(GL_VERTEX_SHADER, VP_BASIC, vertex_name);
	const char *source = nullptr;
	for (const Fragment &f : FRAGMENTS) {
		if (strcmp(f.name, fragment_name) == 0) source = f.source;
	}
	if (!vs || !source) {
		if (vs) glDeleteShader(vs);
		log("switch: no shader source for %s", fragment_name);
		return 0;
	}
	const GLuint fs = compile(GL_FRAGMENT_SHADER, source, fragment_name);
	if (!fs) {
		glDeleteShader(vs);
		return 0;
	}
	GLuint program = glCreateProgram();
	glAttachShader(program, vs);
	glAttachShader(program, fs);
	glLinkProgram(program);
	GLint ok = 0;
	glGetProgramiv(program, GL_LINK_STATUS, &ok);
	glDeleteShader(vs);
	glDeleteShader(fs);
	if (!ok) {
		char info[512] = {};
		glGetProgramInfoLog(program, sizeof(info), nullptr, info);
		log("switch: program %s failed: %s", fragment_name, info);
		glDeleteProgram(program);
		return 0;
	}
	return program;
}

} // namespace platform
