#include "thex/simulation/simulation_service.hpp"

#include <cmath>
#include <cstdint>
#include <expected>
#include <iostream>
#include <numeric>
#include <string>
#include <vector>

#include "thex/core/protocol.hpp"
#include "thex/core/service_ids.hpp"
#include "thex/simulation/cache_simulator.hpp"

namespace thex::simulation {

namespace {

using core::protocol::Json;

constexpr std::uint64_t kMaxCacheKb = 65'536;
constexpr std::uint64_t kMaxWorkingSetKb = 1'048'576;

double round4(double value) {
    return std::round(value * 10000.0) / 10000.0;
}

// Arguments (all optional):
//   pattern         sequential | strided | random | matrix_row | matrix_column
//   accesses        number of accesses (not for matrix patterns)
//   element_bytes   size of one element, default 4
//   stride_bytes    for "strided"
//   working_set_kb  for "random"
//   rows, cols      for matrix patterns
//   cache           {"size_kb": 32, "line_bytes": 64, "associativity": 8}
std::expected<Json, std::string> simulate(const Json& args) {
    PatternSpec spec;

    const std::string pattern_name = args.value("pattern", std::string("sequential"));
    const auto pattern = parse_pattern(pattern_name);
    if (!pattern) {
        return std::unexpected("Unknown pattern '" + pattern_name +
                               "'. Use sequential, strided, random, matrix_row or matrix_column.");
    }
    spec.pattern = *pattern;
    spec.accesses = args.value("accesses", spec.accesses);
    spec.element_bytes = args.value("element_bytes", spec.element_bytes);
    spec.stride_bytes = args.value("stride_bytes", spec.stride_bytes);
    spec.rows = args.value("rows", spec.rows);
    spec.cols = args.value("cols", spec.cols);

    const std::uint64_t working_set_kb =
        args.value("working_set_kb", spec.working_set_bytes / 1024);
    if (working_set_kb == 0 || working_set_kb > kMaxWorkingSetKb) {
        return std::unexpected("working_set_kb must be between 1 and 1048576");
    }
    spec.working_set_bytes = working_set_kb * 1024;

    const Json cache_args = args.value("cache", Json::object());
    if (!cache_args.is_object()) {
        return std::unexpected("cache must be an object");
    }
    CacheConfig config;
    const std::uint64_t size_kb = cache_args.value("size_kb", config.size_bytes / 1024);
    if (size_kb == 0 || size_kb > kMaxCacheKb) {
        return std::unexpected("cache.size_kb must be between 1 and 65536");
    }
    config.size_bytes = size_kb * 1024;
    config.line_bytes = cache_args.value("line_bytes", config.line_bytes);
    config.associativity = cache_args.value("associativity", config.associativity);
    if (config.line_bytes > 4096 || config.associativity > 64) {
        return std::unexpected("cache.line_bytes must be at most 4096 and cache.associativity at most 64");
    }

    if (const auto error = validate_config(config)) {
        return std::unexpected(*error);
    }
    if (const auto error = validate_spec(spec)) {
        return std::unexpected(*error);
    }

    CacheSimulator cache(config);
    run_pattern(cache, spec);
    const CacheStats& stats = cache.stats();

    // Distance in bytes between two consecutive accesses (when it is constant).
    std::uint64_t stride = 0;
    switch (spec.pattern) {
        case Pattern::Sequential: stride = spec.element_bytes; break;
        case Pattern::Strided: stride = spec.stride_bytes; break;
        case Pattern::MatrixRow: stride = spec.element_bytes; break;
        case Pattern::MatrixColumn: stride = spec.cols * spec.element_bytes; break;
        case Pattern::Random: break;
    }

    Json notes = Json::array();
    const double hit_rate = stats.hit_rate();
    if (hit_rate >= 0.9) {
        notes.push_back("Good spatial locality: most accesses reuse a cache line that is already loaded.");
    }
    if (hit_rate < 0.5 && stride >= config.line_bytes) {
        notes.push_back("Every access lands on a different cache line, so spatial locality is lost.");
        if (stride % config.line_bytes == 0) {
            const std::uint64_t stride_lines = stride / config.line_bytes;
            const std::uint64_t sets = config.sets();
            const std::uint64_t sets_used = sets / std::gcd(stride_lines, sets);
            if (sets_used < sets) {
                notes.push_back("This stride maps all accesses onto only " +
                                std::to_string(sets_used) + " of " + std::to_string(sets) +
                                " cache sets, which causes conflict misses. Pad the row length "
                                "or iterate along contiguous memory (or use loop tiling).");
            }
        }
    }

    Json cache_json = Json::object();
    cache_json["size_kb"] = config.size_bytes / 1024;
    cache_json["line_bytes"] = config.line_bytes;
    cache_json["associativity"] = config.associativity;
    cache_json["sets"] = config.sets();

    Json result = Json::object();
    result["pattern"] = std::string(to_string(spec.pattern));
    result["cache"] = std::move(cache_json);
    result["accesses"] = stats.accesses;
    result["hits"] = stats.hits;
    result["misses"] = stats.misses;
    result["evictions"] = stats.evictions;
    result["hit_rate"] = round4(hit_rate);
    result["notes"] = std::move(notes);
    return result;
}

}  // namespace

SimulationService::SimulationService(ipc::Router& router)
    : Service(router, core::kSimulationId, "simulation") {}

SimulationService::~SimulationService() {
    stop();
}

void SimulationService::handle(const ipc::Message& message) {
    if (message.type != ipc::MessageType::Request) {
        return;
    }

    const auto respond = [&](std::vector<std::byte> payload) {
        if (auto sent = reply(message, std::move(payload)); !sent) {
            std::cerr << "[simulation] reply failed\n";
        }
    };

    const auto call = core::protocol::parse_tool_call(message.payload);
    if (!call) {
        respond(core::protocol::error_bytes("bad_request", "Payload must be {\"tool\": ..., \"args\": ...}"));
        return;
    }
    if (call->tool != "simulate_cache") {
        respond(core::protocol::error_bytes("unknown_tool", "Unknown tool: " + call->tool));
        return;
    }

    try {
        auto result = simulate(call->args);
        if (!result) {
            respond(core::protocol::error_bytes("bad_arguments", result.error()));
            return;
        }
        respond(core::protocol::ok_bytes(std::move(*result)));
    } catch (const Json::exception& e) {
        respond(core::protocol::error_bytes("bad_arguments", e.what()));
    }
}

}  // namespace thex::simulation
