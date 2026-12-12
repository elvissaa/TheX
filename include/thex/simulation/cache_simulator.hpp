#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace thex::simulation {

struct CacheConfig {
    std::uint64_t size_bytes{32 * 1024};
    std::uint64_t line_bytes{64};
    std::uint64_t associativity{8};

    [[nodiscard]] std::uint64_t sets() const noexcept {
        return size_bytes / (line_bytes * associativity);
    }
};

// Returns an error message if the configuration is invalid.
[[nodiscard]] std::optional<std::string> validate_config(const CacheConfig& config);

struct CacheStats {
    std::uint64_t accesses{};
    std::uint64_t hits{};
    std::uint64_t misses{};
    std::uint64_t evictions{};

    [[nodiscard]] double hit_rate() const noexcept {
        return accesses == 0 ? 0.0
                             : static_cast<double>(hits) / static_cast<double>(accesses);
    }
};

// Set-associative cache with LRU replacement. Tracks only tags, not data.
class CacheSimulator {
public:
    // Throws std::invalid_argument if the configuration is invalid.
    explicit CacheSimulator(const CacheConfig& config);

    // Simulates one memory access. Returns true on a hit.
    bool access(std::uint64_t address);

    [[nodiscard]] const CacheStats& stats() const noexcept { return stats_; }
    [[nodiscard]] const CacheConfig& config() const noexcept { return config_; }

private:
    struct Line {
        std::uint64_t tag{};
        std::uint64_t last_used{};
        bool valid{false};
    };

    CacheConfig config_;
    std::uint64_t sets_{0};
    std::vector<Line> lines_;  // sets_ * associativity entries, set after set
    std::uint64_t clock_{0};
    CacheStats stats_;
};

enum class Pattern : std::uint8_t {
    Sequential,    // address = i * element_bytes
    Strided,       // address = i * stride_bytes
    Random,        // uniform random inside working_set_bytes (fixed seed)
    MatrixRow,     // row-major matrix walked row by row (cache friendly)
    MatrixColumn   // row-major matrix walked column by column (cache hostile)
};

[[nodiscard]] std::optional<Pattern> parse_pattern(std::string_view name);
[[nodiscard]] std::string_view to_string(Pattern pattern) noexcept;

struct PatternSpec {
    Pattern pattern{Pattern::Sequential};
    std::uint64_t accesses{100'000};              // not used by matrix patterns
    std::uint64_t element_bytes{4};
    std::uint64_t stride_bytes{64};               // Strided only
    std::uint64_t working_set_bytes{1024 * 1024}; // Random only
    std::uint64_t rows{512};                      // matrix patterns only
    std::uint64_t cols{512};
};

// Returns an error message if the spec is invalid or too large.
[[nodiscard]] std::optional<std::string> validate_spec(const PatternSpec& spec);

// Feeds the whole pattern into the cache. The spec must be valid.
void run_pattern(CacheSimulator& cache, const PatternSpec& spec);

}  // namespace thex::simulation
