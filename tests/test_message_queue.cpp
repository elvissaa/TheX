#include <chrono>
#include <cstdlib>
#include <iostream>
#include <thread>
#include <vector>

#include "thex/ipc/message_queue.hpp"

using namespace thex::ipc;

#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::cerr << "FAIL: " #cond " (line " << __LINE__ << ")\n"; \
            std::exit(1);                                               \
        }                                                               \
    } while (0)

static Message make(MessageId id) {
    Message m;
    m.id = id;
    m.sender = 1;
    m.recipient = 2;
    return m;
}

int main() {
    // 1. Невалидное сообщение отклоняется
    {
        MessageQueue q;
        auto r = q.enqueue(Message{});
        CHECK(!r.has_value());
        CHECK(r.error() == QueueError::InvalidMessage);
    }

    // 2. Response без correlation_id невалиден
    {
        Message m = make(1);
        m.type = MessageType::Response;
        CHECK(!m.is_valid());
        m.correlation_id = 5;
        CHECK(m.is_valid());
    }

    // 3. Лимит размера
    {
        MessageQueue q(2);
        CHECK(q.enqueue(make(1)).has_value());
        CHECK(q.enqueue(make(2)).has_value());
        auto r = q.enqueue(make(3));
        CHECK(!r.has_value());
        CHECK(r.error() == QueueError::Full);
    }

    // 4. Порядок FIFO
    {
        MessageQueue q;
        for (MessageId i = 1; i <= 3; ++i) CHECK(q.enqueue(make(i)).has_value());
        for (MessageId i = 1; i <= 3; ++i) {
            auto m = q.try_dequeue();
            CHECK(m.has_value() && m->id == i);
        }
        CHECK(!q.try_dequeue().has_value());
    }

    // 5. close(): ожидающий поток просыпается, enqueue отклоняется
    {
        MessageQueue q;
        std::thread t([&] { CHECK(!q.dequeue_wait().has_value()); });
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        q.close();
        t.join();
        auto r = q.enqueue(make(1));
        CHECK(!r.has_value() && r.error() == QueueError::Closed);
    }

    // 6. Много производителей, один потребитель
    {
        constexpr int kProducers = 4;
        constexpr int kPerProducer = 1000;
        MessageQueue q(kProducers * kPerProducer);

        std::size_t received = 0;
        std::thread consumer([&] {
            while (auto m = q.dequeue_wait()) ++received;
        });

        std::vector<std::thread> producers;
        for (int p = 0; p < kProducers; ++p) {
            producers.emplace_back([&, p] {
                for (int i = 1; i <= kPerProducer; ++i) {
                    auto id = static_cast<MessageId>(p * kPerProducer + i);
                    CHECK(q.enqueue(make(id)).has_value());
                }
            });
        }
        for (auto& t : producers) t.join();
        q.close();
        consumer.join();
        CHECK(received == static_cast<std::size_t>(kProducers * kPerProducer));
    }

    std::cout << "ALL TESTS PASSED\n";
    return 0;
}