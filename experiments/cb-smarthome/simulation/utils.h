#ifndef SIMULATION_UTILS_H
#define SIMULATION_UTILS_H

#include "ns3/core-module.h"
#include "ns3/network-module.h"

#include "../models/appliance.h"
#include "../models/camera-system.h"
#include "../models/circuit-breaker.h"
#include "../models/circuit-breaker-gateway.h"
#include "../models/energy-buffer.h"
#include "../models/energy-efficient-system.h"
#include "../models/fail-fast-fallback.h"
#include "../models/fallback-strategy.h"
#include "../models/integrated-surveillance-system.h"
#include "../models/masking-fallback.h"

#include <string>
#include <vector>

namespace ns3 {

// Cria um buffer de energia.
inline Ptr<EnergyBuffer> create_energy_buffer(double initial_energy, double capacity) {
    return Create<EnergyBuffer>(initial_energy, capacity);
}

// Cria um sistema de câmera (CS).
inline Ptr<CameraSystem> create_camera_system(
    std::string camera_id,
    std::string location,
    Ptr<Node> node,
    Ptr<EnergyBuffer> energy_buffer,
    double energy_per_capture,
    double energy_per_transmission,
    double min_energy_threshold,
    double harvest_value,
    double harvest_interval,
    double recording_interval
) {
    return Create<CameraSystem>(
        camera_id,
        location,
        node,
        energy_buffer,
        energy_per_capture,
        energy_per_transmission,
        min_energy_threshold,
        harvest_value,
        harvest_interval,
        recording_interval
    );
}

// Cria o fallback de falha rápida.
inline Ptr<FallbackStrategy> create_fail_fast_fallback() {
    return Create<FailFastFallback>();
}

// Cria o fallback de mascaramento.
inline Ptr<FallbackStrategy> create_masking_fallback() {
    return Create<MaskingFallback>();
}

// Cria um circuit breaker.
inline Ptr<CircuitBreaker> create_circuit_breaker(
    Time open_state_duration,
    Time window_duration,
    double failure_rate_threshold,
    int minimum_number_of_calls,
    int permitted_calls_in_half_open,
    Ptr<FallbackStrategy> fallback
) {
    return Create<CircuitBreaker>(
        open_state_duration,
        window_duration,
        failure_rate_threshold,
        minimum_number_of_calls,
        permitted_calls_in_half_open,
        fallback
    );
}

// Cria o gateway com circuit breaker entre o ISS e as câmeras.
inline Ptr<CircuitBreakerGateway> create_circuit_breaker_gateway(
    Ptr<Node> node,
    std::vector<Ptr<CameraSystem>>& camera_systems,
    Ptr<CircuitBreaker> circuit_breaker,
    double camera_timeout
) {
    return Create<CircuitBreakerGateway>(node, camera_systems, circuit_breaker, camera_timeout);
}

// Cria o sistema de vigilância integrado (ISS).
inline Ptr<IntegratedSurveillanceSystem> create_integrated_surveillance_system(
    Ptr<Node> node,
    std::vector<Ptr<CameraSystem>>& camera_systems,
    double camera_timeout
) {
    return Create<IntegratedSurveillanceSystem>(node, camera_systems, camera_timeout);
}

// Cria um aparelho doméstico.
inline Appliance create_appliance(std::string name, std::string location, double power_on, bool active) {
    return Appliance(name, location, power_on, active);
}

// Cria o sistema de eficiência energética (EES).
inline Ptr<EnergyEfficientSystem> create_energy_efficient_system(
    Ptr<Node> node,
    Ptr<IntegratedSurveillanceSystem> integrated_system,
    std::vector<Appliance> appliances,
    int requests_total,
    double request_interval
) {
    return Create<EnergyEfficientSystem>(node, integrated_system, appliances, requests_total, request_interval);
}

} // namespace ns3

#endif // SIMULATION_UTILS_H
