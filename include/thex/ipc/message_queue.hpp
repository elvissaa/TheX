#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <mutex>
#include <optional>

#include "thex/ipc/message.hpp"

namespace thex::ipc {

    enum class QueueError : std::uint8_t { InvalidMessage, Full, Closed };

    class MessageQueue {
    public:
        explicit MessageQueue(std::size_t capacity = 1024);

        [[nodiscard]] std::expected<void, QueueError> enqueue(Message message);

        [[nodiscard]] std::optional<Message> try_dequeue();

        // Blocks until a message arrives. nullopt = queue is closed and empty.
        [[nodiscard]] std::optional<Message> dequeue_wait();

        void close();

        [[nodiscard]] std::size_t size() const;

        [[nodiscard]] bool empty() const;

    private:
        mutable std::mutex mutex_;
        std::condition_variable cv_;
        std::deque<Message> queue_;
        std::size_t capacity_;
        bool closed_{false};
    };

}  // namespace thex::ipc