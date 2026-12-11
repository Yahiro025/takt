#include "leak_guard.hpp"

#include <windows.h>

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>

namespace {

constexpr std::uint64_t kMb = 1024ull * 1024ull;
int failures = 0;

void expect(bool condition, const char* what) {
    if (!condition) {
        std::fprintf(stderr, "FAIL: %s\n", what);
        ++failures;
    }
}

takt::guard::Sample sample(std::uint32_t handles, std::uint64_t mb, bool sampled = true) {
    return takt::guard::Sample{handles, mb * kMb, sampled};
}

takt::guard::GuardInput input(takt::guard::Sample engine, takt::guard::Sample helper, std::uint64_t quiet_ms,
                              bool restarted = false, bool over_on_first_sample = false) {
    takt::guard::GuardInput value;
    value.engine = engine;
    value.helper = helper;
    value.ms_since_last_press = quiet_ms;
    value.guard_restarted_recently = restarted;
    value.over_on_first_sample = over_on_first_sample;
    return value;
}

void clear_env() {
    _putenv_s("TAKT_GUARD_MAX_MB", "");
    _putenv_s("TAKT_GUARD_MAX_HANDLES", "");
}

void test_defaults() {
    const takt::guard::GuardConfig config;
    expect(config.max_private_bytes == 75 * kMb, "default max private is 75 MB");
    expect(config.max_handles == 2500, "default max handles is 2500");
    expect(config.hard_ceiling_bytes == 90 * kMb, "default hard ceiling is 90 MB");
    expect(config.quiet_ms == 3000, "default quiet wait is 3000 ms");
    expect(config.warn_only_ms == 10 * 60 * 1000, "default warn-only window is 10 minutes");
}

void test_memory_edges() {
    using takt::guard::Decision;
    const takt::guard::GuardConfig config;
    const auto healthy = sample(1100, 0);

    expect(takt::guard::decide(input(sample(1100, 50), sample(1100, 25), 10000), config) == Decision::Ok,
           "combined exactly 75 MB is ok");
    expect(takt::guard::decide(input(sample(1100, 50), sample(1100, 25) /* +1 byte below */, 10000), config) ==
               Decision::Ok,
           "combined just under 75 MB is ok");
    auto over = input(sample(1100, 50), sample(1100, 25), 10000);
    over.helper.private_bytes += 1;
    expect(takt::guard::decide(over, config) == Decision::Trip, "combined just over 75 MB trips");
    expect(takt::guard::decide(input(healthy, healthy, 10000), config) == Decision::Ok, "healthy samples are ok");
}

void test_handle_edges() {
    using takt::guard::Decision;
    const takt::guard::GuardConfig config;
    const auto memory = sample(1100, 10);

    expect(takt::guard::decide(input(sample(2500, 10), memory, 10000), config) == Decision::Ok,
           "engine at exactly 2500 handles is ok");
    expect(takt::guard::decide(input(sample(2501, 10), memory, 10000), config) == Decision::Trip,
           "engine just over 2500 handles trips");
    expect(takt::guard::decide(input(memory, sample(2500, 10), 10000), config) == Decision::Ok,
           "helper at exactly 2500 handles is ok");
    expect(takt::guard::decide(input(memory, sample(2501, 10), 10000), config) == Decision::Trip,
           "helper just over 2500 handles trips");
    expect(takt::guard::decide(input(memory, sample(99999, 1, false), 10000), config) == Decision::Ok,
           "unsampled helper handles are ignored");
    expect(takt::guard::decide(input(sample(1100, 76), sample(0, 0, false), 10000), config) == Decision::Trip,
           "unsampled helper still counts the engine alone");
}

void test_quiet_and_ceiling() {
    using takt::guard::Decision;
    const takt::guard::GuardConfig config;
    const auto over_memory = [](std::uint64_t mb) { return sample(1100, mb); };

    expect(takt::guard::decide(input(over_memory(76), sample(1100, 0), 0), config) == Decision::WaitForQuiet,
           "over the limit while typing waits for quiet");
    expect(takt::guard::decide(input(over_memory(76), sample(1100, 0), 2999), config) == Decision::WaitForQuiet,
           "just under the quiet wait waits");
    expect(takt::guard::decide(input(over_memory(76), sample(1100, 0), 3000), config) == Decision::Trip,
           "quiet wait reached trips");
    expect(takt::guard::decide(input(over_memory(50), sample(1100, 40), 0), config) == Decision::WaitForQuiet,
           "combined exactly 90 MB waits for quiet");
    expect(takt::guard::decide(input(over_memory(50), sample(1100, 40), 10000), config) == Decision::Trip,
           "combined exactly 90 MB trips once quiet");
    auto hard = input(over_memory(50), sample(1100, 40), 0);
    hard.helper.private_bytes += 1;
    expect(takt::guard::decide(hard, config) == Decision::RestartNow, "combined just over 90 MB restarts at once");
    expect(takt::guard::decide(input(over_memory(95), sample(1100, 0), 0), config) == Decision::RestartNow,
           "hard ceiling restarts during typing");
}

void test_loop_guard() {
    using takt::guard::Decision;
    const takt::guard::GuardConfig config;

    expect(takt::guard::decide(input(sample(1100, 50), sample(1100, 10), 60000, true), config) == Decision::Ok,
           "recently restarted and healthy is ok");
    expect(takt::guard::decide(input(sample(1100, 76), sample(1100, 0), 60000, true), config) == Decision::WarnOnly,
           "recently restarted suppresses a trip");
    expect(takt::guard::decide(input(sample(2600, 10), sample(1100, 0), 60000, true), config) == Decision::WarnOnly,
           "recently restarted suppresses a handle trip");
    expect(takt::guard::decide(input(sample(1100, 95), sample(1100, 0), 0, true), config) == Decision::WarnOnly,
           "recently restarted suppresses the hard ceiling");
    expect(takt::guard::decide(input(sample(1100, 76), sample(1100, 0), 60000, false), config) == Decision::Trip,
           "loop guard expires after 10 minutes");
}

void test_env_overrides() {
    clear_env();
    auto config = takt::guard::config_from_env();
    expect(config.max_private_bytes == 75 * kMb && config.max_handles == 2500, "cleared env keeps defaults");

    _putenv_s("TAKT_GUARD_MAX_MB", "120");
    config = takt::guard::config_from_env();
    expect(config.max_private_bytes == 120 * kMb, "TAKT_GUARD_MAX_MB raises the memory limit");
    expect(config.hard_ceiling_bytes == 120 * kMb, "memory override raises the hard ceiling with it");

    _putenv_s("TAKT_GUARD_MAX_MB", "50");
    config = takt::guard::config_from_env();
    expect(config.max_private_bytes == 50 * kMb, "TAKT_GUARD_MAX_MB lowers the memory limit");
    expect(config.hard_ceiling_bytes == 90 * kMb, "lower memory override keeps the 90 MB ceiling");

    _putenv_s("TAKT_GUARD_MAX_MB", "0");
    expect(takt::guard::config_from_env().max_private_bytes == 75 * kMb, "zero MB is ignored");
    _putenv_s("TAKT_GUARD_MAX_MB", "12x");
    expect(takt::guard::config_from_env().max_private_bytes == 75 * kMb, "garbage MB is ignored");
    _putenv_s("TAKT_GUARD_MAX_MB", "-5");
    expect(takt::guard::config_from_env().max_private_bytes == 75 * kMb, "negative MB is ignored");

    _putenv_s("TAKT_GUARD_MAX_HANDLES", "1500");
    expect(takt::guard::config_from_env().max_handles == 1500, "TAKT_GUARD_MAX_HANDLES is parsed");
    _putenv_s("TAKT_GUARD_MAX_HANDLES", "many");
    expect(takt::guard::config_from_env().max_handles == 2500, "garbage handles are ignored");
    clear_env();
}

void test_leak_log_trimming() {
    const std::filesystem::path path = std::filesystem::temp_directory_path() / "takt-leak-guard-test.log";
    std::error_code ec;
    std::filesystem::remove(path, ec);
    std::string filler(300 * 1024, 'a');
    filler += '\n';
    {
        std::ofstream out(path, std::ios::binary | std::ios::trunc);
        out.write(filler.data(), static_cast<std::streamsize>(filler.size()));
    }
    const std::string text = "snapshot-tail\n";
    const auto result = takt::guard::append_leak_log(path, text);
    expect(result.has_value(), "append_leak_log succeeds");
    const auto size = std::filesystem::file_size(path, ec);
    expect(!ec && size <= 256 * 1024, "leak log is trimmed at 256 KB");
    std::ifstream in(path, std::ios::binary);
    const std::string content((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    expect(content.size() >= text.size() && content.compare(content.size() - text.size(), text.size(), text) == 0,
           "leak log keeps the newest snapshot");
    std::filesystem::remove(path, ec);
}

void test_startup_overflow() {
    using takt::guard::Decision;
    const takt::guard::GuardConfig config;

    expect(takt::guard::decide(input(sample(1100, 76), sample(1100, 0), 60000, false, true), config) ==
               Decision::WarnOnly,
           "over the limit on the first sample stays warn-only after 10 minutes");
    expect(takt::guard::decide(input(sample(1100, 95), sample(1100, 0), 0, false, true), config) == Decision::WarnOnly,
           "over the hard ceiling on the first sample never restarts");
    expect(takt::guard::decide(input(sample(2600, 10), sample(1100, 0), 60000, false, true), config) ==
               Decision::WarnOnly,
           "a handle overflow on the first sample never restarts");
    expect(takt::guard::decide(input(sample(1100, 76), sample(1100, 0), 0, false, true), config) == Decision::WarnOnly,
           "over the limit on the first sample warns during typing too");
    expect(takt::guard::decide(input(sample(1100, 50), sample(1100, 25), 0, false, true), config) == Decision::Ok,
           "a healthy first sample stays ok");
    expect(takt::guard::decide(input(sample(1100, 76), sample(1100, 0), 60000, false, false), config) == Decision::Trip,
           "a healthy restart keeps the normal trip after 10 minutes");
    expect(takt::guard::decide(input(sample(1100, 95), sample(1100, 0), 0, false, false), config) ==
               Decision::RestartNow,
           "a healthy restart still honours the hard ceiling after 10 minutes");
    expect(takt::guard::decide(input(sample(2600, 10), sample(1100, 0), 60000, false, false), config) == Decision::Trip,
           "a healthy restart keeps the normal handle trip after 10 minutes");
}

void test_key_report_format() {
    takt::guard::KeyHandleReport report;
    for (std::uint64_t handle = 1; handle <= 25; ++handle) {
        report.keys.push_back({handle, "\\REGISTRY\\MACHINE\\SOFTWARE\\CLASSES\\CLSID\\K" + std::to_string(handle)});
    }
    for (std::uint64_t handle = 26; handle <= 28; ++handle) {
        report.keys.push_back({handle, "\\REGISTRY\\MACHINE\\SOFTWARE\\CLASSES\\FILE\\K" + std::to_string(handle)});
    }
    for (std::uint64_t handle = 29; handle <= 30; ++handle) {
        report.keys.push_back({handle, "\\REGISTRY\\USER\\S-1-5-21\\SOFTWARE\\K" + std::to_string(handle)});
    }
    report.keys.push_back({31, "NoSeparator"});
    report.total = 40;
    report.examined = 31;

    const std::string text = takt::guard::format_key_report(report);
    expect(text.find("keys: total=40 examined=31 named=31 budget=ok") != std::string::npos,
           "the report states the total, examined and named counts");
    expect(text.find("  25 \\REGISTRY\\MACHINE\\SOFTWARE\\CLASSES\\CLSID\n") != std::string::npos,
           "keys are grouped by parent path");
    expect(text.find("  3 \\REGISTRY\\MACHINE\\SOFTWARE\\CLASSES\\FILE\n") != std::string::npos,
           "the second group is counted");
    expect(text.find("NoSeparator") != std::string::npos, "a name without a separator is its own group");

    const auto clsid = text.find("25 \\REGISTRY\\MACHINE\\SOFTWARE\\CLASSES\\CLSID");
    const auto file = text.find("3 \\REGISTRY\\MACHINE\\SOFTWARE\\CLASSES\\FILE");
    expect(clsid != std::string::npos && file != std::string::npos && clsid < file, "the biggest group comes first");

    const std::size_t tail = text.find("last 20 keys by handle");
    expect(tail != std::string::npos, "the report lists the last 20 keys");
    if (tail != std::string::npos) {
        const std::string section = text.substr(tail);
        expect(section.find("  0xc \\REGISTRY\\MACHINE\\SOFTWARE\\CLASSES\\CLSID\\K12\n") != std::string::npos,
               "the last-20 list starts at the 20th highest handle");
        expect(section.find("  0x1f NoSeparator\n") != std::string::npos, "the last-20 list ends at the highest handle");
        expect(section.find("  0xb ") == std::string::npos, "handle 11 is outside the last 20");
    }

    takt::guard::KeyHandleReport empty;
    empty.budget_exhausted = true;
    const std::string empty_text = takt::guard::format_key_report(empty);
    expect(empty_text.find("keys: total=0 examined=0 named=0 budget=exhausted") != std::string::npos,
           "an exhausted empty report is still formatted");
    expect(empty_text.find("last 0 keys by handle") != std::string::npos, "an empty report lists no keys");

    const auto live = takt::guard::registry_key_handles();
    expect(live.has_value(), "key enumeration is fail-soft");
    if (live) expect(live->keys.size() <= live->total, "named keys never exceed the total");

    HKEY opened[3]{};
    const wchar_t* paths[3] = {L"Software", L"Software\\Microsoft", L"Software\\Microsoft\\Windows"};
    for (int i = 0; i < 3; ++i)
        expect(RegOpenKeyExW(HKEY_CURRENT_USER, paths[i], 0, KEY_READ, &opened[i]) == ERROR_SUCCESS,
               "the test can open registry keys");
    const auto with_keys = takt::guard::registry_key_handles();
    expect(with_keys.has_value() && with_keys->total >= 3, "the enumeration counts the opened key handles");
    if (with_keys) {
        const std::string report = takt::guard::format_key_report(*with_keys);
        expect(report.find("\\REGISTRY\\USER\\") != std::string::npos, "the enumeration names registry key paths");
        expect(report.find("  1 \\REGISTRY\\USER\\") != std::string::npos, "the enumeration groups the named keys");
    }
    for (auto& key : opened)
        if (key) RegCloseKey(key);
}

} // namespace

int main() {
    test_defaults();
    test_memory_edges();
    test_handle_edges();
    test_quiet_and_ceiling();
    test_loop_guard();
    test_startup_overflow();
    test_key_report_format();
    test_env_overrides();
    test_leak_log_trimming();
    if (failures != 0) {
        std::fprintf(stderr, "%d leak guard test(s) failed\n", failures);
        return 1;
    }
    std::printf("leak guard tests passed\n");
    return 0;
}
