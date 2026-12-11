#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace takt::guard {

struct Sample {
    std::uint32_t handles = 0;
    std::uint64_t private_bytes = 0;
    bool sampled = false;
};

struct GuardConfig {
    std::uint64_t max_private_bytes = 75ull * 1024 * 1024;
    std::uint32_t max_handles = 2500;
    std::uint64_t hard_ceiling_bytes = 90ull * 1024 * 1024;
    std::uint64_t quiet_ms = 3000;
    std::uint64_t warn_only_ms = 10ull * 60 * 1000;
};

struct GuardInput {
    Sample engine;
    Sample helper;
    std::uint64_t ms_since_last_press = 0;
    bool guard_restarted_recently = false;
    // Sticky for the whole process life: the guard started this process and its
    // first sample was already over the limit, so a restart cannot help.
    bool over_on_first_sample = false;
};

enum class Decision { Ok, Trip, WaitForQuiet, RestartNow, WarnOnly };

// Pure: no Win32 calls, no clock reads, no allocation beyond the return value.
Decision decide(const GuardInput& input, const GuardConfig& config) noexcept;

// The threshold test alone, so the wiring can latch the first sample without
// duplicating the limits.
bool over_limit(const GuardInput& input, const GuardConfig& config) noexcept;

// Overrides come from TAKT_GUARD_MAX_MB / TAKT_GUARD_MAX_HANDLES; invalid or
// zero values keep the default. Raising the memory limit raises the hard
// ceiling with it, so a live test cannot be defeated by the ceiling.
GuardConfig config_from_env();

std::expected<Sample, std::string> sample_self() noexcept;

// A Sample with sampled == false and no error means no gdbus.exe child exists.
// An error means the helper was found but could not be opened or read.
std::expected<Sample, std::string> sample_bus_helper() noexcept;

struct KeyHandleEntry {
    std::uint64_t handle = 0;
    std::string name;
};

struct KeyHandleReport {
    std::uint64_t total = 0;
    std::uint64_t examined = 0;
    bool budget_exhausted = false;
    std::vector<KeyHandleEntry> keys;
};

// Pure: groups the named keys by parent path and lists the last handles by value.
std::string format_key_report(const KeyHandleReport& report);

// Total Key handles of this process, then the names of as many as fit in the
// naming budget (newest handle first). Fail-soft.
std::expected<KeyHandleReport, std::string> registry_key_handles() noexcept;

std::string make_snapshot(const GuardInput& input, Decision decision);

std::expected<void, std::string> append_leak_log(const std::filesystem::path& path,
                                                 std::string_view text) noexcept;
std::filesystem::path default_leak_log_path();

std::expected<void, std::string> kill_bus_helpers() noexcept;
std::expected<void, std::string> spawn_restarted() noexcept;

} // namespace takt::guard
