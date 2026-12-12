#pragma once

#include <string>
#include <vector>

#include "thex/core/protocol.hpp"

namespace thex::mcp {

struct ToolInfo {
    std::string name;
    std::string description;
    core::protocol::Json input_schema;  // JSON Schema (type "object")
};

// The tools that the MCP server advertises in "tools/list".
// Must stay in sync with Gateway::call_tool (which knows the routing).
[[nodiscard]] const std::vector<ToolInfo>& tool_catalog();

}  // namespace thex::mcp
