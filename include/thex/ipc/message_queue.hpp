#pragma once

#include "thex/ipc/message.hpp"

#include <deque>
#include <mutex>
#include <optional>
#include <cstddef>

namespace thex::ipc {

    class MessageQueue {
    public:

        [[nodiscard]]
        bool enqueue(Message message);

        [[nodiscard]]
        std::optional<Message> try_dequeue();

        [[nodiscard]]
        std::size_t size() const;

        [[nodiscard]]
        bool empty() const;

    private:

        mutable std::mutex mutex_;

        std::deque<Message> queue_;
    };

}
