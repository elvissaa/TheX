#include "thex/ipc/message_queue.hpp"

#include <utility>

namespace thex::ipc {

    bool MessageQueue::enqueue(Message message) {
        if (!message.is_valid()) {
            return false;
        }

        std::lock_guard<std::mutex> lock(mutex_);

        queue_.push_back(std::move(message));

        return true;
    }

    std::optional<Message> MessageQueue::try_dequeue() {
        std::lock_guard<std::mutex> lock(mutex_);

        if (queue_.empty()) {
            return std::nullopt;
        }

        Message message = std::move(queue_.front());

        queue_.pop_front();

        return message;
    }

    std::size_t MessageQueue::size() const {
        std::lock_guard<std::mutex> lock(mutex_);

        return queue_.size();
    }

    bool MessageQueue::empty() const {
        std::lock_guard<std::mutex> lock(mutex_);

        return queue_.empty();
    }

}
