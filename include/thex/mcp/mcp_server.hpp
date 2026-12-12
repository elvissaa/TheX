#pragma once

#include <chrono>
#include <iosfwd>
#include <optional>
#include <string>
#include <string_view>

#include "thex/core/gateway.hpp"

namespace thex::mcp {

// Minimal MCP server (stdio transport, classic "initialize" handshake).
// Wire format: one JSON-RPC 2.0 message per line.
//
// Supported methods: initialize, ping, tools/list, tools/call.
// Notifications (messages without "id") are accepted and never answered.
class McpServer {
public:
    explicit McpServer(core::Gateway& gateway,
                       std::chrono::milliseconds tool_timeout = std::chrono::milliseconds(5000));

    // Handles one message. Returns the response line (without the trailing
    // newline) or nullopt when nothing must be sent.
    [[nodiscard]] std::optional<std::string> handle_message(std::string_view line);

    // Reads lines from `in` until EOF and writes responses to `out`.
    // Nothing but JSON-RPC messages may ever be written to `out`.
    void run(std::istream& in, std::ostream& out);

private:
    core::Gateway& gateway_;
    std::chrono::milliseconds tool_timeout_;
};

}  // namespace thex::mcp
