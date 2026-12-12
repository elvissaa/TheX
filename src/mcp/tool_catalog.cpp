#include "thex/mcp/tool_catalog.hpp"

#include <utility>

namespace thex::mcp {

namespace {

using core::protocol::Json;

Json integer_property(const std::string& description) {
    Json property = Json::object();
    property["type"] = "integer";
    property["description"] = description;
    return property;
}

Json schema_with(Json properties) {
    Json schema = Json::object();
    schema["type"] = "object";
    schema["properties"] = std::move(properties);
    schema["additionalProperties"] = false;
    return schema;
}

std::vector<ToolInfo> build_catalog() {
    std::vector<ToolInfo> tools;

    tools.push_back({"get_device_status",
                     "Returns the real state of this machine: CPU model, logical cores, "
                     "current CPU usage in percent, load average, uptime, memory and swap. "
                     "Linux only (reads /proc).",
                     schema_with(Json::object())});

    Json memory_properties = Json::object();
    memory_properties["top"] =
        integer_property("How many processes with the largest resident memory to list (1-20, default 5).");
    tools.push_back({"analyze_memory",
                     "Analyzes RAM and swap usage. Returns memory figures, a pressure level, "
                     "findings (what looks wrong) and the top processes by resident memory.",
                     schema_with(std::move(memory_properties))});

    Json pattern = Json::object();
    pattern["type"] = "string";
    Json pattern_values = Json::array();
    for (const char* name : {"sequential", "strided", "random", "matrix_row", "matrix_column"}) {
        pattern_values.push_back(name);
    }
    pattern["enum"] = std::move(pattern_values);
    pattern["description"] =
        "Memory access pattern. matrix_row walks a matrix row by row (cache friendly), "
        "matrix_column walks it column by column (cache hostile). Default: sequential.";

    Json cache_properties = Json::object();
    cache_properties["size_kb"] = integer_property("Cache size in KiB (default 32).");
    cache_properties["line_bytes"] = integer_property("Cache line size in bytes (default 64).");
    cache_properties["associativity"] = integer_property("Ways per set (default 8).");
    Json cache = Json::object();
    cache["type"] = "object";
    cache["description"] =
        "Cache geometry. size_kb must be a multiple of line_bytes * associativity / 1024.";
    cache["properties"] = std::move(cache_properties);
    cache["additionalProperties"] = false;

    Json simulate_properties = Json::object();
    simulate_properties["pattern"] = std::move(pattern);
    simulate_properties["accesses"] =
        integer_property("Number of accesses for sequential/strided/random (1-10000000, default 100000).");
    simulate_properties["element_bytes"] = integer_property("Size of one element in bytes (default 4).");
    simulate_properties["stride_bytes"] = integer_property("Distance between accesses for the strided pattern (default 64).");
    simulate_properties["working_set_kb"] = integer_property("Memory range for the random pattern in KiB (default 1024).");
    simulate_properties["rows"] = integer_property("Matrix rows for matrix patterns (default 512).");
    simulate_properties["cols"] = integer_property("Matrix columns for matrix patterns (default 512).");
    simulate_properties["cache"] = std::move(cache);
    tools.push_back({"simulate_cache",
                     "Simulates a set-associative CPU cache with LRU replacement for a chosen "
                     "memory access pattern and returns hits, misses, hit rate and an explanation "
                     "of why the pattern is fast or slow.",
                     schema_with(std::move(simulate_properties))});

    return tools;
}

}  // namespace

const std::vector<ToolInfo>& tool_catalog() {
    static const std::vector<ToolInfo> catalog = build_catalog();
    return catalog;
}

}  // namespace thex::mcp
