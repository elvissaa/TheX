#include "thex/simulation/cache_simulator.hpp"

#include <random>
#include <stdexcept>

namespace thex::simulation {

namespace {

constexpr std::uint64_t kMaxAccesses = 10'000'000;
constexpr std::uint64_t kMaxMatrixSide = 100'000;

}  // namespace

std::optional<std::string> validate_config(const CacheConfig& config) {
    if (config.size_bytes == 0 || config.line_bytes == 0 || config.associativity == 0) {
        return "cache size, line size and associativity must be greater than zero";
    }
    if (config.size_bytes % (config.line_bytes * config.associativity) != 0) {
        return "cache size must be a multiple of line_bytes * associativity";
    }
    return std::nullopt;
}

CacheSimulator::CacheSimulator(const CacheConfig& config) : config_(config) {
    if (const auto error = validate_config(config)) {
        throw std::invalid_argument(*error);
    }
    sets_ = config_.sets();
    lines_.resize(sets_ * config_.associativity);
}

bool CacheSimulator::access(std::uint64_t address) {
    ++stats_.accesses;
    ++clock_;

    const std::uint64_t line_address = address / config_.line_bytes;
    const std::uint64_t set = line_address % sets_;
    const std::uint64_t tag = line_address / sets_;
    Line* ways = &lines_[set * config_.associativity];

    for (std::uint64_t way = 0; way < config_.associativity; ++way) {
        Line& line = ways[way];
        if (line.valid && line.tag == tag) {
            line.last_used = clock_;
            ++stats_.hits;
            return true;
        }
    }

    ++stats_.misses;

    // Victim: the first free way, otherwise the least recently used one.
    Line* victim = nullptr;
    for (std::uint64_t way = 0; way < config_.associativity; ++way) {
        Line& line = ways[way];
        if (!line.valid) {
            victim = &line;
            break;
        }
        if (victim == nullptr || line.last_used < victim->last_used) {
            victim = &line;
        }
    }
    if (victim->valid) {
        ++stats_.evictions;
    }
    victim->valid = true;
    victim->tag = tag;
    victim->last_used = clock_;
    return false;
}

std::optional<Pattern> parse_pattern(std::string_view name) {
    if (name == "sequential") return Pattern::Sequential;
    if (name == "strided") return Pattern::Strided;
    if (name == "random") return Pattern::Random;
    if (name == "matrix_row") return Pattern::MatrixRow;
    if (name == "matrix_column") return Pattern::MatrixColumn;
    return std::nullopt;
}

std::string_view to_string(Pattern pattern) noexcept {
    switch (pattern) {
        case Pattern::Sequential: return "sequential";
        case Pattern::Strided: return "strided";
        case Pattern::Random: return "random";
        case Pattern::MatrixRow: return "matrix_row";
        case Pattern::MatrixColumn: return "matrix_column";
    }
    return "unknown";
}

std::optional<std::string> validate_spec(const PatternSpec& spec) {
    if (spec.element_bytes == 0 || spec.element_bytes > 4096) {
        return "element_bytes must be between 1 and 4096";
    }
    switch (spec.pattern) {
        case Pattern::Sequential:
        case Pattern::Strided:
        case Pattern::Random:
            if (spec.accesses == 0 || spec.accesses > kMaxAccesses) {
                return "accesses must be between 1 and 10000000";
            }
            break;
        case Pattern::MatrixRow:
        case Pattern::MatrixColumn:
            if (spec.rows == 0 || spec.cols == 0 || spec.rows > kMaxMatrixSide ||
                spec.cols > kMaxMatrixSide || spec.rows * spec.cols > kMaxAccesses) {
                return "rows and cols must be positive and rows * cols must not exceed 10000000";
            }
            break;
    }
    if (spec.pattern == Pattern::Strided &&
        (spec.stride_bytes == 0 || spec.stride_bytes > (1ULL << 30))) {
        return "stride_bytes must be between 1 and 1073741824";
    }
    if (spec.pattern == Pattern::Random && spec.working_set_bytes < spec.element_bytes) {
        return "working set must be at least one element";
    }
    return std::nullopt;
}

void run_pattern(CacheSimulator& cache, const PatternSpec& spec) {
    switch (spec.pattern) {
        case Pattern::Sequential:
            for (std::uint64_t i = 0; i < spec.accesses; ++i) {
                cache.access(i * spec.element_bytes);
            }
            break;
        case Pattern::Strided:
            for (std::uint64_t i = 0; i < spec.accesses; ++i) {
                cache.access(i * spec.stride_bytes);
            }
            break;
        case Pattern::Random: {
            std::mt19937_64 rng(42);
            std::uniform_int_distribution<std::uint64_t> distribution(
                0, spec.working_set_bytes / spec.element_bytes - 1);
            for (std::uint64_t i = 0; i < spec.accesses; ++i) {
                cache.access(distribution(rng) * spec.element_bytes);
            }
            break;
        }
        case Pattern::MatrixRow:
            for (std::uint64_t r = 0; r < spec.rows; ++r) {
                for (std::uint64_t c = 0; c < spec.cols; ++c) {
                    cache.access((r * spec.cols + c) * spec.element_bytes);
                }
            }
            break;
        case Pattern::MatrixColumn:
            for (std::uint64_t c = 0; c < spec.cols; ++c) {
                for (std::uint64_t r = 0; r < spec.rows; ++r) {
                    cache.access((r * spec.cols + c) * spec.element_bytes);
                }
            }
            break;
    }
}

}  // namespace thex::simulation
