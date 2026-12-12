#include "thex/mcp/mcp_server.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <utility>

#include "thex/mcp/tool_catalog.hpp"

namespace thex::mcp {

namespace {

using core::protocol::Json;

constexpr int kParseError = -32700;
constexpr int kInvalidRequest = -32600;
constexpr int kMethodNotFound = -32601;
constexpr int kInvalidParams = -32602;

// Newest first. The server answers with the client's version when it is in
// this list, otherwise with the newest one it supports.
constexpr std::array<std::string_view, 4> kSupportedVersions = {
    "2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};

Json make_response(const Json& id, Json result) {
    Json response = Json::object();
    response["jsonrpc"] = "2.0";
    response["id"] = id;
    response["result"] = std::move(result);
    return response;
}

Json make_error(const Json& id, int code, const std::string& message) {
    Json error = Json::object();
    error["code"] = code;
    error["message"] = message;
    Json response = Json::object();
    response["jsonrpc"] = "2.0";
    response["id"] = id;
    response["error"] = std::move(error);
    return response;
}

Json handle_initialize(const Json& params) {
    std::string version(kSupportedVersions.front());
    if (params.is_object()) {
        const auto requested = params.find("protocolVersion");
        if (requested != params.end() && requested->is_string()) {
            const auto wanted = requested->get<std::string>();
            if (std::find(kSupportedVersions.begin(), kSupportedVersions.end(), wanted) !=
                kSupportedVersions.end()) {
                version = wanted;
            }
        }
    }

    Json tools_capability = Json::object();
    tools_capability["listChanged"] = false;
    Json capabilities = Json::object();
    capabilities["tools"] = std::move(tools_capability);

    Json server_info = Json::object();
    server_info["name"] = "thex";
    server_info["version"] = "0.1.0";

    Json result = Json::object();
    result["protocolVersion"] = version;
    result["capabilities"] = std::move(capabilities);
    result["serverInfo"] = std::move(server_info);
    return result;
}

Json handle_tools_list() {
    Json tools = Json::array();
    for (const ToolInfo& tool : tool_catalog()) {
        Json entry = Json::object();
        entry["name"] = tool.name;
        entry["description"] = tool.description;
        entry["inputSchema"] = tool.input_schema;
        tools.push_back(std::move(entry));
    }
    Json result = Json::object();
    result["tools"] = std::move(tools);
    return result;
}

Json text_result(const std::string& text, bool is_error) {
    Json block = Json::object();
    block["type"] = "text";
    block["text"] = text;
    Json content = Json::array();
    content.push_back(std::move(block));
    Json result = Json::object();
    result["content"] = std::move(content);
    result["isError"] = is_error;
    return result;
}

}  // namespace

McpServer::McpServer(core::Gateway& gateway, std::chrono::milliseconds tool_timeout)
    : gateway_(gateway), tool_timeout_(tool_timeout) {}

std::optional<std::string> McpServer::handle_message(std::string_view line) {
    const auto reply = [](const Json& json) { return core::protocol::dump(json); };
    const Json null_id;

    Json request = Json::parse(std::string(line), nullptr, false);
    if (request.is_discarded()) {
        return reply(make_error(null_id, kParseError, "Parse error"));
    }
    if (!request.is_object()) {
        return reply(make_error(null_id, kInvalidRequest, "Invalid Request"));
    }

    const auto id_it = request.find("id");
    const bool has_id = id_it != request.end();
    const auto method_it = request.find("method");
    if (method_it == request.end() || !method_it->is_string()) {
        // A response from the client or garbage: nothing to answer.
        return has_id ? std::optional<std::string>(reply(make_error(*id_it, kInvalidRequest, "Invalid Request")))
                      : std::nullopt;
    }
    if (!has_id) {
        return std::nullopt;  // notification
    }
    const Json id = *id_it;
    if (!id.is_string() && !id.is_number()) {
        return reply(make_error(null_id, kInvalidRequest, "Invalid Request: id must be a string or a number"));
    }

    const std::string method = method_it->get<std::string>();
    Json params = Json::object();
    if (const auto params_it = request.find("params"); params_it != request.end()) {
        params = *params_it;
    }

    if (method == "initialize") {
        return reply(make_response(id, handle_initialize(params)));
    }
    if (method == "ping") {
        return reply(make_response(id, Json::object()));
    }
    if (method == "tools/list") {
        return reply(make_response(id, handle_tools_list()));
    }
    if (method == "tools/call") {
        if (!params.is_object()) {
            return reply(make_error(id, kInvalidParams, "params must be an object"));
        }
        const auto name_it = params.find("name");
        if (name_it == params.end() || !name_it->is_string()) {
            return reply(make_error(id, kInvalidParams, "params.name must be a string"));
        }
        Json arguments = Json::object();
        if (const auto args_it = params.find("arguments"); args_it != params.end()) {
            if (!args_it->is_object()) {
                return reply(make_error(id, kInvalidParams, "params.arguments must be an object"));
            }
            arguments = *args_it;
        }

        const Json outcome = gateway_.call_tool(name_it->get<std::string>(), arguments, tool_timeout_);
        const auto ok_it = outcome.find("ok");
        if (ok_it != outcome.end() && ok_it->is_boolean() && ok_it->get<bool>()) {
            const Json& data = outcome.at("result");
            Json result = text_result(core::protocol::dump(data), false);
            if (data.is_object()) {
                result["structuredContent"] = data;
            }
            return reply(make_response(id, std::move(result)));
        }

        std::string code = "internal_error";
        std::string message = "The tool failed";
        if (const auto error_it = outcome.find("error"); error_it != outcome.end() && error_it->is_object()) {
            code = error_it->value("code", code);
            message = error_it->value("message", message);
        }
        if (code == "unknown_tool") {
            return reply(make_error(id, kInvalidParams, message));
        }
        return reply(make_response(id, text_result("Error [" + code + "]: " + message, true)));
    }

    return reply(make_error(id, kMethodNotFound, "Method not found: " + method));
}

void McpServer::run(std::istream& in, std::ostream& out) {
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (line.empty()) {
            continue;
        }
        if (const auto response = handle_message(line)) {
            out << *response << '\n' << std::flush;
        }
    }
}

}  // namespace thex::mcp
