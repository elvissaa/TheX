#include "thex/ipc/message.hpp"

namespace thex::ipc {

    bool Message::is_valid() const noexcept {
        return id != 0 &&
               sender != 0 &&
               recipient != 0;
    }

}
