#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#include <tlhelp32.h>

#include "leak_guard.hpp"

#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <iomanip>
#include <limits>
#include <sstream>
#include <system_error>
#include <unordered_map>
#include <utility>

#include "win_env.hpp"

namespace takt::guard {
namespace {

constexpr std::uint64_t kMegabyte = 1024ull * 1024ull;
constexpr std::uintmax_t kLeakLogLimit = 256ull * 1024ull;
constexpr std::uint64_t kKeyNameBudgetMs = 2000;
constexpr std::size_t kTopKeyGroups = 15;
constexpr std::size_t kLastKeys = 20;

const char* decision_name(Decision decision) {
    switch (decision) {
        case Decision::Ok: return "ok";
        case Decision::Trip: return "trip";
        case Decision::WaitForQuiet: return "wait-for-quiet";
        case Decision::RestartNow: return "restart-now";
        case Decision::WarnOnly: return "warn-only";
    }
    return "unknown";
}

std::string megabytes(std::uint64_t bytes) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << (static_cast<double>(bytes) / static_cast<double>(kMegabyte));
    return out.str();
}

bool parse_positive(const char* raw, unsigned long long& value) {
    if (!raw || !*raw) return false;
    errno = 0;
    char* end = nullptr;
    const unsigned long long parsed = std::strtoull(raw, &end, 10);
    if (errno != 0 || end == raw || *end != '\0' || parsed == 0) return false;
    value = parsed;
    return true;
}

using NtQuerySystemInformationFn = LONG(NTAPI*)(ULONG, PVOID, ULONG, PULONG);
using NtQueryObjectFn = LONG(NTAPI*)(HANDLE, ULONG, PVOID, ULONG, PULONG);

constexpr ULONG kSystemExtendedHandleInformation = 0x40;
constexpr ULONG kObjectNameInformation = 1;
constexpr ULONG kObjectTypeInformation = 2;
constexpr LONG kStatusInfoLengthMismatch = static_cast<LONG>(0xC0000004);

struct SystemHandleEntry {
    PVOID Object;
    ULONG_PTR UniqueProcessId;
    ULONG_PTR HandleValue;
    ULONG GrantedAccess;
    USHORT CreatorBackTraceIndex;
    USHORT ObjectTypeIndex;
    ULONG HandleAttributes;
    ULONG Reserved;
};

struct SystemHandleInformationEx {
    ULONG_PTR NumberOfHandles;
    ULONG_PTR Reserved;
    SystemHandleEntry Handles[1];
};

struct UnicodeString {
    USHORT Length;
    USHORT MaximumLength;
    PWSTR Buffer;
};

template <typename Fn>
Fn ntdll_export(const char* name) {
    static const HMODULE module = GetModuleHandleW(L"ntdll.dll");
    if (!module) return nullptr;
    const FARPROC proc = GetProcAddress(module, name);
    Fn fn = nullptr;
    static_assert(sizeof(fn) == sizeof(proc));
    std::memcpy(&fn, &proc, sizeof(fn));
    return fn;
}

std::wstring handle_type_name(HANDLE handle, NtQueryObjectFn query) {
    std::array<wchar_t, 128> buffer{};
    ULONG needed = 0;
    if (query(handle, kObjectTypeInformation, buffer.data(), sizeof(buffer), &needed) < 0) return {};
    const auto* name = reinterpret_cast<const UnicodeString*>(buffer.data());
    if (!name->Buffer || name->Length == 0) return {};
    return std::wstring(name->Buffer, name->Length / sizeof(wchar_t));
}

std::wstring handle_object_name(HANDLE handle, NtQueryObjectFn query) {
    std::array<char, 8192> buffer{};
    ULONG needed = 0;
    if (query(handle, kObjectNameInformation, buffer.data(), static_cast<ULONG>(buffer.size()), &needed) < 0) return {};
    const auto* name = reinterpret_cast<const UnicodeString*>(buffer.data());
    if (!name->Buffer || name->Length == 0) return {};
    return std::wstring(name->Buffer, name->Length / sizeof(wchar_t));
}

std::string to_utf8(const std::wstring& text) {
    if (text.empty()) return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0,
                                           nullptr, nullptr);
    if (length <= 0) return {};
    std::string result(static_cast<std::size_t>(length), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length, nullptr,
                        nullptr);
    return result;
}

std::string parent_path(const std::string& name) {
    const auto slash = name.rfind('\\');
    if (slash == std::string::npos) return name;
    if (slash == 0) return "\\";
    return name.substr(0, slash);
}

std::filesystem::path module_path() {
    std::wstring buffer(MAX_PATH, L'\0');
    for (;;) {
        const DWORD length = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (length == 0) return {};
        if (length < buffer.size()) {
            buffer.resize(length);
            return std::filesystem::path(buffer);
        }
        buffer.resize(buffer.size() * 2);
    }
}

} // namespace

bool over_limit(const GuardInput& input, const GuardConfig& config) noexcept {
    const std::uint64_t combined = input.engine.private_bytes + input.helper.private_bytes;
    return combined > config.max_private_bytes || input.engine.handles > config.max_handles ||
           (input.helper.sampled && input.helper.handles > config.max_handles);
}

Decision decide(const GuardInput& input, const GuardConfig& config) noexcept {
    if (!over_limit(input, config)) return Decision::Ok;
    if (input.over_on_first_sample || input.guard_restarted_recently) return Decision::WarnOnly;
    const std::uint64_t combined = input.engine.private_bytes + input.helper.private_bytes;
    if (combined > config.hard_ceiling_bytes) return Decision::RestartNow;
    if (input.ms_since_last_press < config.quiet_ms) return Decision::WaitForQuiet;
    return Decision::Trip;
}

GuardConfig config_from_env() {
    GuardConfig config;
    unsigned long long value = 0;
    if (parse_positive(std::getenv("TAKT_GUARD_MAX_MB"), value) &&
        value <= std::numeric_limits<std::uint64_t>::max() / kMegabyte) {
        config.max_private_bytes = value * kMegabyte;
        config.hard_ceiling_bytes = std::max(config.hard_ceiling_bytes, config.max_private_bytes);
    }
    if (parse_positive(std::getenv("TAKT_GUARD_MAX_HANDLES"), value) &&
        value <= std::numeric_limits<std::uint32_t>::max()) {
        config.max_handles = static_cast<std::uint32_t>(value);
    }
    return config;
}

std::expected<Sample, std::string> sample_self() noexcept {
    DWORD handles = 0;
    if (!GetProcessHandleCount(GetCurrentProcess(), &handles))
        return std::unexpected("leak guard: GetProcessHandleCount failed");
    PROCESS_MEMORY_COUNTERS_EX counters{};
    if (!GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                              sizeof(counters))) {
        return std::unexpected("leak guard: GetProcessMemoryInfo failed");
    }
    return Sample{handles, static_cast<std::uint64_t>(counters.PrivateUsage), true};
}

std::expected<Sample, std::string> sample_bus_helper() noexcept {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return std::unexpected("leak guard: process snapshot failed");
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    DWORD pid = 0;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (entry.th32ParentProcessID == GetCurrentProcessId() && _wcsicmp(entry.szExeFile, L"gdbus.exe") == 0) {
                pid = entry.th32ProcessID;
                break;
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    if (pid == 0) return Sample{};

    const HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process) return std::unexpected("leak guard: could not open the Bus helper");
    DWORD handles = 0;
    PROCESS_MEMORY_COUNTERS_EX counters{};
    const bool read = GetProcessHandleCount(process, &handles) &&
                      GetProcessMemoryInfo(process, reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&counters),
                                           sizeof(counters));
    CloseHandle(process);
    if (!read) return std::unexpected("leak guard: could not read the Bus helper");
    return Sample{handles, static_cast<std::uint64_t>(counters.PrivateUsage), true};
}

std::string format_key_report(const KeyHandleReport& report) {
    std::ostringstream out;
    out << "keys: total=" << report.total << " examined=" << report.examined << " named=" << report.keys.size()
        << " budget=" << (report.budget_exhausted ? "exhausted" : "ok") << '\n';

    std::unordered_map<std::string, std::uint64_t> counts;
    for (const auto& key : report.keys) ++counts[parent_path(key.name)];
    std::vector<std::pair<std::string, std::uint64_t>> groups(counts.begin(), counts.end());
    std::sort(groups.begin(), groups.end(), [](const auto& a, const auto& b) {
        if (a.second != b.second) return a.second > b.second;
        return a.first < b.first;
    });
    if (groups.size() > kTopKeyGroups) groups.resize(kTopKeyGroups);
    out << "key groups (top " << groups.size() << " of " << counts.size() << " parents)\n";
    for (const auto& [name, count] : groups) out << "  " << count << ' ' << name << '\n';

    std::vector<const KeyHandleEntry*> recent;
    recent.reserve(report.keys.size());
    for (const auto& key : report.keys) recent.push_back(&key);
    const std::size_t last = std::min(kLastKeys, recent.size());
    std::partial_sort(recent.begin(), recent.begin() + static_cast<std::ptrdiff_t>(last), recent.end(),
                      [](const KeyHandleEntry* a, const KeyHandleEntry* b) { return a->handle > b->handle; });
    out << "last " << last << " keys by handle\n";
    for (std::size_t i = last; i-- > 0;) {
        out << "  0x" << std::hex << recent[i]->handle << std::dec << ' ' << recent[i]->name << '\n';
    }
    return out.str();
}

std::expected<KeyHandleReport, std::string> registry_key_handles() noexcept {
    const auto query_system = ntdll_export<NtQuerySystemInformationFn>("NtQuerySystemInformation");
    const auto query_object = ntdll_export<NtQueryObjectFn>("NtQueryObject");
    if (!query_system || !query_object) return std::unexpected("leak guard: ntdll exports unavailable");

    std::vector<char> buffer(1u << 20);
    ULONG needed = 0;
    LONG status = 0;
    for (int attempt = 0; attempt < 8; ++attempt) {
        status = query_system(kSystemExtendedHandleInformation, buffer.data(),
                              static_cast<ULONG>(buffer.size()), &needed);
        if (status != kStatusInfoLengthMismatch) break;
        buffer.resize(static_cast<std::size_t>(needed) + 64u * 1024u);
    }
    if (status < 0) return std::unexpected("leak guard: NtQuerySystemInformation failed");

    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(kKeyNameBudgetMs);
    const auto* info = reinterpret_cast<const SystemHandleInformationEx*>(buffer.data());
    const auto self = static_cast<ULONG_PTR>(GetCurrentProcessId());

    // One NtQueryObject per object type, then the type index decides the rest.
    std::vector<std::int8_t> type_is_key(64, -1);
    std::vector<const SystemHandleEntry*> keys;
    KeyHandleReport report;
    for (ULONG_PTR i = 0; i < info->NumberOfHandles; ++i) {
        const SystemHandleEntry& entry = info->Handles[i];
        if (entry.UniqueProcessId != self) continue;
        if (std::chrono::steady_clock::now() > deadline) {
            report.budget_exhausted = true;
            break;
        }
        const auto type = static_cast<std::size_t>(entry.ObjectTypeIndex);
        if (type >= type_is_key.size()) type_is_key.resize(type + 1, -1);
        if (type_is_key[type] < 0) {
            type_is_key[type] =
                handle_type_name(reinterpret_cast<HANDLE>(entry.HandleValue), query_object) == L"Key" ? 1 : 0;
        }
        if (type_is_key[type] == 1) keys.push_back(&entry);
    }
    report.total = keys.size();

    // Newest first: a leak lives there and the last 20 are named before the budget ends.
    std::sort(keys.begin(), keys.end(),
              [](const SystemHandleEntry* a, const SystemHandleEntry* b) { return a->HandleValue > b->HandleValue; });
    for (const SystemHandleEntry* entry : keys) {
        if (std::chrono::steady_clock::now() > deadline) {
            report.budget_exhausted = true;
            break;
        }
        ++report.examined;
        std::string name = to_utf8(handle_object_name(reinterpret_cast<HANDLE>(entry->HandleValue), query_object));
        if (!name.empty()) report.keys.push_back({static_cast<std::uint64_t>(entry->HandleValue), std::move(name)});
    }
    return report;
}

std::string make_snapshot(const GuardInput& input, Decision decision) {
    const std::uint64_t combined = input.engine.private_bytes + input.helper.private_bytes;
    char stamp[32]{};
    const std::time_t now = std::time(nullptr);
    std::tm local{};
    localtime_s(&local, &now);
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H:%M:%S", &local);

    std::ostringstream out;
    out << "leak guard snapshot " << stamp << '\n';
    out << "decision=" << decision_name(decision) << " quiet_ms=" << input.ms_since_last_press
        << " restarted_recently=" << (input.guard_restarted_recently ? 1 : 0)
        << " over_on_first_sample=" << (input.over_on_first_sample ? 1 : 0) << '\n';
    out << "engine handles=" << input.engine.handles << " private=" << megabytes(input.engine.private_bytes) << "MB\n";
    out << "helper handles=" << input.helper.handles << " private=" << megabytes(input.helper.private_bytes) << "MB"
        << (input.helper.sampled ? "" : " (unsampled)") << '\n';
    out << "combined private=" << megabytes(combined) << "MB\n";
    const auto keys = registry_key_handles();
    if (!keys) {
        out << "keys: unavailable (" << keys.error() << ")\n";
    } else {
        out << format_key_report(*keys);
    }
    return out.str();
}

std::expected<void, std::string> append_leak_log(const std::filesystem::path& path, std::string_view text) noexcept {
    if (path.empty()) return std::unexpected("leak guard: leak log path unavailable");
    std::error_code ec;
    std::filesystem::create_directories(path.parent_path(), ec);
    if (ec) return std::unexpected("leak guard: could not create " + path.parent_path().string());

    const auto existing_size = std::filesystem::exists(path, ec) ? std::filesystem::file_size(path, ec) : 0;
    if (ec) return std::unexpected("leak guard: could not inspect the leak log");
    if (existing_size + text.size() > kLeakLogLimit) {
        const std::size_t keep = text.size() < kLeakLogLimit ? kLeakLogLimit - text.size() : 0;
        std::string tail;
        if (keep > 0) {
            std::ifstream in(path, std::ios::binary);
            if (!in) return std::unexpected("leak guard: could not read the leak log");
            const std::uintmax_t from = existing_size > keep ? existing_size - keep : 0;
            in.seekg(static_cast<std::streamoff>(from));
            tail.resize(static_cast<std::size_t>(existing_size - from));
            in.read(tail.data(), static_cast<std::streamsize>(tail.size()));
            tail.resize(static_cast<std::size_t>(in.gcount()));
            const auto newline = tail.find('\n');
            if (newline != std::string::npos) tail.erase(0, newline + 1);
        }
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        if (!out) return std::unexpected("leak guard: could not rewrite the leak log");
        out.write(tail.data(), static_cast<std::streamsize>(tail.size()));
        if (!out) return std::unexpected("leak guard: could not rewrite the leak log");
    }

    std::ofstream out(path, std::ios::binary | std::ios::app);
    if (!out) return std::unexpected("leak guard: could not append to the leak log");
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) return std::unexpected("leak guard: could not append to the leak log");
    return {};
}

std::filesystem::path default_leak_log_path() {
    const auto dir = win::local_app_data_dir();
    return dir ? *dir / "takt-leak.log" : std::filesystem::path{};
}

std::expected<void, std::string> kill_bus_helpers() noexcept {
    const HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return std::unexpected("leak guard: process snapshot failed");
    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    const DWORD self = GetCurrentProcessId();
    std::vector<DWORD> pids;
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (entry.th32ParentProcessID == self && _wcsicmp(entry.szExeFile, L"gdbus.exe") == 0)
                pids.push_back(entry.th32ProcessID);
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    for (const DWORD pid : pids) {
        const HANDLE process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE, FALSE, pid);
        if (!process) continue;
        TerminateProcess(process, 0);
        WaitForSingleObject(process, 2000);
        CloseHandle(process);
    }
    return {};
}

std::expected<void, std::string> spawn_restarted() noexcept {
    const std::filesystem::path exe = module_path();
    if (exe.empty()) return std::unexpected("leak guard: could not determine the executable path");
    std::wstring command = L"\"" + exe.wstring() + L"\" --guard-restarted";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION info{};
    if (!CreateProcessW(exe.c_str(), command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &info)) {
        return std::unexpected("leak guard: could not start the replacement process");
    }
    CloseHandle(info.hThread);
    CloseHandle(info.hProcess);
    return {};
}

} // namespace takt::guard
