#include "thex/ipc/router.hpp"

#include <mutex>
#include <utility>

namespace thex::ipc {

namespace {

RouterError to_router_error(QueueError error) noexcept {
    switch (error) {
        case QueueError::InvalidMessage: return RouterError::InvalidMessage;
        case QueueError::Full: return RouterError::QueueFull;
        case QueueError::Closed: return RouterError::Closed;
    }
    return RouterError::Closed;
}

}  // namespace

std::expected<std::shared_ptr<MessageQueue>, RouterError>
Router::register_service(ServiceId id, std::size_t capacity) {
    if (id == 0) {
        return std::unexpected(RouterError::InvalidServiceId);
    }
    std::unique_lock lock(mutex_);
    if (shut_down_) {
        return std::unexpected(RouterError::Closed);
    }
    if (services_.contains(id)) {
        return std::unexpected(RouterError::AlreadyRegistered);
    }
    auto queue = std::make_shared<MessageQueue>(capacity);
    services_.emplace(id, queue);
    return queue;
}

void Router::unregister_service(ServiceId id) {
    std::shared_ptr<MessageQueue> queue;
    {
        std::unique_lock lock(mutex_);
        auto it = services_.find(id);
        if (it == services_.end()) {
            return;
        }
        queue = std::move(it->second);
        services_.erase(it);
    }
    queue->close();
}

std::expected<void, RouterError> Router::send(Message message) {
    if (!message.is_valid()) {
        return std::unexpected(RouterError::InvalidMessage);
    }

    std::shared_ptr<MessageQueue> target;
    {
        std::shared_lock lock(mutex_);
        if (shut_down_) {
            return std::unexpected(RouterError::Closed);
        }
        auto it = services_.find(message.recipient);
        if (it == services_.end()) {
            return std::unexpected(RouterError::UnknownRecipient);
        }
        target = it->second;
    }

    auto result = target->enqueue(std::move(message));
    if (!result) {
        return std::unexpected(to_router_error(result.error()));
    }
    return {};
}

void Router::shutdown() {
    std::unordered_map<ServiceId, std::shared_ptr<MessageQueue>> services;
    {
        std::unique_lock lock(mutex_);
        shut_down_ = true;
        services.swap(services_);
    }
    for (auto& entry : services) {
        entry.second->close();
    }
}
    MessageId Router::next_message_id() noexcept {
    return next_message_id_.fetch_add(1, std::memory_order_relaxed);
}
}  // namespace thex::ipc