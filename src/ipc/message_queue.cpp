#include "thex/ipc/message_queue.hpp"

#include <utility>

namespace thex::ipc {

    MessageQueue::MessageQueue(std::size_t capacity) : capacity_(capacity) {}

    std::expected<void, QueueError> MessageQueue::enqueue(Message message) {
        if (!message.is_valid()) {
            return std::unexpected(QueueError::InvalidMessage);
        }
        {
            std::lock_guard<std::mutex> lock(mutex_);
            if (closed_) {
                return std::unexpected(QueueError::Closed);
            }
            if (queue_.size() >= capacity_) {
                return std::unexpected(QueueError::Full);
            }
            queue_.push_back(std::move(message));
        }
        cv_.notify_one();
        return {};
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

    std::optional<Message> MessageQueue::dequeue_wait() {
        std::unique_lock<std::mutex> lock(mutex_);
        cv_.wait(lock, [this] { return !queue_.empty() || closed_; });
        if (queue_.empty()) {
            return std::nullopt;
        }
        Message message = std::move(queue_.front());
        queue_.pop_front();
        return message;
    }

    void MessageQueue::close() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closed_ = true;
        }
        cv_.notify_all();
    }

    std::size_t MessageQueue::size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.size();
    }

    bool MessageQueue::empty() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return queue_.empty();
    }

}  // namespace thex::ipc