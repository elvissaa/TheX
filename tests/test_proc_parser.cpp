#include <string>

#include "check.hpp"
#include "thex/hardware/proc_parser.hpp"

using namespace thex::hardware;

int main() {
    // 1. /proc/meminfo
    {
        const std::string text =
            "MemTotal:       16000000 kB\n"
            "MemFree:         2000000 kB\n"
            "MemAvailable:    8000000 kB\n"
            "Buffers:          500000 kB\n"
            "Cached:          4000000 kB\n"
            "SwapTotal:       2000000 kB\n"
            "SwapFree:        1500000 kB\n";
        const auto info = parse_meminfo(text);
        CHECK(info.has_value());
        CHECK(info->total_kb == 16000000);
        CHECK(info->available_kb == 8000000);
        CHECK(info->swap_total_kb == 2000000);
        CHECK_NEAR(info->used_percent(), 50.0, 0.001);
        CHECK_NEAR(info->swap_used_percent(), 25.0, 0.001);
    }

    // 2. MemAvailable missing: fall back to free + buffers + cached
    {
        const std::string text =
            "MemTotal:   1000 kB\n"
            "MemFree:     100 kB\n"
            "Buffers:     100 kB\n"
            "Cached:      300 kB\n";
        const auto info = parse_meminfo(text);
        CHECK(info.has_value());
        CHECK(info->available_kb == 500);
        CHECK_NEAR(info->used_percent(), 50.0, 0.001);
    }

    // 3. Garbage input
    CHECK(!parse_meminfo("hello\n").has_value());
    CHECK(!parse_meminfo("").has_value());

    // 4. CPU usage between two samples: 100 of 200 ticks were busy
    {
        const auto before = parse_cpu_times("cpu  100 0 100 800 0 0 0 0\ncpu0 1 2 3 4\n");
        const auto after = parse_cpu_times("cpu  150 0 150 900 0 0 0 0\ncpu0 5 6 7 8\n");
        CHECK(before.has_value() && after.has_value());
        CHECK_NEAR(cpu_usage_percent(*before, *after), 50.0, 0.001);
        CHECK_NEAR(cpu_usage_percent(*before, *before), 0.0, 0.001);
    }

    // 5. Per-core lines and unrelated lines are not the aggregate line
    CHECK(!parse_cpu_times("cpu0 1 2 3 4\n").has_value());
    CHECK(!parse_cpu_times("intr 5\n").has_value());

    // 6. /proc/loadavg
    {
        const auto load = parse_loadavg("0.52 0.58 0.59 1/466 12345\n");
        CHECK(load.has_value());
        CHECK_NEAR(load->one, 0.52, 0.0001);
        CHECK_NEAR(load->five, 0.58, 0.0001);
        CHECK_NEAR(load->fifteen, 0.59, 0.0001);
        CHECK(!parse_loadavg("nonsense").has_value());
    }

    // 7. /proc/<pid>/status
    {
        const auto process =
            parse_process_status(42, "Name:\tmy proc\nUmask:\t0022\nVmRSS:\t   2048 kB\n");
        CHECK(process.has_value());
        CHECK(process->pid == 42);
        CHECK(process->name == "my proc");
        CHECK(process->rss_kb == 2048);
        // Kernel threads have no VmRSS
        CHECK(!parse_process_status(2, "Name:\tkthreadd\n").has_value());
    }

    std::cout << "ALL TESTS PASSED\n";
    return 0;
}
