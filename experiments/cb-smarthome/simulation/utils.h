#ifndef SIMULATION_UTILS_H
#define SIMULATION_UTILS_H

#include "ns3/core-module.h"
#include "ns3/network-module.h"

#include "../models/components/camera-system.h"
#include "../models/components/integrated-surveillance-system.h"
#include "../models/components/circuit-breaker-gateway.h"
#include "../models/components/energy-efficient-system.h"

#include "../models/circuit-breaker/fail-fast-fallback.h"
#include "../models/circuit-breaker/fallback-strategy.h"
#include "../models/circuit-breaker/masking-fallback.h"
#include "../models/circuit-breaker/circuit-breaker.h"
#include "../models/circuit-breaker/circuit-policy.h"
#include "../models/circuit-breaker/fallback-strategy.h"

#include "../models/energy-buffer.h"
#include "../models/remote-call-service.h"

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
    CircuitPolicy cb_policy(
        open_state_duration,
        window_duration,
        failure_rate_threshold,
        minimum_number_of_calls,
        permitted_calls_in_half_open
    );

    return Create<CircuitBreaker>(cb_policy, fallback);
}

// Cria o gateway com circuit breaker entre o ISS e as câmeras.
inline Ptr<CircuitBreakerGateway> create_circuit_breaker_gateway(
    Ptr<Node> node,
    Ptr<CircuitBreaker> circuit_breaker
) {
    return Create<CircuitBreakerGateway>(node, circuit_breaker);
}

// Cria o sistema de vigilância integrado (ISS).
inline Ptr<IntegratedSurveillanceSystem> create_integrated_surveillance_system(
    Ptr<Node> node,
    BreakerDeployment cb_deployment
) {
    return Create<IntegratedSurveillanceSystem>(node, cb_deployment);
}

// Cria um serviço que faz a gestão de ciclos de chamadas as câmeras
inline Ptr<RemoteCallService> create_camera_caller(
    Ptr<Node> node,
    std::vector<Ptr<CameraSystem>>& cameras_systems,
    double camera_timeout
){
    return Create<RemoteCallService>(node, cameras_systems, Seconds(camera_timeout));
}

// Cria o sistema de eficiência energética (EES).
inline Ptr<EnergyEfficientSystem> create_energy_efficient_system(
    Ptr<Node> node,
    Ptr<IntegratedSurveillanceSystem> integrated_system,
    int requests_total,
    double request_interval,
    SimulationMetrics& metrics
) {
    return Create<EnergyEfficientSystem>(node, integrated_system, requests_total, request_interval, metrics);
}

} // namespace ns3

#endif // SIMULATION_UTILS_H
