#pragma once

#include "thex/ipc/message.hpp"

namespace thex::core {

// Fixed service ids. 0 is reserved as "invalid".
inline constexpr ipc::ServiceId kGatewayId = 1;
inline constexpr ipc::ServiceId kHardwareMonitorId = 10;
inline constexpr ipc::ServiceId kSimulationId = 20;

}  // namespace thex::core
