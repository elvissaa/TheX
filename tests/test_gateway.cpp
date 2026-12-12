#include <cstdint>
#include <thread>
#include <vector>

#include "check.hpp"
#include "thex/core/gateway.hpp"
#include "thex/hardware/hardware_monitor_service.hpp"
#include "thex/simulation/simulation_service.hpp"

using namespace thex;
using Json = core::protocol::Json;

int main() {
    ipc::Router router;
    hardware::HardwareMonitorService monitor(router);
    simulation::SimulationService simulation(router);
    core::Gateway gateway(router);
    CHECK(monitor.start().has_value());
    CHECK(simulation.start().has_value());
    CHECK(gateway.start().has_value());

    // 1. get_device_status returns real data
    {
        const Json r = gateway.call_tool("get_device_status");
        CHECK(r.at("ok").get<bool>());
        const Json& result = r.at("result");
        CHECK(result.at("memory").at("total_mb").get<std::uint64_t>() > 0);
        const double cpu = result.at("cpu").at("usage_percent").get<double>();
        CHECK(cpu >= 0.0 && cpu <= 100.0);
        CHECK(result.at("cpu").at("logical_cores").get<std::uint64_t>() >= 1);
    }

    // 2. analyze_memory with top=3
    {
        Json args = Json::object();
        args["top"] = 3;
        const Json r = gateway.call_tool("analyze_memory", args);
        CHECK(r.at("ok").get<bool>());
        const Json& processes = r.at("result").at("top_processes");
        CHECK(processes.size() >= 1 && processes.size() <= 3);
        CHECK(!r.at("result").at("pressure").get<std::string>().empty());
    }

    // 3. simulate_cache: sequential reads
    {
        Json args = Json::object();
        args["pattern"] = "sequential";
        args["accesses"] = 1600;
        const Json r = gateway.call_tool("simulate_cache", args);
        CHECK(r.at("ok").get<bool>());
        CHECK(r.at("result").at("hits").get<std::uint64_t>() == 1500);
        CHECK(r.at("result").at("misses").get<std::uint64_t>() == 100);
    }

    // 4. simulate_cache: column walk is much worse than row walk, and the note explains why
    {
        Json args = Json::object();
        args["pattern"] = "matrix_row";
        const Json row = gateway.call_tool("simulate_cache", args);
        args["pattern"] = "matrix_column";
        const Json column = gateway.call_tool("simulate_cache", args);
        CHECK(row.at("ok").get<bool>() && column.at("ok").get<bool>());
        CHECK(row.at("result").at("hit_rate").get<double>() >= 0.93);
        CHECK(column.at("result").at("hit_rate").get<double>() < 0.01);
        CHECK(column.at("result").at("notes").size() >= 2);
    }

    // 5. Unknown tool
    {
        const Json r = gateway.call_tool("make_coffee");
        CHECK(!r.at("ok").get<bool>());
        CHECK(r.at("error").at("code").get<std::string>() == "unknown_tool");
    }

    // 6. Bad arguments are reported, not crashed on
    {
        Json args = Json::object();
        args["pattern"] = "nope";
        Json r = gateway.call_tool("simulate_cache", args);
        CHECK(!r.at("ok").get<bool>());
        CHECK(r.at("error").at("code").get<std::string>() == "bad_arguments");

        args = Json::object();
        args["accesses"] = "many";  // wrong type
        r = gateway.call_tool("simulate_cache", args);
        CHECK(!r.at("ok").get<bool>());
        CHECK(r.at("error").at("code").get<std::string>() == "bad_arguments");
    }

    // 7. Many threads calling at the same time (this is what ThreadSanitizer is for)
    {
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([&gateway] {
                Json args = Json::object();
                args["pattern"] = "sequential";
                args["accesses"] = 160;
                for (int i = 0; i < 50; ++i) {
                    const Json r = gateway.call_tool("simulate_cache", args);
                    CHECK(r.at("ok").get<bool>());
                    CHECK(r.at("result").at("hits").get<std::uint64_t>() == 150);
                }
            });
        }
        for (auto& thread : threads) thread.join();
    }

    // 8. A service that is not running is reported
    {
        simulation.stop();
        const Json r = gateway.call_tool("simulate_cache");
        CHECK(!r.at("ok").get<bool>());
        CHECK(r.at("error").at("code").get<std::string>() == "service_unavailable");
    }

    // 9. Timeout: a service that never answers
    {
        class SilentService final : public core::Service {
        public:
            explicit SilentService(ipc::Router& router) : Service(router, 99, "silent") {}
            ~SilentService() override { stop(); }
        protected:
            void handle(const ipc::Message&) override {}
        };
        SilentService silent(router);
        CHECK(silent.start().has_value());
        auto r = gateway.call(99, ipc::to_bytes("{}"), std::chrono::milliseconds(100));
        CHECK(!r.has_value() && r.error() == core::GatewayError::Timeout);
    }

    std::cout << "ALL TESTS PASSED\n";
    return 0;
}
