#pragma once

#include "thex/core/service.hpp"

namespace thex::simulation {

// Answers the tool "simulate_cache".
class SimulationService final : public core::Service {
public:
    explicit SimulationService(ipc::Router& router);
    ~SimulationService() override;

protected:
    void handle(const ipc::Message& message) override;
};

}  // namespace thex::simulation
