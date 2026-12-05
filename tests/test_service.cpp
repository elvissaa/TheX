#include <cstdlib>
#include <iostream>
#include <vector>

#include "thex/core/service.hpp"

using namespace thex;

#define CHECK(cond)                                                      \
    do {                                                                 \
        if (!(cond)) {                                                   \
            std::cerr << "FAIL: " #cond " (line " << __LINE__ << ")\n";  \
            std::exit(1);                                                \
        }                                                                \
    } while (0)

// Replies to every Request with the same payload.
class EchoService final : public core::Service {
public:
    using Service::Service;
    ~EchoService() override { stop(); }

protected:
    void handle(const ipc::Message& message) override {
        if (message.type != ipc::MessageType::Request) {
            return;
        }
        if (!reply(message, message.payload)) {
            std::cerr << "echo: reply failed\n";
        }
    }
};

static ipc::Message make_request(ipc::Router& router, ipc::ServiceId from,
                                 ipc::ServiceId to) {
    ipc::Message request;
    request.id = router.next_message_id();
    request.sender = from;
    request.recipient = to;
    request.type = ipc::MessageType::Request;
    request.payload = {std::byte{1}, std::byte{2}, std::byte{3}};
    return request;
}

int main() {
    ipc::Router router;

    auto client = router.register_service(1);
    CHECK(client.has_value());

    EchoService echo(router, 100, "echo");
    CHECK(echo.start().has_value());

    // 1. Request/response round trip
    {
        ipc::Message request = make_request(router, 1, 100);
        CHECK(router.send(request).has_value());
        auto response = (*client)->dequeue_wait();
        CHECK(response.has_value());
        CHECK(response->type == ipc::MessageType::Response);
        CHECK(response->correlation_id == request.id);
        CHECK(response->sender == 100);
        CHECK(response->recipient == 1);
        CHECK(response->payload == request.payload);
    }

    // 2. Many sequential requests
    for (int i = 0; i < 1000; ++i) {
        ipc::Message request = make_request(router, 1, 100);
        CHECK(router.send(request).has_value());
        auto response = (*client)->dequeue_wait();
        CHECK(response.has_value() && response->correlation_id == request.id);
    }

    // 3. Starting twice is rejected
    {
        auto again = echo.start();
        CHECK(!again.has_value());
        CHECK(again.error() == ipc::RouterError::AlreadyRegistered);
    }

    // 4. After stop() the service is gone; stop() is idempotent
    echo.stop();
    {
        auto r = router.send(make_request(router, 1, 100));
        CHECK(!r.has_value() && r.error() == ipc::RouterError::UnknownRecipient);
    }
    echo.stop();

    router.shutdown();
    std::cout << "ALL TESTS PASSED\n";
    return 0;
}