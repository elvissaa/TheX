#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <nlohmann/json.hpp>

#include "thex/ipc/payload.hpp"

// Wire format between the gateway and the services (JSON in Message::payload):
//   request : {"tool": "<name>", "args": { ... }}
//   success : {"ok": true,  "result": { ... }}
//   failure : {"ok": false, "error": {"code": "<code>", "message": "<text>"}}
namespace thex::core::protocol {

using Json = nlohmann::json;

struct ToolCall {
    std::string tool;
    Json args = Json::object();
};

// Returns nullopt if the payload is not a valid tool call.
[[nodiscard]] inline std::optional<ToolCall>
parse_tool_call(const std::vector<std::byte>& payload) {
    Json request = Json::parse(ipc::to_string(payload), nullptr, false);
    if (request.is_discarded() || !request.is_object()) {
        return std::nullopt;
    }
    const auto tool = request.find("tool");
    if (tool == request.end() || !tool->is_string()) {
        return std::nullopt;
    }
    ToolCall call;
    call.tool = tool->get<std::string>();
    const auto args = request.find("args");
    if (args != request.end() && args->is_object()) {
        call.args = *args;
    }
    return call;
}

// Serializes to a single line. Invalid UTF-8 (for example in a process name
// read from /proc) is replaced instead of throwing.
[[nodiscard]] inline std::string dump(const Json& json) {
    return json.dump(-1, ' ', false, Json::error_handler_t::replace);
}

[[nodiscard]] inline Json ok_json(Json result) {
    Json response = Json::object();
    response["ok"] = true;
    response["result"] = std::move(result);
    return response;
}

[[nodiscard]] inline Json error_json(std::string_view code, std::string_view message) {
    Json error = Json::object();
    error["code"] = std::string(code);
    error["message"] = std::string(message);
    Json response = Json::object();
    response["ok"] = false;
    response["error"] = std::move(error);
    return response;
}

[[nodiscard]] inline std::vector<std::byte> ok_bytes(Json result) {
    return ipc::to_bytes(dump(ok_json(std::move(result))));
}

[[nodiscard]] inline std::vector<std::byte>
error_bytes(std::string_view code, std::string_view message) {
    return ipc::to_bytes(dump(error_json(code, message)));
}

}  // namespace thex::core::protocol
