#include "check.hpp"
#include "thex/simulation/cache_simulator.hpp"

using namespace thex::simulation;

namespace {

CacheStats run(const PatternSpec& spec, const CacheConfig& config = CacheConfig{}) {
    CHECK(!validate_spec(spec).has_value());
    CacheSimulator cache(config);
    run_pattern(cache, spec);
    return cache.stats();
}

}  // namespace

int main() {
    // 1. Config validation
    {
        CacheConfig bad;
        bad.size_bytes = 1000;  // not a multiple of 64 * 8
        CHECK(validate_config(bad).has_value());
        CHECK(!validate_config(CacheConfig{}).has_value());
        CacheConfig zero;
        zero.associativity = 0;
        CHECK(validate_config(zero).has_value());
    }

    // 2. Direct-mapped cache with 4 sets: hit, then a conflict eviction
    {
        CacheSimulator cache(CacheConfig{256, 64, 1});
        CHECK(!cache.access(0));    // cold miss
        CHECK(cache.access(8));     // same line: hit
        CHECK(!cache.access(256));  // maps to set 0 again: evicts line 0
        CHECK(!cache.access(0));    // was evicted: miss
        CHECK(cache.stats().accesses == 4);
        CHECK(cache.stats().hits == 1);
        CHECK(cache.stats().misses == 3);
        CHECK(cache.stats().evictions == 2);
    }

    // 3. LRU: 2-way, one set. Line B is the least recently used and gets evicted.
    {
        CacheSimulator cache(CacheConfig{128, 64, 2});
        CHECK(!cache.access(0));    // A miss
        CHECK(!cache.access(64));   // B miss
        CHECK(cache.access(0));     // A hit (A is now most recent)
        CHECK(!cache.access(128));  // C miss, evicts B
        CHECK(cache.access(0));     // A still cached
        CHECK(!cache.access(64));   // B was evicted
    }

    // 4. Sequential 4-byte reads, 64-byte lines: 1 miss per 16 accesses = 93.75% hits
    {
        PatternSpec spec;
        spec.pattern = Pattern::Sequential;
        spec.accesses = 1600;
        const CacheStats stats = run(spec);
        CHECK(stats.misses == 100);
        CHECK(stats.hits == 1500);
        CHECK_NEAR(stats.hit_rate(), 0.9375, 1e-9);
    }

    // 5. Stride of one full line: every access is a new line
    {
        PatternSpec spec;
        spec.pattern = Pattern::Strided;
        spec.stride_bytes = 64;
        spec.accesses = 1000;
        const CacheStats stats = run(spec);
        CHECK(stats.hits == 0);
        CHECK(stats.misses == 1000);
    }

    // 6. Matrix walk: rows are fast, columns are terrible (512x512 ints = 1 MiB)
    {
        PatternSpec row;
        row.pattern = Pattern::MatrixRow;
        PatternSpec column = row;
        column.pattern = Pattern::MatrixColumn;
        const CacheStats by_row = run(row);
        const CacheStats by_column = run(column);
        CHECK(by_row.accesses == 512 * 512);
        CHECK(by_row.hit_rate() >= 0.93);
        // Row length is 2048 bytes = 32 lines, so all accesses of a column fall
        // into 2 of the 64 sets and evict each other.
        CHECK(by_column.hit_rate() < 0.01);
    }

    // 7. Random access inside a working set that fits the cache: almost all hits
    {
        PatternSpec spec;
        spec.pattern = Pattern::Random;
        spec.working_set_bytes = 4096;
        spec.accesses = 100000;
        CHECK(run(spec).hit_rate() > 0.99);
    }

    // 8. Spec validation and pattern names
    {
        PatternSpec spec;
        spec.pattern = Pattern::Strided;
        spec.stride_bytes = 0;
        CHECK(validate_spec(spec).has_value());

        PatternSpec huge;
        huge.accesses = 1'000'000'000;
        CHECK(validate_spec(huge).has_value());

        CHECK(parse_pattern("matrix_column") == Pattern::MatrixColumn);
        CHECK(!parse_pattern("nope").has_value());
        CHECK(to_string(Pattern::Random) == "random");
    }

    std::cout << "ALL TESTS PASSED\n";
    return 0;
}
