#include "thex/ipc/message.hpp"

namespace thex::ipc {

    bool Message::is_valid() const noexcept {
        const bool type_ok = static_cast<std::uint8_t>(type) <=
                             static_cast<std::uint8_t>(MessageType::Event);
        const bool response_ok =
            type != MessageType::Response || correlation_id != 0;
        return id != 0 && sender != 0 && recipient != 0 && type_ok && response_ok;
    }

}  // namespace thex::ipc