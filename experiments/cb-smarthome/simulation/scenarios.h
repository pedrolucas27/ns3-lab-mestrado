#ifndef SCENARIOS_H
#define SCENARIOS_H

#include "simulation-config.h"
#include "simulation-metrics.h"

#include <vector>

namespace ns3 {

void execute_sem_cb(
    const std::vector<CameraConfig>& cameras_config,
    const IssConfig& iss_config,
    const EesConfig& ees_config,
    SimulationMetrics& metrics
);

void execute_iss_cb(
    const std::vector<CameraConfig>& cameras_config,
    const IssConfig& iss_config,
    const EesConfig& ees_config,
    const CircuitBreakerConfig& cb_config,
    SimulationMetrics& metrics
);

void execute_gateway_cb(
    const std::vector<CameraConfig>& cameras_config,
    const IssConfig& iss_config,
    const EesConfig& ees_config,
    const CircuitBreakerConfig& cb_config,
    SimulationMetrics& metrics
);

} // namespace ns3

#endif // SCENARIOS_H