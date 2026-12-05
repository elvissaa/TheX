#include <cstdlib>
#include <iostream>
#include <thread>
#include <vector>

#include "thex/ipc/router.hpp"

using namespace thex::ipc;

#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            std::cerr << "FAIL: " #cond " (line " << __LINE__ << ")\n";  \
            std::exit(1);                                                \
        }                                                                \
    } while (0)

static Message make(MessageId id, ServiceId to) {
    Message m;
    m.id = id;
    m.sender = 1;
    m.recipient = to;
    return m;
}

int main() {
    // 1. Delivery to the right recipient
    {
        Router router;
        auto a = router.register_service(10);
        auto b = router.register_service(20);
        CHECK(a.has_value() && b.has_value());
        CHECK(router.send(make(1, 20)).has_value());
        CHECK((*a)->empty());
        auto m = (*b)->try_dequeue();
        CHECK(m.has_value() && m->id == 1);
    }

    // 2. Unknown recipient
    {
        Router router;
        auto r = router.send(make(1, 99));
        CHECK(!r.has_value() && r.error() == RouterError::UnknownRecipient);
    }

    // 3. Duplicate registration and zero id
    {
        Router router;
        CHECK(router.register_service(10).has_value());
        auto dup = router.register_service(10);
        CHECK(!dup.has_value() && dup.error() == RouterError::AlreadyRegistered);
        auto zero = router.register_service(0);
        CHECK(!zero.has_value() && zero.error() == RouterError::InvalidServiceId);
    }

    // 4. Invalid message
    {
        Router router;
        CHECK(router.register_service(20).has_value());
        auto r = router.send(Message{});
        CHECK(!r.has_value() && r.error() == RouterError::InvalidMessage);
    }

    // 5. unregister closes the mailbox
    {
        Router router;
        auto q = router.register_service(20);
        CHECK(q.has_value());
        router.unregister_service(20);
        CHECK(!(*q)->dequeue_wait().has_value());
        auto r = router.send(make(1, 20));
        CHECK(!r.has_value() && r.error() == RouterError::UnknownRecipient);
    }

    // 6. shutdown closes everything
    {
        Router router;
        auto q = router.register_service(20);
        CHECK(q.has_value());
        router.shutdown();
        CHECK(!(*q)->dequeue_wait().has_value());
        auto r = router.send(make(1, 20));
        CHECK(!r.has_value() && r.error() == RouterError::Closed);
        CHECK(!router.register_service(30).has_value());
    }

    // 7. Many threads send to two services
    {
        Router router;
        auto qa = router.register_service(10, 10000);
        auto qb = router.register_service(20, 10000);
        CHECK(qa.has_value() && qb.has_value());

        std::size_t got_a = 0;
        std::size_t got_b = 0;
        std::thread ca([&] { while ((*qa)->dequeue_wait()) ++got_a; });
        std::thread cb([&] { while ((*qb)->dequeue_wait()) ++got_b; });

        std::vector<std::thread> producers;
        for (int p = 0; p < 4; ++p) {
            producers.emplace_back([&router, p] {
                for (int i = 0; i < 1000; ++i) {
                    auto base = static_cast<MessageId>(p * 2000 + i * 2 + 1);
                    CHECK(router.send(make(base, 10)).has_value());
                    CHECK(router.send(make(base + 1, 20)).has_value());
                }
            });
        }
        for (auto& t : producers) t.join();
        router.shutdown();
        ca.join();
        cb.join();
        CHECK(got_a == 4000 && got_b == 4000);
    }

    std::cout << "ALL TESTS PASSED\n";
    return 0;
}