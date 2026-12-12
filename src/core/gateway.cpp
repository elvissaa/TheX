#include "thex/core/gateway.hpp"

#include <optional>
#include <string_view>
#include <utility>

#include "thex/core/service_ids.hpp"

namespace thex::core {

namespace {

GatewayError to_gateway_error(ipc::RouterError error) noexcept {
    switch (error) {
        case ipc::RouterError::UnknownRecipient: return GatewayError::UnknownService;
        case ipc::RouterError::QueueFull: return GatewayError::Busy;
        case ipc::RouterError::Closed: return GatewayError::Shutdown;
        case ipc::RouterError::InvalidServiceId:
        case ipc::RouterError::InvalidMessage:
        case ipc::RouterError::AlreadyRegistered: return GatewayError::InvalidRequest;
    }
    return GatewayError::InvalidRequest;
}

// Single place that knows which service implements which tool.
std::optional<ipc::ServiceId> service_for_tool(std::string_view tool) {
    if (tool == "get_device_status" || tool == "analyze_memory") {
        return kHardwareMonitorId;
    }
    if (tool == "simulate_cache") {
        return kSimulationId;
    }
    return std::nullopt;
}

protocol::Json gateway_error_json(GatewayError error) {
    switch (error) {
        case GatewayError::Timeout:
            return protocol::error_json("timeout", "The service did not answer in time");
        case GatewayError::UnknownService:
            return protocol::error_json("service_unavailable", "The service is not running");
        case GatewayError::Busy:
            return protocol::error_json("busy", "The service queue is full");
        case GatewayError::Shutdown:
            return protocol::error_json("shutting_down", "The system is shutting down");
        case GatewayError::InvalidRequest:
            return protocol::error_json("invalid_request", "The request could not be delivered");
    }
    return protocol::error_json("internal_error", "Unknown gateway error");
}

}  // namespace

Gateway::Gateway(ipc::Router& router) : Service(router, kGatewayId, "gateway") {}

Gateway::~Gateway() {
    stop();
}

std::expected<std::vector<std::byte>, GatewayError>
Gateway::call(ipc::ServiceId target,
              std::vector<std::byte> payload,
              std::chrono::milliseconds timeout) {
    ipc::Message request;
    request.id = router().next_message_id();
    request.sender = id();
    request.recipient = target;
    request.type = ipc::MessageType::Request;
    request.payload = std::move(payload);
    const ipc::MessageId request_id = request.id;

    // Register the promise BEFORE sending, otherwise a fast response could
    // arrive when nobody is waiting for it yet.
    std::promise<std::vector<std::byte>> promise;
    auto future = promise.get_future();
    {
        std::lock_guard<std::mutex> lock(pending_mutex_);
        pending_.emplace(request_id, std::move(promise));
    }

    if (auto sent = router().send(std::move(request)); !sent) {
        std::lock_guard<std::mutex> lock(pending_mutex_);
        pending_.erase(request_id);
        return std::unexpected(to_gateway_error(sent.error()));
    }

    if (future.wait_for(timeout) == std::future_status::timeout) {
        std::lock_guard<std::mutex> lock(pending_mutex_);
        if (pending_.erase(request_id) > 0) {
            return std::unexpected(GatewayError::Timeout);
        }
        // Otherwise the response was delivered right after the timeout.
        // handle() already took the promise, so future.get() below is safe.
    }

    try {
        return future.get();
    } catch (const std::future_error&) {
        return std::unexpected(GatewayError::Shutdown);
    }
}

protocol::Json Gateway::call_tool(const std::string& tool,
                                  const protocol::Json& args,
                                  std::chrono::milliseconds timeout) {
    const auto target = service_for_tool(tool);
    if (!target) {
        return protocol::error_json("unknown_tool", "Unknown tool: " + tool);
    }

    protocol::Json request = protocol::Json::object();
    request["tool"] = tool;
    request["args"] = args;

    auto response = call(*target, ipc::to_bytes(protocol::dump(request)), timeout);
    if (!response) {
        return gateway_error_json(response.error());
    }

    protocol::Json parsed = protocol::Json::parse(ipc::to_string(*response), nullptr, false);
    if (parsed.is_discarded() || !parsed.is_object()) {
        return protocol::error_json("bad_response", "The service returned invalid JSON");
    }
    return parsed;
}

void Gateway::handle(const ipc::Message& message) {
    if (message.type != ipc::MessageType::Response) {
        return;
    }
    std::promise<std::vector<std::byte>> promise;
    {
        std::lock_guard<std::mutex> lock(pending_mutex_);
        auto it = pending_.find(message.correlation_id);
        if (it == pending_.end()) {
            return;  // late or unknown response
        }
        promise = std::move(it->second);
        pending_.erase(it);
    }
    promise.set_value(message.payload);
}

}  // namespace thex::core
