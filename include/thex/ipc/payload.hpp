#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace thex::ipc {

// Converts text to a message payload.
[[nodiscard]] inline std::vector<std::byte> to_bytes(std::string_view text) {
    std::vector<std::byte> bytes(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
        bytes[i] = static_cast<std::byte>(static_cast<unsigned char>(text[i]));
    }
    return bytes;
}

// Converts a message payload back to text.
[[nodiscard]] inline std::string to_string(const std::vector<std::byte>& bytes) {
    std::string text(bytes.size(), '\0');
    for (std::size_t i = 0; i < bytes.size(); ++i) {
        text[i] = static_cast<char>(static_cast<unsigned char>(bytes[i]));
    }
    return text;
}

}  // namespace thex::ipc
