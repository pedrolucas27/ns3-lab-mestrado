#include "scenarios.h"
#include "factory.h"

#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/csma-module.h"

namespace ns3 {

NS_LOG_COMPONENT_DEFINE("SmartHomeScenarios");

// Folga do prazo do ISS para o gateway, além do timeout das câmeras.
static const double GATEWAY_TIMEOUT_MARGIN = 0.05; // s

// Cria os nós (0-2: câmeras, 3: ISS, 4: EES, 5: gateway, se houver), a rede CSMA e as câmeras.
static std::vector<Ptr<CameraSystem>> setup_network(NodeContainer& nodes, const std::vector<CameraConfig>& cameras_config, int node_count = 5) {
    nodes.Create(node_count);

    CsmaHelper csma;
    csma.SetChannelAttribute("DataRate", StringValue("100Mbps"));
    csma.SetChannelAttribute("Delay",    TimeValue(MilliSeconds(1)));
    NetDeviceContainer devices = csma.Install(nodes);

    InternetStackHelper stack;
    stack.Install(nodes);

    Ipv4AddressHelper address;
    address.SetBase("10.1.1.0", "255.255.255.0");
    address.Assign(devices);

    std::vector<Ptr<CameraSystem>> cameras;
    for (int i = 0; i < 3; ++i) {
        const CameraConfig& c = cameras_config[i];
        cameras.push_back(create_camera_system(
            c.camera_id, c.location, nodes.Get(i),
            create_energy_buffer(c.initial_energy, c.energy_capacity),
            c.energy_per_capture, c.energy_per_transmission, c.min_energy_threshold,
            c.harvest_value, c.harvest_interval, c.recording_interval
        ));
    }

    return cameras;
}

// Agenda, executa e encerra a simulação.
static void run(
    std::vector<Ptr<CameraSystem>>& cameras,
    Ptr<IntegratedSurveillanceSystem> iss,
    Ptr<EnergyEfficientSystem> ees,
    SimulationMetrics& metrics,
    Ptr<CircuitBreakerGateway> gateway = nullptr   // Só no cenário com gateway.
) {
    for (auto& camera : cameras) Simulator::Schedule(Seconds(0.0), &CameraSystem::start, camera);
    if (gateway) Simulator::Schedule(Seconds(0.4), &CircuitBreakerGateway::start, gateway);
    Simulator::Schedule(Seconds(0.5), &IntegratedSurveillanceSystem::start, iss);
    Simulator::Schedule(Seconds(5.0), &EnergyEfficientSystem::start, ees);

    Simulator::Run();
    
    metrics.finish_experiment(Simulator::Now());
    metrics.process_results();

    for (auto& camera : cameras) camera->stop();
    if (gateway) gateway->stop();
    iss->stop();
    ees->stop();
    Simulator::Destroy();
}

void execute_sem_cb(
    const std::vector<CameraConfig>& cameras_config, 
    const IssConfig& iss_config,
    const EesConfig& ees_config, 
    SimulationMetrics& metrics
) {
    NodeContainer nodes;
    std::vector<Ptr<CameraSystem>> cameras = setup_network(nodes, cameras_config);

    Ptr<CameraCallService> camera_caller = create_camera_caller(nodes.Get(3), cameras, iss_config.camera_timeout);

    Ptr<IntegratedSurveillanceSystem> iss = create_integrated_surveillance_system(nodes.Get(3), BreakerDeployment::NONE);
    iss->set_camera_caller(camera_caller);

    Ptr<EnergyEfficientSystem> ees = create_energy_efficient_system(nodes.Get(4), iss, ees_config.requests_total, ees_config.request_interval, metrics);

    run(cameras, iss, ees, metrics);
}

void execute_iss_cb(
    const std::vector<CameraConfig>& cameras_config, 
    const IssConfig& iss_config,
    const EesConfig& ees_config, 
    const CircuitBreakerConfig& cb_config, 
    SimulationMetrics& metrics
) {
    NodeContainer nodes;
    std::vector<Ptr<CameraSystem>> cameras = setup_network(nodes, cameras_config);

    Ptr<FallbackStrategy> fallback = cb_config.fallback == "masking" ? create_masking_fallback() : create_fail_fast_fallback();
    Ptr<CameraCallService> camera_caller = create_camera_caller(nodes.Get(3), cameras, iss_config.camera_timeout);

    Ptr<CircuitBreaker> circuit_breaker = create_circuit_breaker(
        Seconds(cb_config.open_state_duration), Seconds(cb_config.window_duration),
        cb_config.failure_rate_threshold, cb_config.minimum_number_of_calls,
        cb_config.permitted_calls_in_half_open, fallback
    );
    circuit_breaker->set_camera_caller(camera_caller);

    Ptr<IntegratedSurveillanceSystem> iss = create_integrated_surveillance_system(nodes.Get(3), BreakerDeployment::CALLER_NODE);
    iss->set_circuit_breaker(circuit_breaker);

    Ptr<EnergyEfficientSystem> ees = create_energy_efficient_system(nodes.Get(4), iss, ees_config.requests_total, ees_config.request_interval, metrics);

    run(cameras, iss, ees, metrics);
}

void execute_gateway_cb(
    const std::vector<CameraConfig>& cameras_config, 
    const IssConfig& iss_config,
    const EesConfig& ees_config, 
    const CircuitBreakerConfig& cb_config, 
    SimulationMetrics& metrics
) {
    NodeContainer nodes;
    std::vector<Ptr<CameraSystem>> cameras = setup_network(nodes, cameras_config, 6);

    // O CB executa no gateway (nó 5): as chamadas às câmeras partem dele.
    Ptr<FallbackStrategy> fallback = cb_config.fallback == "masking" ? create_masking_fallback() : create_fail_fast_fallback();
    Ptr<CameraCallService> camera_caller = create_camera_caller(nodes.Get(5), cameras, iss_config.camera_timeout);

    Ptr<CircuitBreaker> circuit_breaker = create_circuit_breaker(
        Seconds(cb_config.open_state_duration), Seconds(cb_config.window_duration),
        cb_config.failure_rate_threshold, cb_config.minimum_number_of_calls,
        cb_config.permitted_calls_in_half_open, fallback
    );
    circuit_breaker->set_camera_caller(camera_caller);

    Ptr<CircuitBreakerGateway> gateway = create_circuit_breaker_gateway(nodes.Get(5), circuit_breaker);

    Ptr<IntegratedSurveillanceSystem> iss = create_integrated_surveillance_system(nodes.Get(3), BreakerDeployment::GATEWAY_NODE);
    iss->set_gateway(gateway, Seconds(iss_config.camera_timeout + GATEWAY_TIMEOUT_MARGIN));

    Ptr<EnergyEfficientSystem> ees = create_energy_efficient_system(nodes.Get(4), iss, ees_config.requests_total, ees_config.request_interval, metrics);

    run(cameras, iss, ees, metrics, gateway);
}

} // namespace ns3