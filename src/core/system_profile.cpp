#include "system_profile.h"

#include "json.h"

#include "../platform/platform.h"
#if defined(PRISM_SWITCH)
#include "../platform/platform_switch.h"
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cwchar>
#include <memory>
#include <thread>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0600
#endif
#include <windows.h>
#include <winioctl.h>
#include <dxgi.h>
#elif defined(STREMIO_PS4)
#elif defined(PRISM_SWITCH)
// The Switch has no /proc and no sysfs; the profile is fixed (fixed_switch()).
#else
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <sys/utsname.h>
#include <unistd.h>
#include <filesystem>
#include <fstream>
#endif

namespace system_profile {
namespace {

using Clock = std::chrono::steady_clock;

double milliseconds(Clock::time_point from) {
	return std::chrono::duration<double, std::milli>(Clock::now() - from).count();
}

std::string ram_text(uint64_t mb) {
	char text[32];
	if (mb >= 10 * 1024) snprintf(text, sizeof(text), "%.0f GB", mb / 1024.0);
	else if (mb >= 1024) snprintf(text, sizeof(text), "%.1f GB", mb / 1024.0);
	else snprintf(text, sizeof(text), "%llu MB", (unsigned long long)mb);
	return text;
}

Profile make(Tier tier, const char *label, const Values &values, const std::string &summary, const std::string &reason) {
	Profile p;
	p.tier = tier;
	p.label = label;
	p.values = values;
	p.summary = summary;
	p.reason = reason;
	return p;
}

Profile balanced_fallback() {
	Profile p = make(Tier::Balanced, "balanced", Values(), "balanced: hardware could not be read",
			"The machine could not be read; balanced is the safe choice.");
	p.fallback = true;
	return p;
}

} // namespace

Profile choose(const Inputs &in) {
	if (!in.readable || in.cores <= 0 || in.ram_mb == 0) return balanced_fallback();

	Values v;
	Tier tier = Tier::Balanced;
	const char *label = "balanced";
	std::string reason;

	if (in.cores <= 2 || in.ram_mb < 4096) {
		tier = Tier::Low;
		label = "low";
		v = Values{ 1, 128, 2, 12, 15, 24, 64, 96, 64, 256, 1, 48 };
		reason = "2 cores or less, or less than 4 GB of RAM: small buffers and few peers keep playback smooth.";
	} else if (in.cores >= 12 && in.ram_mb >= 32768 && in.ssd == 1) {
		tier = Tier::Max;
		label = "max";
		v = Values{ 0, 1024, 8, 48, 80, 96, 224, 384, 256, 2048, 4, 384 };
		reason = "12 or more cores, 32 GB or more and an SSD: FFmpeg chooses its threads and the caches grow.";
	} else if (in.cores >= 8 && in.ram_mb >= 16384) {
		tier = Tier::High;
		label = "high";
		v = Values{ 4, 512, 6, 36, 50, 64, 160, 256, 160, 1024, 3, 192 };
		reason = "8 or more cores and 16 GB or more: more threads, read-ahead and probes.";
	} else {
		tier = Tier::Balanced;
		label = "balanced";
		v = Values();
		reason = "4 to 7 cores, or 4 to 15 GB of RAM: the safe middle for 1080p software decode.";
	}

	std::string summary = std::string(label) + ": " + std::to_string(in.cores) +
			(in.cores == 1 ? " core" : " cores") + ", " + ram_text(in.ram_mb);
	if (!in.gpu.empty()) summary += ", " + in.gpu;
	Profile p = make(tier, label, v, summary, reason);
	p.cores = in.cores;
	return p;
}

Values effective(const Profile &profile, const Overrides &o) {
	Values v = profile.values;
	v.decode_threads = std::clamp(o.decode_threads >= 0 ? o.decode_threads : v.decode_threads, 0, 16);
	v.range_ahead_mb = std::clamp(o.range_ahead_mb >= 0 ? o.range_ahead_mb : v.range_ahead_mb, 4, 128);
	v.art_cache_mb = std::clamp(o.art_cache_mb >= 0 ? o.art_cache_mb : v.art_cache_mb, 32, 1024);
	v.probe_streams = std::clamp(o.probe_streams >= 0 ? o.probe_streams : v.probe_streams, 0, 4);
	v.torrent_peers = std::clamp(o.torrent_peers >= 0 ? o.torrent_peers : v.torrent_peers, 4, 200);
	return v;
}

namespace {

Profile g_profile = balanced_fallback();
Values g_values;
Overrides g_overrides;

#if defined(STREMIO_PS4)

Profile fixed_ps4() {
	Profile p = make(Tier::Balanced, "PS4",
			Values{ 5, 256, 4, 24, 50, 40, 112, 160, 96, 0, 0, 64 },
			"PS4: fixed profile (8 cores, 8 GB)",
			"The console keeps its measured profile; nothing is probed at start.");
	p.cores = 8;
	p.fallback = false;
	return p;
}

#elif defined(PRISM_SWITCH)

// Two budgets, because the same NRO gets very different memory depending on
// where the homebrew menu was started from (see docs/SWITCH.md):
//   applet mode      (hbmenu from the Album)        about 425 MB
//   application mode (HOME tile, or title override) about 3.2 GB
// The values are deliberately smaller than the PS4's: the console decodes in
// hardware, so the big software-decode buffers are not needed, and the poster
// cache is the first thing that must never crowd out a video frame.
Profile fixed_switch() {
	if (platform::full_memory()) {
		Profile p = make(Tier::High, "Switch",
				Values{ 3, 512, 6, 32, 40, 64, 96, 128, 64, 512, 2, 96 },
				"Switch: application mode (4 cores, about 3.2 GB)",
				"Application mode: room for the full poster cache and a deep video buffer.");
		p.cores = 4;
		p.fallback = false;
		return p;
	}
	Profile p = make(Tier::Low, "Switch (applet)",
			Values{ 2, 256, 2, 8, 20, 24, 24, 32, 48, 0, 1, 24 },
			"Switch: applet mode (4 cores, about 425 MB)",
			"Applet mode: small caches only. Start from the HOME tile for the full budget.");
	p.cores = 4;
	p.fallback = false;
	return p;
}

#elif defined(_WIN32)

std::wstring widen(const std::string &text) {
	if (text.empty()) return std::wstring();
	const int n = MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0);
	if (n <= 0) return std::wstring();
	std::wstring out((size_t)n, L'\0');
	MultiByteToWideChar(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), n);
	return out;
}

std::string narrow(const std::wstring &text) {
	if (text.empty()) return std::string();
	const int n = WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), nullptr, 0, nullptr, nullptr);
	if (n <= 0) return std::string();
	std::string out((size_t)n, '\0');
	WideCharToMultiByte(CP_UTF8, 0, text.data(), (int)text.size(), out.data(), n, nullptr, nullptr);
	return out;
}

std::wstring reg_string(const wchar_t *path, const wchar_t *name) {
	wchar_t buffer[512] = {};
	DWORD bytes = sizeof(buffer), type = 0;
	if (RegGetValueW(HKEY_LOCAL_MACHINE, path, name, RRF_RT_REG_SZ, &type, buffer, &bytes) != ERROR_SUCCESS) return {};
	if (bytes < sizeof(wchar_t)) return {};
	return std::wstring(buffer, bytes / sizeof(wchar_t) - 1);
}

bool reg_dword(const wchar_t *path, const wchar_t *name, DWORD &out) {
	DWORD bytes = sizeof(out), type = 0;
	return RegGetValueW(HKEY_LOCAL_MACHINE, path, name, RRF_RT_REG_DWORD, &type, &out, &bytes) == ERROR_SUCCESS;
}

int seek_penalty(HANDLE device) {
	STORAGE_PROPERTY_QUERY query = {};
	query.PropertyId = StorageDeviceSeekPenaltyProperty;
	query.QueryType = PropertyStandardQuery;
	DEVICE_SEEK_PENALTY_DESCRIPTOR answer = {};
	DWORD bytes = 0;
	if (!DeviceIoControl(device, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof(query), &answer, sizeof(answer), &bytes, nullptr))
		return -1;
	if (bytes < sizeof(answer)) return -1;
	return answer.IncursSeekPenalty ? 0 : 1;
}

// 1 = SSD, 0 = spinning, -1 = cannot tell. Opening a volume for attributes
// needs no administrator rights; the physical-drive fallback is read-only.
int detect_disk(const std::string &data_dir) {
	const std::wstring dir = widen(data_dir);
	if (dir.empty()) return -1;
	wchar_t volume[MAX_PATH] = {};
	if (!GetVolumePathNameW(dir.c_str(), volume, MAX_PATH)) return -1;
	HANDLE handle = CreateFileW(volume, FILE_READ_ATTRIBUTES,
			FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
	if (handle == INVALID_HANDLE_VALUE) return -1;
	int result = seek_penalty(handle);
	if (result < 0) {
		VOLUME_DISK_EXTENTS extents = {};
		DWORD bytes = 0;
		if (DeviceIoControl(handle, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, nullptr, 0, &extents, sizeof(extents),
					&bytes, nullptr) &&
				extents.NumberOfDiskExtents > 0) {
			wchar_t path[64];
			swprintf(path, 64, L"\\\\.\\PhysicalDrive%lu", (unsigned long)extents.Extents[0].DiskNumber);
			HANDLE disk = CreateFileW(path, FILE_READ_ATTRIBUTES,
					FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
			if (disk != INVALID_HANDLE_VALUE) {
				result = seek_penalty(disk);
				CloseHandle(disk);
			}
		}
	}
	CloseHandle(handle);
	return result;
}

void read_cpu(Inputs &in) {
	const Clock::time_point start = Clock::now();
	SYSTEM_INFO info = {};
	GetNativeSystemInfo(&info);
	in.cores = (int)info.dwNumberOfProcessors;
	if (in.cores <= 0) in.cores = (int)std::thread::hardware_concurrency();
	DWORD mhz = 0;
	if (reg_dword(L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", L"~MHz", mhz)) in.mhz = (int)mhz;
	platform::log("profiler: cpu %.1f ms: %d logical cores @ %d MHz", milliseconds(start), in.cores, in.mhz);
}

void read_memory(Inputs &in) {
	const Clock::time_point start = Clock::now();
	MEMORYSTATUSEX status = {};
	status.dwLength = sizeof(status);
	if (GlobalMemoryStatusEx(&status)) {
		in.ram_mb = status.ullTotalPhys >> 20;
		in.free_ram_mb = status.ullAvailPhys >> 20;
	}
	platform::log("profiler: memory %.1f ms: %s total, %s free", milliseconds(start),
			ram_text(in.ram_mb).c_str(), ram_text(in.free_ram_mb).c_str());
}

void read_gpu(Inputs &in) {
	const Clock::time_point start = Clock::now();
	// IID_IDXGIFactory1, written out so no dxguid library is needed.
	static const GUID factory_id = { 0x770aae78, 0xf26f, 0x4dba, { 0xa8, 0x29, 0x25, 0x3c, 0x83, 0xd1, 0xb3, 0x87 } };
	IDXGIFactory1 *factory = nullptr;
	if (SUCCEEDED(CreateDXGIFactory1(factory_id, (void **)&factory)) && factory) {
		for (UINT i = 0;; i++) {
			IDXGIAdapter1 *adapter = nullptr;
			if (factory->EnumAdapters1(i, &adapter) != S_OK || !adapter) break;
			DXGI_ADAPTER_DESC1 desc = {};
			const HRESULT ok = adapter->GetDesc1(&desc);
			const bool basic = wcsstr(desc.Description, L"Microsoft Basic Render") != nullptr;
			if (SUCCEEDED(ok) && !basic && desc.DedicatedVideoMemory > 0) {
				in.gpu = narrow(desc.Description);
				in.gpu_mb = desc.DedicatedVideoMemory >> 20;
			}
			adapter->Release();
			if (!in.gpu.empty()) break;
		}
		factory->Release();
	}
	const std::string memory = in.gpu_mb ? " (" + ram_text(in.gpu_mb) + ")" : std::string();
	platform::log("profiler: gpu %.1f ms: %s%s", milliseconds(start), in.gpu.empty() ? "unknown" : in.gpu.c_str(),
			memory.c_str());
}

void read_os(Inputs &in) {
	const Clock::time_point start = Clock::now();
	const wchar_t *key = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";
	std::wstring product = reg_string(key, L"ProductName");
	std::wstring version = reg_string(key, L"DisplayVersion");
	const std::wstring build_text = reg_string(key, L"CurrentBuildNumber");
	const unsigned long build = wcstoul(build_text.c_str(), nullptr, 10);
	// Windows 11 keeps the Windows 10 product name; the build number decides.
	if (build >= 22000) {
		const size_t at = product.find(L"Windows 10");
		if (at != std::wstring::npos) product.replace(at, 10, L"Windows 11");
	}
	in.os = product.empty() ? "Windows" : narrow(product);
	if (!version.empty()) in.os += " " + narrow(version);
	if (build) in.os += " (build " + std::to_string(build) + ")";
	platform::log("profiler: os %.1f ms: %s", milliseconds(start), in.os.c_str());
}

void read_disk(Inputs &in, const std::string &data_dir) {
	struct Probe {
		std::atomic<int> value{ -1 };
		std::atomic<bool> done{ false };
	};
	auto probe = std::make_shared<Probe>();
	const Clock::time_point start = Clock::now();
	std::thread([probe, data_dir] {
		probe->value = detect_disk(data_dir);
		probe->done = true;
	}).detach();
	// A stuck storage driver must not hold up the first frame.
	const int budget_ms = 120;
	while (!probe->done && milliseconds(start) < budget_ms) std::this_thread::sleep_for(std::chrono::milliseconds(2));
	in.ssd = probe->done ? probe->value.load() : -1;
	platform::log("profiler: disk %.1f ms: %s", milliseconds(start),
			in.ssd == 1 ? "SSD" : in.ssd == 0 ? "spinning" : probe->done ? "unknown" : "unknown (check timed out)");
}

Inputs read_inputs(const std::string &data_dir) {
	Inputs in;
	read_cpu(in);
	read_memory(in);
	read_gpu(in);
	read_disk(in, data_dir);
	read_os(in);
	in.readable = in.cores > 0 && in.ram_mb > 0;
	return in;
}

#else // Linux and other desktop builds

int read_rotational(const std::string &data_dir) {
	// The sysfs link names the block device that holds the data folder.
	struct stat info = {};
	if (stat(data_dir.c_str(), &info) != 0) return -1;
	char link[64];
	snprintf(link, sizeof(link), "/sys/dev/block/%u:%u", major(info.st_dev), minor(info.st_dev));
	std::error_code error;
	std::filesystem::path path = std::filesystem::canonical(link, error);
	if (error) return -1;
	for (int i = 0; i < 4 && !path.empty(); i++) {
		const std::filesystem::path flag = path / "queue" / "rotational";
		if (std::filesystem::exists(flag, error)) {
			std::ifstream file(flag);
			int value = -1;
			if (file >> value) return value == 0 ? 1 : 0;
			return -1;
		}
		path = path.parent_path();
	}
	return -1;
}

Inputs read_inputs(const std::string &data_dir) {
	Inputs in;
	const Clock::time_point cpu_start = Clock::now();
	const long cores = sysconf(_SC_NPROCESSORS_ONLN);
	in.cores = cores > 0 ? (int)cores : (int)std::thread::hardware_concurrency();
	std::ifstream cpu("/proc/cpuinfo");
	std::string line;
	while (std::getline(cpu, line)) {
		const size_t at = line.find("cpu MHz");
		if (at == std::string::npos) continue;
		const size_t colon = line.find(':', at);
		if (colon != std::string::npos) in.mhz = (int)std::strtod(line.c_str() + colon + 1, nullptr);
		break;
	}
	platform::log("profiler: cpu %.1f ms: %d logical cores @ %d MHz", milliseconds(cpu_start), in.cores, in.mhz);

	const Clock::time_point ram_start = Clock::now();
	std::ifstream mem("/proc/meminfo");
	while (std::getline(mem, line)) {
		unsigned long long kb = 0;
		if (sscanf(line.c_str(), "MemTotal: %llu kB", &kb) == 1) in.ram_mb = kb / 1024;
		else if (sscanf(line.c_str(), "MemAvailable: %llu kB", &kb) == 1) in.free_ram_mb = kb / 1024;
	}
	platform::log("profiler: memory %.1f ms: %s total, %s free", milliseconds(ram_start),
			ram_text(in.ram_mb).c_str(), ram_text(in.free_ram_mb).c_str());

	const Clock::time_point gpu_start = Clock::now();
	platform::log("profiler: gpu %.1f ms: not read on this platform", milliseconds(gpu_start));

	const Clock::time_point disk_start = Clock::now();
	in.ssd = read_rotational(data_dir);
	platform::log("profiler: disk %.1f ms: %s", milliseconds(disk_start),
			in.ssd == 1 ? "SSD" : in.ssd == 0 ? "spinning" : "unknown");

	const Clock::time_point os_start = Clock::now();
	utsname name = {};
	if (uname(&name) == 0) in.os = std::string("Linux ") + name.release;
	platform::log("profiler: os %.1f ms: %s", milliseconds(os_start), in.os.c_str());

	in.readable = in.cores > 0 && in.ram_mb > 0;
	return in;
}

#endif

void load_overrides() {
	g_overrides = Overrides();
#if !defined(STREMIO_PS4)
	std::string text;
	if (!platform::read_file(platform::data_dir() + "performance.json", text)) return;
	const Json j = Json::parse(text);
	g_overrides.decode_threads = (int)j["decodeThreads"].as_int(-1);
	g_overrides.range_ahead_mb = (int)j["rangeAheadMb"].as_int(-1);
	g_overrides.art_cache_mb = (int)j["artCacheMb"].as_int(-1);
	g_overrides.probe_streams = (int)j["probeStreams"].as_int(-1);
	g_overrides.torrent_peers = (int)j["torrentPeers"].as_int(-1);
#endif
}

bool save_overrides() {
#if defined(STREMIO_PS4)
	return true;
#else
	Json j = Json::object();
	if (g_overrides.decode_threads >= 0) j.set("decodeThreads", g_overrides.decode_threads);
	if (g_overrides.range_ahead_mb >= 0) j.set("rangeAheadMb", g_overrides.range_ahead_mb);
	if (g_overrides.art_cache_mb >= 0) j.set("artCacheMb", g_overrides.art_cache_mb);
	if (g_overrides.probe_streams >= 0) j.set("probeStreams", g_overrides.probe_streams);
	if (g_overrides.torrent_peers >= 0) j.set("torrentPeers", g_overrides.torrent_peers);
	const std::string path = platform::data_dir() + "performance.json";
	const std::string temporary = path + ".tmp";
	if (platform::write_file(temporary, j.dump()) && platform::replace_file(temporary, path)) return true;
	platform::remove_file(temporary);
	return false;
#endif
}

void apply() {
	g_values = effective(g_profile, g_overrides);
}

} // namespace

void initialize() {
	const Clock::time_point start = Clock::now();
#if defined(STREMIO_PS4)
	g_profile = fixed_ps4();
	g_overrides = Overrides();
#elif defined(PRISM_SWITCH)
	g_profile = fixed_switch();
	load_overrides(); // the Settings choices still win over the profile
#else
	const Inputs in = read_inputs(platform::data_dir());
	g_profile = choose(in);
	load_overrides();
#endif
	apply();
	platform::log("profiler: %s", g_profile.summary.c_str());
	platform::log("profiler: %s", g_profile.reason.c_str());
	if (g_overrides.any()) platform::log("profiler: your Settings choices are kept over the profile");
	platform::log("profiler: total %.1f ms -> %s", milliseconds(start), g_profile.label);
}

const Profile &current() {
	return g_profile;
}

const Values &values() {
	return g_values;
}

const Overrides &overrides() {
	return g_overrides;
}

bool set_overrides(const Overrides &o) {
	g_overrides = o;
	apply();
	g_values = effective(g_profile, g_overrides); // clamps the stored values
	return save_overrides();
}

bool use_profile() {
	g_overrides = Overrides();
	apply();
	return save_overrides();
}

} // namespace system_profile
