#pragma once

#include "thex/core/service.hpp"

namespace thex::hardware {

// Answers the tools "get_device_status" and "analyze_memory" with real data
// read from /proc (Linux only).
class HardwareMonitorService final : public core::Service {
public:
    explicit HardwareMonitorService(ipc::Router& router);
    ~HardwareMonitorService() override;

protected:
    void handle(const ipc::Message& message) override;
};

}  // namespace thex::hardware
