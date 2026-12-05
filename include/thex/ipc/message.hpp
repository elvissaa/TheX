#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace thex::ipc {

    using MessageId = std::uint64_t;
    using ServiceId = std::uint32_t;

    enum class MessageType : std::uint8_t {
        Request,
        Response,
        Event
    };

    struct Message {
        MessageId id{};
        ServiceId sender{};
        ServiceId recipient{};
        MessageId correlation_id{};  // 0 = not a reply to a request

        MessageType type{MessageType::Request};

        std::vector<std::byte> payload;

        [[nodiscard]]
        bool is_valid() const noexcept;
    };

}
