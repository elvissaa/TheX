#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

// Pure parsers for Linux /proc files. They take text, not paths, so they can
// be tested with fixed samples.
namespace thex::hardware {

struct MemoryInfo {
    std::uint64_t total_kb{};
    std::uint64_t free_kb{};
    std::uint64_t available_kb{};
    std::uint64_t buffers_kb{};
    std::uint64_t cached_kb{};
    std::uint64_t swap_total_kb{};
    std::uint64_t swap_free_kb{};

    [[nodiscard]] double used_percent() const noexcept {
        if (total_kb == 0) {
            return 0.0;
        }
        const std::uint64_t used = total_kb > available_kb ? total_kb - available_kb : 0;
        return 100.0 * static_cast<double>(used) / static_cast<double>(total_kb);
    }

    [[nodiscard]] double swap_used_percent() const noexcept {
        if (swap_total_kb == 0) {
            return 0.0;
        }
        const std::uint64_t used =
            swap_total_kb > swap_free_kb ? swap_total_kb - swap_free_kb : 0;
        return 100.0 * static_cast<double>(used) / static_cast<double>(swap_total_kb);
    }
};

struct CpuTimes {
    std::uint64_t user{};
    std::uint64_t nice{};
    std::uint64_t system{};
    std::uint64_t idle{};
    std::uint64_t iowait{};
    std::uint64_t irq{};
    std::uint64_t softirq{};
    std::uint64_t steal{};

    [[nodiscard]] std::uint64_t total() const noexcept {
        return user + nice + system + idle + iowait + irq + softirq + steal;
    }
    [[nodiscard]] std::uint64_t idle_all() const noexcept { return idle + iowait; }
};

struct LoadAverage {
    double one{};
    double five{};
    double fifteen{};
};

struct ProcessMemory {
    std::uint32_t pid{};
    std::string name;
    std::uint64_t rss_kb{};
};

// Content of /proc/meminfo.
[[nodiscard]] std::optional<MemoryInfo> parse_meminfo(std::string_view text);

// First "cpu" line of /proc/stat (the aggregate over all cores).
[[nodiscard]] std::optional<CpuTimes> parse_cpu_times(std::string_view text);

// CPU usage in percent between two samples, 0..100.
[[nodiscard]] double cpu_usage_percent(const CpuTimes& before, const CpuTimes& after) noexcept;

// Content of /proc/loadavg.
[[nodiscard]] std::optional<LoadAverage> parse_loadavg(std::string_view text);

// Content of /proc/<pid>/status. nullopt for kernel threads (no VmRSS).
[[nodiscard]] std::optional<ProcessMemory> parse_process_status(std::uint32_t pid,
                                                                std::string_view text);

}  // namespace thex::hardware
