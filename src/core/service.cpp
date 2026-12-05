#include "thex/core/service.hpp"

#include <exception>
#include <iostream>
#include <utility>

namespace thex::core {

    Service::Service(ipc::Router& router, ipc::ServiceId id, std::string name)
        : router_(router), id_(id), name_(std::move(name)) {}

    Service::~Service() {
        stop();
    }

    std::expected<void, ipc::RouterError> Service::start() {
        if (thread_.joinable()) {
            return std::unexpected(ipc::RouterError::AlreadyRegistered);
        }
        auto mailbox = router_.register_service(id_);
        if (!mailbox) {
            return std::unexpected(mailbox.error());
        }
        mailbox_ = std::move(*mailbox);
        thread_ = std::thread([this] { run(); });
        return {};
    }

    void Service::stop() {
        if (!thread_.joinable()) {
            return;
        }
        router_.unregister_service(id_);  // closes the mailbox, wakes the worker
        thread_.join();
    }

    std::expected<void, ipc::RouterError>
    Service::reply(const ipc::Message& request, std::vector<std::byte> payload) {
        ipc::Message response;
        response.id = router_.next_message_id();
        response.sender = id_;
        response.recipient = request.sender;
        response.correlation_id = request.id;
        response.type = ipc::MessageType::Response;
        response.payload = std::move(payload);
        return router_.send(std::move(response));
    }

    void Service::run() {
        while (auto message = mailbox_->dequeue_wait()) {
            try {
                handle(*message);
            } catch (const std::exception& e) {
                std::cerr << '[' << name_ << "] handler failed: " << e.what() << '\n';
            } catch (...) {
                std::cerr << '[' << name_ << "] handler failed: unknown error\n";
            }
        }
    }

}  // namespace thex::core