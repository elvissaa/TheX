#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <shared_mutex>
#include <unordered_map>

#include "thex/ipc/message.hpp"
#include "thex/ipc/message_queue.hpp"

namespace thex::ipc {

    enum class RouterError : std::uint8_t {
        InvalidServiceId,
        InvalidMessage,
        UnknownRecipient,
        AlreadyRegistered,
        QueueFull,
        Closed
    };

    class Router {
    public:
        // Registers a service and returns its mailbox.
        [[nodiscard]] std::expected<std::shared_ptr<MessageQueue>, RouterError>
        register_service(ServiceId id, std::size_t capacity = 1024);

        // Removes the service and closes its mailbox (a waiting thread wakes up).
        void unregister_service(ServiceId id);

        // Delivers the message to the recipient mailbox.
        [[nodiscard]] std::expected<void, RouterError> send(Message message);

        // Closes all mailboxes; new messages and registrations are rejected.
        void shutdown();

    private:
        mutable std::shared_mutex mutex_;
        std::unordered_map<ServiceId, std::shared_ptr<MessageQueue>> services_;
        bool shut_down_{false};
    };

}  // namespace thex::ipc