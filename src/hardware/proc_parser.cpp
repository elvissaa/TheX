#include "thex/hardware/proc_parser.hpp"

#include <algorithm>
#include <sstream>

namespace thex::hardware {

std::optional<MemoryInfo> parse_meminfo(std::string_view text) {
    std::istringstream stream{std::string(text)};
    MemoryInfo info;
    bool have_total = false;
    bool have_available = false;

    std::string line;
    while (std::getline(stream, line)) {
        std::istringstream fields(line);
        std::string key;
        std::uint64_t value = 0;
        if (!(fields >> key >> value)) {
            continue;
        }
        if (key == "MemTotal:") {
            info.total_kb = value;
            have_total = true;
        } else if (key == "MemFree:") {
            info.free_kb = value;
        } else if (key == "MemAvailable:") {
            info.available_kb = value;
            have_available = true;
        } else if (key == "Buffers:") {
            info.buffers_kb = value;
        } else if (key == "Cached:") {
            info.cached_kb = value;
        } else if (key == "SwapTotal:") {
            info.swap_total_kb = value;
        } else if (key == "SwapFree:") {
            info.swap_free_kb = value;
        }
    }

    if (!have_total || info.total_kb == 0) {
        return std::nullopt;
    }
    if (!have_available) {
        // Old kernels do not report MemAvailable.
        info.available_kb = info.free_kb + info.buffers_kb + info.cached_kb;
    }
    return info;
}

std::optional<CpuTimes> parse_cpu_times(std::string_view text) {
    std::istringstream stream{std::string(text)};
    std::string line;
    while (std::getline(stream, line)) {
        std::istringstream fields(line);
        std::string label;
        fields >> label;
        if (label != "cpu") {  // skips "cpu0", "cpu1", ... and other lines
            continue;
        }
        std::uint64_t v[8] = {};
        int count = 0;
        while (count < 8 && fields >> v[count]) {
            ++count;
        }
        if (count < 4) {
            return std::nullopt;
        }
        return CpuTimes{v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]};
    }
    return std::nullopt;
}

double cpu_usage_percent(const CpuTimes& before, const CpuTimes& after) noexcept {
    const std::uint64_t total_before = before.total();
    const std::uint64_t total_after = after.total();
    if (total_after <= total_before) {
        return 0.0;
    }
    const double total_delta = static_cast<double>(total_after - total_before);
    const double idle_delta =
        static_cast<double>(after.idle_all()) - static_cast<double>(before.idle_all());
    const double usage = 100.0 * (total_delta - idle_delta) / total_delta;
    return std::clamp(usage, 0.0, 100.0);
}

std::optional<LoadAverage> parse_loadavg(std::string_view text) {
    std::istringstream stream{std::string(text)};
    LoadAverage load;
    if (!(stream >> load.one >> load.five >> load.fifteen)) {
        return std::nullopt;
    }
    return load;
}

std::optional<ProcessMemory> parse_process_status(std::uint32_t pid, std::string_view text) {
    std::istringstream stream{std::string(text)};
    ProcessMemory process;
    process.pid = pid;
    bool have_rss = false;

    std::string line;
    while (std::getline(stream, line)) {
        std::istringstream fields(line);
        std::string key;
        fields >> key;
        if (key == "Name:") {
            fields >> std::ws;
            std::getline(fields, process.name);
        } else if (key == "VmRSS:") {
            if (fields >> process.rss_kb) {
                have_rss = true;
            }
        }
    }
    if (!have_rss) {
        return std::nullopt;
    }
    return process;
}

}  // namespace thex::hardware
