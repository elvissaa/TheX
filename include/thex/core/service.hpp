#pragma once

#include <cstddef>
#include <expected>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "thex/ipc/message.hpp"
#include "thex/ipc/message_queue.hpp"
#include "thex/ipc/router.hpp"

namespace thex::core {

    // Base class for all services. Owns a worker thread that reads the
    // service mailbox and calls handle() for every incoming message.
    //
    // IMPORTANT: a derived class must call stop() in its own destructor,
    // before its members are destroyed, because handle() may still be
    // running while the derived part is being torn down.
    class Service {
    public:
        Service(ipc::Router& router, ipc::ServiceId id, std::string name);
        virtual ~Service();

        Service(const Service&) = delete;
        Service& operator=(const Service&) = delete;
        Service(Service&&) = delete;
        Service& operator=(Service&&) = delete;

        // Registers the service in the router and starts the worker thread.
        [[nodiscard]] std::expected<void, ipc::RouterError> start();

        // Unregisters the service and joins the worker thread. Idempotent.
        // Must not be called from handle().
        void stop();

        [[nodiscard]] ipc::ServiceId id() const noexcept { return id_; }
        [[nodiscard]] const std::string& name() const noexcept { return name_; }

    protected:
        // Called on the worker thread, one message at a time.
        virtual void handle(const ipc::Message& message) = 0;

        // Sends a Response to the sender of the given request.
        [[nodiscard]] std::expected<void, ipc::RouterError>
        reply(const ipc::Message& request, std::vector<std::byte> payload);

    private:
        void run();

        ipc::Router& router_;
        ipc::ServiceId id_;
        std::string name_;
        std::shared_ptr<ipc::MessageQueue> mailbox_;
        std::thread thread_;
    };

}  // namespace thex::core