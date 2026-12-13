#include "renderer.h"

#include <cstdio>

#include "../platform/platform.h"
#include "font.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdlib>
#include <cstring>

namespace {
bool gl_debug_enabled() {
	static const bool enabled = getenv("PRISM_GL_DEBUG") != nullptr;
	return enabled;
}
} // namespace

Texture make_texture(int width, int height, const uint8_t *rgba) {
	Texture t;
	t.width = width;
	t.height = height;
	for (int i = 0; i < 8 && glGetError() != GL_NO_ERROR; i++) {} // report only this allocation's result
	glGenTextures(1, &t.id);
	glBindTexture(GL_TEXTURE_2D, t.id);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	const GLenum error = glGetError();
	if (error != GL_NO_ERROR || t.id == 0) {
		// Piglet does not throw: without this check an out-of-memory upload left
		// a black texture and the player looked healthy (1.8.5 PS4 regression).
		platform::log("renderer: %dx%d texture failed (GL 0x%04X)", width, height, error);
		if (t.id != 0) glDeleteTextures(1, &t.id);
		return Texture();
	}
	return t;
}

// --- setup ----------------------------------------------------------------

bool Renderer::load(Program &p, const char *fragment) {
	p.id = platform::load_program("swordfish/vpBasic.vert", fragment);
	if (!p.id) {
		return false;
	}
	p.m_matrix = glGetUniformLocation(p.id, "uMMatrix");
	p.vp_matrix = glGetUniformLocation(p.id, "uVPMatrix");
	p.fill_color = glGetUniformLocation(p.id, "fillColor");
	p.texture = glGetUniformLocation(p.id, "texture");
	p.alpha = glGetUniformLocation(p.id, "alpha");
	static const float identity[16] = { 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1 };
	glUseProgram(p.id);
	glUniformMatrix4fv(p.m_matrix, 1, GL_FALSE, identity);
	glUniformMatrix4fv(p.vp_matrix, 1, GL_FALSE, identity);
	if (p.texture >= 0) {
		glUniform1i(p.texture, 0);
	}
	return true;
}

bool Renderer::init(int logical_width, int logical_height) {
	width_ = logical_width;
	height_ = logical_height;
	if (!load(programs_[SOLID], "swordfish/fpSolidColor.frag") || !load(programs_[IMAGE], "swordfish/fpAlphaTexture.frag") ||
			!load(programs_[MASK], "swordfish/fpAlphaColor.frag")) {
		platform::log("renderer: shader programs failed to load");
		return false;
	}

	transforms_.push_back(Transform{ 0, 0, 1, 1 });
	batch_.reserve(6 * 2048);
	return true;
}

void Renderer::set_logical_size(int logical_width, int logical_height) {
	if (logical_width <= 0 || logical_height <= 0) return;
	width_ = logical_width;
	height_ = logical_height;
}

void Renderer::begin_frame(const Color &clear) {
	backdrop_ = clear;
	int vx, vy, vw, vh;
	platform::viewport(vx, vy, vw, vh);
	glViewport(vx, vy, vw, vh);
	glDisable(GL_DEPTH_TEST);
	glDisable(GL_CULL_FACE);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
	glClearColor(0, 0, 0, 1);
	glClear(GL_COLOR_BUFFER_BIT); // letterbox bars (desktop)
	draw_calls_ = 0;
	rect(0, 0, (float)width_, (float)height_, clear);
}

// The backbuffer, read with glReadPixels before the swap: rows come back bottom
// up, which is exactly the order a BMP stores them in.
bool Renderer::save_frame(const std::string &path) {
	int vp[4] = { 0, 0, 0, 0 };
	glGetIntegerv(GL_VIEWPORT, vp);
	int w = vp[2], h = vp[3];
	if (w <= 0 || h <= 0) return false;
	// A capture runs on the frame thread, so its cost must stay bounded: a 4K
	// window read back and written pixel by pixel took seconds and looked like a
	// freeze. Above 4 megapixels every other pixel is kept, which still shows the
	// layout and keeps the write well under a frame budget.
	int step = 1;
	while ((size_t)(w / step) * (size_t)(h / step) > 4000000u) step++;
	std::vector<unsigned char> px((size_t)w * (size_t)h * 4);
	glPixelStorei(GL_PACK_ALIGNMENT, 1);
	glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, px.data());
	const int ow = w / step, oh = h / step; // written size after the step
	const int row = ow * 3 + ((4 - (ow * 3) % 4) % 4); // BMP rows are 4-byte aligned
	const int size = 54 + row * oh;
	std::vector<unsigned char> head((size_t)54, 0);
	head[0] = 'B'; head[1] = 'M';
	head[2] = (unsigned char)(size & 0xFF); head[3] = (unsigned char)((size >> 8) & 0xFF);
	head[4] = (unsigned char)((size >> 16) & 0xFF); head[5] = (unsigned char)((size >> 24) & 0xFF);
	head[10] = 54;
	head[14] = 40;
	head[18] = (unsigned char)(ow & 0xFF); head[19] = (unsigned char)((ow >> 8) & 0xFF);
	head[22] = (unsigned char)(oh & 0xFF); head[23] = (unsigned char)((oh >> 8) & 0xFF);
	head[26] = 1;
	head[28] = 24;
	FILE *f = std::fopen(path.c_str(), "wb");
	if (!f) return false;
	std::fwrite(head.data(), 1, head.size(), f);
	std::vector<unsigned char> line((size_t)row, 0);
	for (int y = 0; y < oh; y++) {
		for (int x = 0; x < ow; x++) {
			const unsigned char *p = &px[((size_t)(y * step) * (size_t)w + (size_t)(x * step)) * 4];
			line[(size_t)x * 3 + 0] = p[2];
			line[(size_t)x * 3 + 1] = p[1];
			line[(size_t)x * 3 + 2] = p[0];
		}
		std::fwrite(line.data(), 1, line.size(), f);
	}
	std::fclose(f);
	return true;
}

void Renderer::end_frame() {
	flush();
	last_draw_calls_ = draw_calls_;
	if (!debug_frame_ && gl_debug_enabled()) {
		debug_frame_ = true;
		const GLenum error = glGetError();
		platform::log("GLDEBUG frame draw_calls=%d glGetError_after_draws=0x%04X", draw_calls_, error);
	}
}

// --- transforms -------------------------------------------------------------

void Renderer::push(float cx, float cy, float scale, float opacity) {
	// Nested transforms compose: transform_point applies the innermost first.
	transforms_.push_back(Transform{ cx, cy, scale, transforms_.back().opacity * opacity });
}

void Renderer::pop() {
	if (transforms_.size() > 1) {
		transforms_.pop_back();
	}
}

// --- batching ---------------------------------------------------------------

void Renderer::flush() {
	if (batch_.empty()) {
		return;
	}
	const Program &p = programs_[batch_kind_];
	glUseProgram(p.id);
	if (batch_kind_ != SOLID) {
		glActiveTexture(GL_TEXTURE0);
		glBindTexture(GL_TEXTURE_2D, batch_texture_);
	}
	if (!debug_first_batch_ && gl_debug_enabled()) {
		debug_first_batch_ = true;
		const Vertex &v = batch_[0];
		platform::log("GLDEBUG first_batch vertices=%zu first_vertex=(%.3f,%.3f,%.3f,%.3f) color=(%.3f,%.3f,%.3f,%.3f)",
				batch_.size(), v.x, v.y, v.z, v.w, batch_color_.r, batch_color_.g, batch_color_.b, batch_color_.a);
	}
	if (p.fill_color >= 0) {
		glUniform4f(p.fill_color, batch_color_.r, batch_color_.g, batch_color_.b, batch_color_.a);
	}
	if (p.alpha >= 0) {
		glUniform1f(p.alpha, batch_color_.a);
	}
#if defined(_WIN32) || defined(PRISM_WINDOWS_VBO)
	if (vertex_buffer_ == 0) {
		glGenBuffers(1, &vertex_buffer_);
	}
	if (vertex_buffer_ != 0) {
		glBindBuffer(GL_ARRAY_BUFFER, vertex_buffer_);
		glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(batch_.size() * sizeof(Vertex)), batch_.data(), GL_STREAM_DRAW);
		glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex),
				reinterpret_cast<const GLvoid *>(static_cast<uintptr_t>(offsetof(Vertex, x))));
		glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex),
				reinterpret_cast<const GLvoid *>(static_cast<uintptr_t>(offsetof(Vertex, u))));
		if (!vertex_buffer_reported_) {
			vertex_buffer_reported_ = true;
			const GLenum error = glGetError();
			if (error != GL_NO_ERROR) platform::log("renderer: first vertex buffer upload failed (GL 0x%04X)", error);
			else platform::log("renderer: vertex buffer path active");
		}
	} else {
		if (!vertex_buffer_reported_) {
			vertex_buffer_reported_ = true;
			platform::log("renderer: vertex buffer creation failed (GL 0x%04X)", glGetError());
		}
		glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), &batch_[0].x);
		glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), &batch_[0].u);
	}
#else
	glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE, sizeof(Vertex), &batch_[0].x);
	glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), &batch_[0].u);
#endif
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glDrawArrays(GL_TRIANGLES, 0, (GLsizei)batch_.size());
	batch_.clear();
	draw_calls_++;
}

void Renderer::transform_point(float &x, float &y) const {
	for (size_t i = transforms_.size(); i-- > 0;) {
		const Transform &t = transforms_[i];
		x = t.cx + (x - t.cx) * t.scale;
		y = t.cy + (y - t.cy) * t.scale;
	}
}

void Renderer::batch(Kind kind, GLuint texture, const Color &c, size_t vertices) {
	const bool same = kind == batch_kind_ && (kind == SOLID || texture == batch_texture_) && c.r == batch_color_.r &&
			c.g == batch_color_.g && c.b == batch_color_.b && c.a == batch_color_.a;
	if (!same || batch_.size() + vertices > batch_.capacity()) {
		flush();
		batch_kind_ = kind;
		batch_texture_ = texture;
		batch_color_ = c;
	}
}

// Solid triangle (fpSolidColor), batched with rectangles of the same colour.
void Renderer::triangle(float x0, float y0, float x1, float y1, float x2, float y2, const Color &color) {
	const Color c = color.with_alpha(transforms_.back().opacity);
	if (c.a <= 0.001f) {
		return;
	}
	batch(SOLID, 0, c, 3);
	const float sx = 2.0f / width_, sy = 2.0f / height_;
	const float xs[3] = { x0, x1, x2 }, ys[3] = { y0, y1, y2 };
	for (int i = 0; i < 3; i++) {
		float x = xs[i], y = ys[i];
		transform_point(x, y);
		batch_.push_back(Vertex{ x * sx - 1.0f, 1.0f - y * sy, 0, 1, 0, 0 });
	}
}

// Quarter-circle fan for corner `corner` (0 top-left, 1 top-right,
// 2 bottom-right, 3 bottom-left) of the circle centred at (cx, cy).
// inside = the rounded corner itself; otherwise the cap outside the arc
// (filling the square's corner, used to round images over a backdrop).
void Renderer::corner_fan(float cx, float cy, float r, int corner, bool inside, const Color &c) {
	const int segments = std::clamp((int)(r / 2.0f), 6, 16);
	const float start = 3.14159265f * (1.0f + 0.5f * corner); // 180, 270, 360, 450 degrees
	// Outer corner of the square this arc rounds off.
	const float ox = cx + ((corner == 1 || corner == 2) ? r : -r);
	const float oy = cy + ((corner == 2 || corner == 3) ? r : -r);
	const float px = inside ? cx : ox, py = inside ? cy : oy;
	float ax = cx + r * std::cos(start), ay = cy + r * std::sin(start);
	for (int i = 1; i <= segments; i++) {
		const float a = start + 0.5f * 3.14159265f * i / segments;
		const float bx = cx + r * std::cos(a), by = cy + r * std::sin(a);
		triangle(px, py, ax, ay, bx, by, c);
		ax = bx;
		ay = by;
	}
}

void Renderer::emit_quad(Kind kind, GLuint texture, const Color &color, float x, float y, float w, float h, float u0,
		float v0, float u1, float v1) {
	float x0 = x, y0 = y, x1 = x + w, y1 = y + h;
	transform_point(x0, y0);
	transform_point(x1, y1);
	// MASK colours arrive opaque with opacity already applied (see mask_quad).
	const Color c = kind == MASK ? color : color.with_alpha(transforms_.back().opacity);
	if (c.a <= 0.001f) {
		return;
	}
	batch(kind, texture, c, 6);
	const float sx = 2.0f / width_, sy = 2.0f / height_;
	const float X0 = x0 * sx - 1.0f, X1 = x1 * sx - 1.0f;
	const float Y0 = 1.0f - y0 * sy, Y1 = 1.0f - y1 * sy;
	const Vertex tl{ X0, Y0, 0, 1, u0, v0 }, tr{ X1, Y0, 0, 1, u1, v0 };
	const Vertex bl{ X0, Y1, 0, 1, u0, v1 }, br{ X1, Y1, 0, 1, u1, v1 };
	batch_.push_back(tl);
	batch_.push_back(bl);
	batch_.push_back(tr);
	batch_.push_back(tr);
	batch_.push_back(bl);
	batch_.push_back(br);
}

// --- primitives ---------------------------------------------------------------

void Renderer::rect(float x, float y, float w, float h, const Color &c) {
	if (w > 0 && h > 0) {
		emit_quad(SOLID, 0, c, x, y, w, h, 0, 0, 1, 1);
	}
}

void Renderer::mask_quad(GLuint texture, float x, float y, float w, float h, float u0, float v0, float u1, float v1,
		const Color &c) {
	// fpAlphaColor ignores fillColor's alpha, so translucent text is drawn
	// opaque, pre-blended toward the backdrop (identical on solid backgrounds).
	const float a = c.a * transforms_.back().opacity;
	Color blended = a >= 0.999f ? c : mix(backdrop_, c, a);
	blended.a = 1;
	emit_quad(MASK, texture, blended, x, y, w, h, u0, v0, u1, v1);
}

void Renderer::rounded_rect(float x, float y, float w, float h, float radius, const Color &c) {
	const float r = std::min(radius, std::min(w, h) / 2.0f);
	if (r <= 0.5f) {
		rect(x, y, w, h, c);
		return;
	}
	// Middle column + left/right strips, then the four anti-aliased corners.
	rect(x + r, y, w - 2 * r, h, c);
	rect(x, y + r, r, h - 2 * r, c);
	rect(x + w - r, y + r, r, h - 2 * r, c);
	// Corners as triangle fans with the solid shader. (Textured corners via
	// fpAlphaColor showed notches on PS4 hardware; solid geometry is exact.)
	corner_fan(x + r, y + r, r, 0, true, c);
	corner_fan(x + w - r, y + r, r, 1, true, c);
	corner_fan(x + w - r, y + h - r, r, 2, true, c);
	corner_fan(x + r, y + h - r, r, 3, true, c);
}

void Renderer::round_corners(float x, float y, float w, float h, float radius, const Color &background) {
	const float r = std::min(radius, std::min(w, h) / 2.0f);
	corner_fan(x + r, y + r, r, 0, false, background);
	corner_fan(x + w - r, y + r, r, 1, false, background);
	corner_fan(x + w - r, y + h - r, r, 2, false, background);
	corner_fan(x + r, y + h - r, r, 3, false, background);
}

void Renderer::image_cover(const Texture &t, float x, float y, float w, float h, float alpha) {
	if (!t.valid() || w <= 0 || h <= 0) {
		return;
	}
	// Crop the texture to the box's aspect ratio, centred.
	float u0 = 0, v0 = 0, u1 = 1, v1 = 1;
	const float box = w / h, img = (float)t.picture_width() / t.height;
	if (img > box) {
		const float keep = box / img;
		u0 = (1 - keep) / 2;
		u1 = u0 + keep;
	} else {
		const float keep = img / box;
		v0 = (1 - keep) / 2;
		v1 = v0 + keep;
	}
	const float shown = (float)t.picture_width() / t.width; // padding columns stay off screen
	emit_quad(IMAGE, t.id, Color{ 1, 1, 1, alpha }, x, y, w, h, u0 * shown, v0, u1 * shown, v1);
}

void Renderer::image_stretch(const Texture &t, float x, float y, float w, float h) {
	if (!t.valid() || w <= 0 || h <= 0) {
		return;
	}
	const float shown = (float)t.picture_width() / t.width; // padding columns stay off screen
	emit_quad(IMAGE, t.id, Color{ 1, 1, 1, 1 }, x, y, w, h, 0, 0, shown, 1);
}

// A 1x256 texture: rgb = the fade colour, alpha = 0..1 top to bottom.
// Drawn with fpAlphaTexture (proven on PS4 by every image), not fpAlphaColor.
const Texture &Renderer::ramp(const Color &c) {
	const uint32_t key = ((uint32_t)(c.r * 255) << 16) | ((uint32_t)(c.g * 255) << 8) | (uint32_t)(c.b * 255);
	auto it = ramps_.find(key);
	if (it != ramps_.end()) {
		return it->second;
	}
	std::vector<uint8_t> px(256 * 4);
	for (int y = 0; y < 256; y++) {
		px[y * 4 + 0] = (uint8_t)(c.r * 255);
		px[y * 4 + 1] = (uint8_t)(c.g * 255);
		px[y * 4 + 2] = (uint8_t)(c.b * 255);
		px[y * 4 + 3] = (uint8_t)y;
	}
	return ramps_[key] = make_texture(1, 256, px.data());
}

// A 256x1 texture: rgb = the fade colour, alpha = 0..1 left to right.
const Texture &Renderer::ramp_h(const Color &c) {
	const uint32_t key = ((uint32_t)(c.r * 255) << 16) | ((uint32_t)(c.g * 255) << 8) | (uint32_t)(c.b * 255);
	auto it = ramps_h_.find(key);
	if (it != ramps_h_.end()) {
		return it->second;
	}
	std::vector<uint8_t> px(256 * 4);
	for (int x = 0; x < 256; x++) {
		px[x * 4 + 0] = (uint8_t)(c.r * 255);
		px[x * 4 + 1] = (uint8_t)(c.g * 255);
		px[x * 4 + 2] = (uint8_t)(c.b * 255);
		px[x * 4 + 3] = (uint8_t)x;
	}
	return ramps_h_[key] = make_texture(256, 1, px.data());
}

void Renderer::horizontal_fade(float x, float y, float w, float h, const Color &c, float alpha_left, float alpha_right) {
	const float u0 = std::clamp(alpha_left, 0.0f, 1.0f) * 255.0f / 256.0f + 0.5f / 256.0f;
	const float u1 = std::clamp(alpha_right, 0.0f, 1.0f) * 255.0f / 256.0f + 0.5f / 256.0f;
	emit_quad(IMAGE, ramp_h(c).id, Color{ 1, 1, 1, c.a }, x, y, w, h, u0, 0.5f, u1, 0.5f);
}

void Renderer::vertical_fade(float x, float y, float w, float h, const Color &c, float alpha_top, float alpha_bottom) {
	// The ramp's alpha equals v, so sample v = alpha_top..alpha_bottom.
	const float v0 = std::clamp(alpha_top, 0.0f, 1.0f) * 255.0f / 256.0f + 0.5f / 256.0f;
	const float v1 = std::clamp(alpha_bottom, 0.0f, 1.0f) * 255.0f / 256.0f + 0.5f / 256.0f;
	emit_quad(IMAGE, ramp(c).id, Color{ 1, 1, 1, c.a }, x, y, w, h, 0.5f, v0, 0.5f, v1);
}

float Renderer::text(Font &font, const std::string &utf8, float x, float baseline, const Color &c) {
	return font.draw(*this, utf8, x, baseline, c);
}
