#include "cache.h"

#include "../platform/platform.h"
#include "../platform/threads.h"
#include "sha1.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
#include <dirent.h>

namespace torrent {
namespace cache {

namespace {

// The console's mutex type, like the rest of the engine (platform/threads.h);
// the standard one pulls in another threading dependency for the PS4 build.
threads::Mutex g_mutex;
std::string g_dir;
uint64_t g_max = 0;
uint64_t g_used = 0;
bool g_scanned = false;
bool g_full_logged = false;

void make_dir(const std::string &path) {
#ifdef _WIN32
	_mkdir(path.c_str());
#else
	mkdir(path.c_str(), 0755);
#endif
}

bool is_dir(const std::string &path) {
	struct stat st;
	return stat(path.c_str(), &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

uint64_t size_of(const std::string &path) {
	struct stat st;
	return stat(path.c_str(), &st) == 0 && (st.st_mode & S_IFMT) == S_IFREG ? (uint64_t)st.st_size : 0;
}

int64_t mtime_of(const std::string &path) {
	struct stat st;
	return stat(path.c_str(), &st) == 0 ? (int64_t)st.st_mtime : 0;
}

// Creates every component of `path` (a file's parent folders).
void ensure_dir(const std::string &path) {
	for (size_t i = 1; i < path.size(); i++) {
		if (path[i] != '/' && path[i] != '\\') continue;
		const std::string part = path.substr(0, i);
		if (part.size() <= 2) continue; // "F:" or "/"
		make_dir(part);
	}
	make_dir(path);
}

std::string hex_of(const uint8_t hash[20]) { return to_hex(hash, 20); }

struct Folder {
	std::string name;
	uint64_t bytes = 0;
	int64_t mtime = 0;
};

// Every torrent folder under the cache dir, with its size and the time it was
// last written to (writing a piece updates the folder's own timestamp).
std::vector<Folder> folders() {
	std::vector<Folder> out;
	if (g_dir.empty()) return out;
	DIR *root = opendir(g_dir.c_str());
	if (!root) return out;
	while (const dirent *e = readdir(root)) {
		if (!std::strcmp(e->d_name, ".") || !std::strcmp(e->d_name, "..")) continue;
		const std::string path = g_dir + e->d_name;
		if (!is_dir(path)) continue;
		Folder folder;
		folder.name = e->d_name;
		folder.mtime = mtime_of(path);
		if (DIR *sub = opendir(path.c_str())) {
			while (const dirent *f = readdir(sub)) {
				if (!std::strcmp(f->d_name, ".") || !std::strcmp(f->d_name, "..")) continue;
				folder.bytes += size_of(path + "/" + f->d_name);
			}
			closedir(sub);
		}
		out.push_back(folder);
	}
	closedir(root);
	return out;
}

void drop_folder(const std::string &name) {
	const std::string path = g_dir + name;
	if (DIR *sub = opendir(path.c_str())) {
		while (const dirent *f = readdir(sub)) {
			if (!std::strcmp(f->d_name, ".") || !std::strcmp(f->d_name, "..")) continue;
			std::remove((path + "/" + f->d_name).c_str());
		}
		closedir(sub);
	}
	std::remove(path.c_str()); // rmdir: only when empty
}

// Caller holds g_mutex.
void scan_locked() {
	if (g_scanned) return;
	g_used = 0;
	for (const Folder &folder : folders()) g_used += folder.bytes;
	g_scanned = true;
}

// Caller holds g_mutex. Drops the least recently written torrent folders other
// than `keep` until the cache plus `needed` more bytes fits under the cap.
uint64_t enforce_locked(const std::string &keep, uint64_t needed) {
	std::vector<Folder> list = folders();
	uint64_t total = 0;
	for (const Folder &f : list) total += f.bytes;
	if (total + needed <= g_max) {
		g_used = total;
		return 0;
	}
	std::sort(list.begin(), list.end(), [](const Folder &a, const Folder &b) { return a.mtime < b.mtime; });
	uint64_t freed = 0;
	for (const Folder &f : list) {
		if (total + needed <= g_max) break;
		if (f.name == keep) continue; // the torrent playing now stays
		drop_folder(f.name);
		total -= f.bytes;
		freed += f.bytes;
	}
	g_used = total;
	if (freed) {
		platform::log("torrent: disk cache at its cap; dropped %.0f MiB of older torrents", freed / 1048576.0);
	}
	return freed;
}

} // namespace

void set(const std::string &dir, uint64_t max_bytes) {
	threads::Lock lock(g_mutex);
	g_dir = dir;
	if (!g_dir.empty() && g_dir.back() != '/' && g_dir.back() != '\\') g_dir += '/';
	g_max = max_bytes;
	g_scanned = false;
	g_full_logged = false;
	if (!g_dir.empty()) ensure_dir(g_dir);
}

// A profile switch changes the cap without a restart: take it now and shrink
// what is already on disk to it, oldest torrents first.
void set_cap(uint64_t max_bytes) {
	threads::Lock lock(g_mutex);
	if (g_max == max_bytes) return;
	g_max = max_bytes;
	g_scanned = false;
	g_full_logged = false;
	if (g_dir.empty()) return;
	platform::log("torrent: disk cache cap now %llu MiB (profile changed)", (unsigned long long)(max_bytes >> 20));
	enforce_locked(std::string(), 0);
}

bool enabled() {
	threads::Lock lock(g_mutex);
	return !g_dir.empty() && g_max > 0;
}

std::string dir() {
	threads::Lock lock(g_mutex);
	return g_dir;
}

uint64_t max_bytes() {
	threads::Lock lock(g_mutex);
	return g_max;
}

std::string folder_for(const uint8_t info_hash[20]) {
	threads::Lock lock(g_mutex);
	if (g_dir.empty()) return std::string();
	return g_dir + hex_of(info_hash) + "/";
}

static std::string piece_path(const uint8_t info_hash[20], int index) {
	return folder_for(info_hash) + std::to_string(index) + ".piece";
}

bool has(const uint8_t info_hash[20], int index) {
	const std::string path = piece_path(info_hash, index);
	return size_of(path) > 0;
}

bool load(const uint8_t info_hash[20], int index, std::vector<uint8_t> &out) {
	const std::string path = piece_path(info_hash, index);
	const uint64_t size = size_of(path);
	if (size == 0) return false;
	FILE *file = std::fopen(path.c_str(), "rb");
	if (!file) return false;
	out.resize((size_t)size);
	const size_t got = std::fread(out.data(), 1, out.size(), file);
	std::fclose(file);
	if (got != out.size()) {
		out.clear();
		return false;
	}
	return true;
}

bool store(const uint8_t info_hash[20], int index, const std::vector<uint8_t> &data) {
	threads::Lock lock(g_mutex);
	if (g_dir.empty() || g_max == 0 || data.empty()) return false;
	const std::string keep = hex_of(info_hash);
	const std::string folder = g_dir + keep + "/";
	const std::string path = folder + std::to_string(index) + ".piece";
	const uint64_t existing = size_of(path);
	if (existing == data.size()) return true; // already cached
	scan_locked();
	const uint64_t grown = existing ? data.size() - std::min<uint64_t>(existing, data.size()) : data.size();
	if (g_used + grown > g_max) {
		enforce_locked(keep, grown);
		if (g_used + grown > g_max) {
			if (!g_full_logged) {
				g_full_logged = true;
				platform::log("torrent: disk cache is full (%.0f MiB); keeping playback on the network", g_max / 1048576.0);
			}
			return false;
		}
	}
	ensure_dir(folder);
	const std::string temporary = path + ".tmp";
	FILE *file = std::fopen(temporary.c_str(), "wb");
	if (!file) return false;
	const size_t written = std::fwrite(data.data(), 1, data.size(), file);
	std::fclose(file);
	if (written != data.size()) {
		std::remove(temporary.c_str());
		return false;
	}
	std::remove(path.c_str()); // rename() will not overwrite on Windows
	if (std::rename(temporary.c_str(), path.c_str()) != 0) {
		std::remove(temporary.c_str());
		return false;
	}
	g_used += grown;
	return true;
}

std::vector<int> cached(const uint8_t info_hash[20]) {
	std::vector<int> out;
	const std::string folder = folder_for(info_hash);
	if (folder.empty()) return out;
	DIR *dir = opendir(folder.c_str());
	if (!dir) return out;
	while (const dirent *e = readdir(dir)) {
		const char *dot = std::strrchr(e->d_name, '.');
		if (!dot || std::strcmp(dot, ".piece")) continue;
		const int index = std::atoi(e->d_name);
		if (index >= 0) out.push_back(index);
	}
	closedir(dir);
	std::sort(out.begin(), out.end());
	return out;
}

uint64_t total_bytes() {
	threads::Lock lock(g_mutex);
	uint64_t total = 0;
	for (const Folder &folder : folders()) total += folder.bytes;
	g_used = total;
	g_scanned = true;
	return total;
}

uint64_t enforce(const uint8_t keep_hash[20]) {
	threads::Lock lock(g_mutex);
	return enforce_locked(hex_of(keep_hash), 0);
}

} // namespace cache
} // namespace torrent
