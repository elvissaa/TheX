#include "thex/hardware/hardware_monitor_service.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <optional>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "thex/core/protocol.hpp"
#include "thex/core/service_ids.hpp"
#include "thex/hardware/proc_parser.hpp"

namespace thex::hardware {

namespace {

using core::protocol::Json;

constexpr std::uint64_t kDefaultTopProcesses = 5;
constexpr std::uint64_t kMaxTopProcesses = 20;

std::optional<std::string> read_file(const std::filesystem::path& path) {
    std::ifstream file(path);
    if (!file) {
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

double round_to(double value, double scale) {
    return std::round(value * scale) / scale;
}

std::uint64_t kb_to_mb(std::uint64_t kb) {
    return kb / 1024;
}

Json memory_json(const MemoryInfo& memory) {
    Json json = Json::object();
    json["total_mb"] = kb_to_mb(memory.total_kb);
    json["available_mb"] = kb_to_mb(memory.available_kb);
    json["free_mb"] = kb_to_mb(memory.free_kb);
    json["cached_mb"] = kb_to_mb(memory.cached_kb);
    json["used_percent"] = round_to(memory.used_percent(), 10.0);
    return json;
}

Json swap_json(const MemoryInfo& memory) {
    Json json = Json::object();
    json["total_mb"] = kb_to_mb(memory.swap_total_kb);
    json["free_mb"] = kb_to_mb(memory.swap_free_kb);
    json["used_percent"] = round_to(memory.swap_used_percent(), 10.0);
    return json;
}

std::optional<Json> get_device_status() {
    const auto stat_before = read_file("/proc/stat");
    if (!stat_before) {
        return std::nullopt;
    }
    const auto cpu_before = parse_cpu_times(*stat_before);

    // CPU usage needs two samples; 200 ms is short but enough to be meaningful.
    std::this_thread::sleep_for(std::chrono::milliseconds(200));

    const auto stat_after = read_file("/proc/stat");
    const auto meminfo = read_file("/proc/meminfo");
    const auto loadavg = read_file("/proc/loadavg");
    if (!stat_after || !meminfo || !loadavg || !cpu_before) {
        return std::nullopt;
    }
    const auto cpu_after = parse_cpu_times(*stat_after);
    const auto memory = parse_meminfo(*meminfo);
    const auto load = parse_loadavg(*loadavg);
    if (!cpu_after || !memory || !load) {
        return std::nullopt;
    }

    Json cpu = Json::object();
    cpu["usage_percent"] = round_to(cpu_usage_percent(*cpu_before, *cpu_after), 10.0);
    cpu["logical_cores"] = std::thread::hardware_concurrency();

    Json load_json = Json::object();
    load_json["1m"] = load->one;
    load_json["5m"] = load->five;
    load_json["15m"] = load->fifteen;

    Json result = Json::object();
    result["cpu"] = std::move(cpu);
    result["load_average"] = std::move(load_json);
    result["memory"] = memory_json(*memory);
    result["swap"] = swap_json(*memory);
    return result;
}

std::vector<ProcessMemory> top_processes(std::size_t count) {
    std::vector<ProcessMemory> processes;
    try {
        for (const auto& entry : std::filesystem::directory_iterator("/proc")) {
            const std::string name = entry.path().filename().string();
            if (name.empty() ||
                !std::all_of(name.begin(), name.end(),
                             [](unsigned char c) { return std::isdigit(c) != 0; })) {
                continue;
            }
            std::uint32_t pid = 0;
            if (std::from_chars(name.data(), name.data() + name.size(), pid).ec != std::errc{}) {
                continue;
            }
            const auto text = read_file(entry.path() / "status");
            if (!text) {
                continue;  // the process may have exited meanwhile
            }
            if (auto info = parse_process_status(pid, *text)) {
                processes.push_back(std::move(*info));
            }
        }
    } catch (const std::filesystem::filesystem_error&) {
        // /proc changes while we read it; return what we have.
    }

    std::sort(processes.begin(), processes.end(),
              [](const ProcessMemory& a, const ProcessMemory& b) { return a.rss_kb > b.rss_kb; });
    if (processes.size() > count) {
        processes.erase(processes.begin() + static_cast<std::ptrdiff_t>(count), processes.end());
    }
    return processes;
}

std::string pressure_level(double used_percent) {
    if (used_percent >= 90.0) return "critical";
    if (used_percent >= 75.0) return "high";
    if (used_percent >= 50.0) return "moderate";
    return "low";
}

std::optional<Json> analyze_memory(const Json& args) {
    const auto meminfo = read_file("/proc/meminfo");
    if (!meminfo) {
        return std::nullopt;
    }
    const auto memory = parse_meminfo(*meminfo);
    if (!memory) {
        return std::nullopt;
    }

    std::uint64_t top = args.value("top", kDefaultTopProcesses);
    top = std::clamp<std::uint64_t>(top, 1, kMaxTopProcesses);

    const double used = memory->used_percent();
    Json findings = Json::array();
    if (used >= 90.0) {
        findings.push_back("Memory is almost exhausted; the kernel may start killing processes.");
    } else if (used >= 75.0) {
        findings.push_back("Memory usage is high.");
    }
    if (memory->swap_total_kb > 0 && memory->swap_used_percent() > 20.0 && used >= 75.0) {
        findings.push_back("Swap is in noticeable use while RAM is nearly full: the system is likely swapping, which makes everything slow.");
    }
    if (memory->swap_total_kb == 0) {
        findings.push_back("No swap is configured.");
    }

    Json processes = Json::array();
    for (const ProcessMemory& process : top_processes(static_cast<std::size_t>(top))) {
        Json item = Json::object();
        item["pid"] = process.pid;
        item["name"] = process.name;
        item["rss_mb"] = round_to(static_cast<double>(process.rss_kb) / 1024.0, 10.0);
        item["share_of_ram_percent"] = round_to(
            100.0 * static_cast<double>(process.rss_kb) / static_cast<double>(memory->total_kb),
            10.0);
        processes.push_back(std::move(item));
    }

    Json result = Json::object();
    result["memory"] = memory_json(*memory);
    result["swap"] = swap_json(*memory);
    result["pressure"] = pressure_level(used);
    result["findings"] = std::move(findings);
    result["top_processes"] = std::move(processes);
    return result;
}

}  // namespace

HardwareMonitorService::HardwareMonitorService(ipc::Router& router)
    : Service(router, core::kHardwareMonitorId, "hardware_monitor") {}

HardwareMonitorService::~HardwareMonitorService() {
    stop();
}

void HardwareMonitorService::handle(const ipc::Message& message) {
    if (message.type != ipc::MessageType::Request) {
        return;
    }

    const auto respond = [&](std::vector<std::byte> payload) {
        if (auto sent = reply(message, std::move(payload)); !sent) {
            std::cerr << "[hardware_monitor] reply failed\n";
        }
    };

    const auto call = core::protocol::parse_tool_call(message.payload);
    if (!call) {
        respond(core::protocol::error_bytes("bad_request", "Payload must be {\"tool\": ..., \"args\": ...}"));
        return;
    }

    std::optional<Json> result;
    if (call->tool == "get_device_status") {
        result = get_device_status();
    } else if (call->tool == "analyze_memory") {
        try {
            result = analyze_memory(call->args);
        } catch (const Json::exception& e) {
            respond(core::protocol::error_bytes("bad_arguments", e.what()));
            return;
        }
    } else {
        respond(core::protocol::error_bytes("unknown_tool", "Unknown tool: " + call->tool));
        return;
    }

    if (!result) {
        respond(core::protocol::error_bytes("read_failed", "Could not read /proc (is this Linux?)"));
        return;
    }
    respond(core::protocol::ok_bytes(std::move(*result)));
}

}  // namespace thex::hardware
