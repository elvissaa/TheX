#include <chrono>
#include <cstdint>
#include <sstream>
#include <string>

#include "check.hpp"
#include "thex/core/gateway.hpp"
#include "thex/hardware/hardware_monitor_service.hpp"
#include "thex/mcp/mcp_server.hpp"
#include "thex/simulation/simulation_service.hpp"

using namespace thex;
using Json = core::protocol::Json;

namespace {

Json request(int id, const std::string& method, Json params = Json::object()) {
    Json message = Json::object();
    message["jsonrpc"] = "2.0";
    message["id"] = id;
    message["method"] = method;
    message["params"] = std::move(params);
    return message;
}

// Sends one message through the server and parses the answer.
Json send_request(mcp::McpServer& server, const Json& message) {
    const auto line = server.handle_message(core::protocol::dump(message));
    CHECK(line.has_value());
    CHECK(line->find('\n') == std::string::npos);  // one message per line
    const Json parsed = Json::parse(*line, nullptr, false);
    CHECK(!parsed.is_discarded() && parsed.is_object());
    CHECK(parsed.at("jsonrpc").get<std::string>() == "2.0");
    return parsed;
}

Json call_tool(mcp::McpServer& server, int id, const std::string& name, Json arguments) {
    Json params = Json::object();
    params["name"] = name;
    params["arguments"] = std::move(arguments);
    return send_request(server, request(id, "tools/call", std::move(params)));
}

}  // namespace

int main() {
    ipc::Router router;
    hardware::HardwareMonitorService monitor(router);
    simulation::SimulationService simulation(router);
    core::Gateway gateway(router);
    CHECK(monitor.start().has_value());
    CHECK(simulation.start().has_value());
    CHECK(gateway.start().has_value());
    mcp::McpServer server(gateway, std::chrono::milliseconds(5000));

    // 1. initialize: echoes a supported version, falls back to the newest otherwise
    {
        Json params = Json::object();
        params["protocolVersion"] = "2025-06-18";
        const Json r = send_request(server, request(1, "initialize", params));
        CHECK(r.at("id").get<int>() == 1);
        CHECK(r.at("result").at("protocolVersion").get<std::string>() == "2025-06-18");
        CHECK(r.at("result").at("serverInfo").at("name").get<std::string>() == "thex");
        CHECK(r.at("result").at("capabilities").at("tools").is_object());

        params["protocolVersion"] = "1999-01-01";
        const Json fallback = send_request(server, request(2, "initialize", params));
        CHECK(fallback.at("result").at("protocolVersion").get<std::string>() == "2025-11-25");
    }

    // 2. Notifications are never answered
    {
        Json note = Json::object();
        note["jsonrpc"] = "2.0";
        note["method"] = "notifications/initialized";
        CHECK(!server.handle_message(core::protocol::dump(note)).has_value());
    }

    // 3. ping
    {
        const Json r = send_request(server, request(3, "ping"));
        CHECK(r.at("result").is_object());
    }

    // 4. tools/list advertises the three tools with object schemas
    {
        const Json r = send_request(server, request(4, "tools/list"));
        const Json& tools = r.at("result").at("tools");
        CHECK(tools.size() == 3);
        bool seen_status = false;
        bool seen_memory = false;
        bool seen_cache = false;
        for (std::size_t i = 0; i < tools.size(); ++i) {
            const Json& tool = tools.at(i);
            const std::string name = tool.at("name").get<std::string>();
            CHECK(!tool.at("description").get<std::string>().empty());
            CHECK(tool.at("inputSchema").at("type").get<std::string>() == "object");
            seen_status = seen_status || name == "get_device_status";
            seen_memory = seen_memory || name == "analyze_memory";
            seen_cache = seen_cache || name == "simulate_cache";
        }
        CHECK(seen_status && seen_memory && seen_cache);
    }

    // 5. tools/call returns real data both as text and as structuredContent
    {
        const Json r = call_tool(server, 5, "get_device_status", Json::object());
        const Json& result = r.at("result");
        CHECK(!result.at("isError").get<bool>());
        CHECK(result.at("content").at(0).at("type").get<std::string>() == "text");
        CHECK(result.at("structuredContent").at("memory").at("total_mb").get<std::uint64_t>() > 0);
        const Json from_text =
            Json::parse(result.at("content").at(0).at("text").get<std::string>(), nullptr, false);
        CHECK(from_text.is_object() && from_text.find("cpu") != from_text.end());
    }

    // 6. The cache tool shows the row/column difference through the whole stack
    {
        Json args = Json::object();
        args["pattern"] = "matrix_row";
        args["rows"] = 256;
        args["cols"] = 256;
        const Json row = call_tool(server, 6, "simulate_cache", args);
        args["pattern"] = "matrix_column";
        const Json column = call_tool(server, 7, "simulate_cache", args);
        const double row_rate = row.at("result").at("structuredContent").at("hit_rate").get<double>();
        const double column_rate = column.at("result").at("structuredContent").at("hit_rate").get<double>();
        CHECK(row_rate > 0.9);
        CHECK(column_rate < 0.1);
    }

    // 7. Tool failure -> a result with isError, not a protocol error
    {
        Json args = Json::object();
        args["pattern"] = "zigzag";
        const Json r = call_tool(server, 8, "simulate_cache", args);
        CHECK(r.find("error") == r.end());
        CHECK(r.at("result").at("isError").get<bool>());
        CHECK(r.at("result").at("content").at(0).at("text").get<std::string>().rfind("Error [bad_arguments]", 0) == 0);
    }

    // 8. Protocol errors
    {
        const Json unknown_tool = call_tool(server, 9, "no_such_tool", Json::object());
        CHECK(unknown_tool.at("error").at("code").get<int>() == -32602);

        const Json missing_name = send_request(server, request(10, "tools/call", Json::object()));
        CHECK(missing_name.at("error").at("code").get<int>() == -32602);

        const Json unknown_method = send_request(server, request(11, "resources/list"));
        CHECK(unknown_method.at("error").at("code").get<int>() == -32601);

        const auto garbage = server.handle_message("{not json");
        CHECK(garbage.has_value());
        const Json parsed = Json::parse(*garbage, nullptr, false);
        CHECK(parsed.at("error").at("code").get<int>() == -32700);
        CHECK(parsed.at("id").is_null());
    }

    // 9. run(): one output line per request, none for notifications, blank lines ignored
    {
        std::stringstream in;
        in << core::protocol::dump(request(20, "initialize")) << "\r\n";
        in << "\n";
        in << "{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n";
        in << core::protocol::dump(request(21, "tools/list")) << "\n";
        std::stringstream out;
        server.run(in, out);

        std::string line;
        int lines = 0;
        while (std::getline(out, line)) {
            const Json parsed = Json::parse(line, nullptr, false);
            CHECK(!parsed.is_discarded());
            ++lines;
        }
        CHECK(lines == 2);
    }

    router.shutdown();
    std::cout << "ALL TESTS PASSED\n";
    return 0;
}
