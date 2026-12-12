#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <future>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "thex/core/protocol.hpp"
#include "thex/core/service.hpp"

namespace thex::core {

enum class GatewayError : std::uint8_t {
    InvalidRequest,
    UnknownService,
    Busy,
    Timeout,
    Shutdown
};

// Entry point for outside callers (for example the MCP server).
// Turns a blocking call into a Request message and waits for the matching
// Response (matched by correlation_id).
class Gateway final : public Service {
public:
    explicit Gateway(ipc::Router& router);
    ~Gateway() override;

    // Sends a raw request payload to a service and waits for the response.
    [[nodiscard]] std::expected<std::vector<std::byte>, GatewayError>
    call(ipc::ServiceId target,
         std::vector<std::byte> payload,
         std::chrono::milliseconds timeout = std::chrono::milliseconds(2000));

    // Calls a tool by name. Always returns a JSON object:
    // {"ok": true, "result": ...} or {"ok": false, "error": {...}}.
    [[nodiscard]] protocol::Json
    call_tool(const std::string& tool,
              const protocol::Json& args = protocol::Json::object(),
              std::chrono::milliseconds timeout = std::chrono::milliseconds(2000));

protected:
    void handle(const ipc::Message& message) override;

private:
    std::mutex pending_mutex_;
    std::unordered_map<ipc::MessageId, std::promise<std::vector<std::byte>>> pending_;
};

}  // namespace thex::core
