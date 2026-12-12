// thex_mcp: MCP server (stdio) in front of the TheX services.
// stdout carries ONLY JSON-RPC messages; all logging goes to stderr.
#include <iostream>

#include "thex/core/gateway.hpp"
#include "thex/hardware/hardware_monitor_service.hpp"
#include "thex/ipc/router.hpp"
#include "thex/mcp/mcp_server.hpp"
#include "thex/simulation/simulation_service.hpp"

int main() {
    using namespace thex;

    // Keep stdout free of anything else and avoid needless flushing between streams.
    std::ios::sync_with_stdio(false);

    ipc::Router router;
    hardware::HardwareMonitorService monitor(router);
    simulation::SimulationService simulation(router);
    core::Gateway gateway(router);

    for (core::Service* service :
         std::initializer_list<core::Service*>{&monitor, &simulation, &gateway}) {
        if (auto started = service->start(); !started) {
            std::cerr << "[thex_mcp] failed to start service '" << service->name() << "'\n";
            router.shutdown();
            return 1;
        }
    }
    std::cerr << "[thex_mcp] ready\n";

    mcp::McpServer server(gateway);
    server.run(std::cin, std::cout);  // returns on EOF (client closed stdin)

    std::cerr << "[thex_mcp] shutting down\n";
    router.shutdown();
    return 0;
}
