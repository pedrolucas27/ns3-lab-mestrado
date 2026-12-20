#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/csma-module.h"

#include "models/components/camera-system.h"
#include "models/components/integrated-surveillance-system.h"
#include "models/components/circuit-breaker-gateway.h"
#include "models/components/energy-efficient-system.h"

#include "simulation/simulation-config.h"
#include "simulation/utils.h"

#include <fstream>

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("SmartHomeExperiment - 2 e 3");

// Executa uma simulação com os parametros passados.
void execute(
    int scenario_index, 
    const std::vector<CameraConfig>& cameras_config, 
    const IssConfig& iss_config,
    const EesConfig& ees_config,
    const CircuitBreakerConfig& cb_config,
    SimulationMetrics& metrics
) {
    NS_LOG_UNCOND("=== Cenário " << scenario_index << " ===");

    NodeContainer nodes;
    nodes.Create(6); // 0-2: CS, 3: ISS, 4: EES, 5: Gateway

    CsmaHelper csma;
    csma.SetChannelAttribute("DataRate", StringValue("100Mbps"));
    csma.SetChannelAttribute("Delay",    TimeValue(MilliSeconds(1)));
    NetDeviceContainer devices = csma.Install(nodes);

    InternetStackHelper stack;
    stack.Install(nodes);

    Ipv4AddressHelper address;
    address.SetBase("10.1.1.0", "255.255.255.0");
    address.Assign(devices);

    std::vector<Ptr<CameraSystem>> camera_systems;
    for (int i = 0; i < 3; ++i) {
        const CameraConfig& c = cameras_config[i];
        Ptr<EnergyBuffer> eb = create_energy_buffer(c.initial_energy, c.energy_capacity);
        camera_systems.push_back(create_camera_system(
            c.camera_id,
            c.location,
            nodes.Get(i),
            eb,
            c.energy_per_capture,
            c.energy_per_transmission,
            c.min_energy_threshold,
            c.harvest_value,
            c.harvest_interval,
            c.recording_interval
        ));
    }

    Ptr<FallbackStrategy> fallback = cb_config.fallback == "masking" ? create_masking_fallback() : create_fail_fast_fallback();

    Ptr<RemoteCallService> camera_caller = create_camera_caller(nodes.Get(5), camera_systems, iss_config.camera_timeout);
    Ptr<CircuitBreaker> circuit_breaker = create_circuit_breaker(
        Seconds(cb_config.open_state_duration),
        Seconds(cb_config.window_duration),
        cb_config.failure_rate_threshold,
        cb_config.minimum_number_of_calls,
        cb_config.permitted_calls_in_half_open,
        fallback
    );
    circuit_breaker->set_camera_caller(camera_caller);

    Ptr<CircuitBreakerGateway> gateway = create_circuit_breaker_gateway(nodes.Get(5), circuit_breaker);

    // O ISS espera um pouco mais que o timeout das câmeras: cobre o hop extra ISS <-> gateway.
    Ptr<IntegratedSurveillanceSystem> iss = create_integrated_surveillance_system(nodes.Get(3), BreakerDeployment::GATEWAY_NODE);
    iss->set_gateway(nodes.Get(5), Seconds(iss_config.camera_timeout));

    Ptr<EnergyEfficientSystem> ees = create_energy_efficient_system(nodes.Get(4), iss, ees_config.requests_total, ees_config.request_interval, metrics);

    for (auto& camera : camera_systems) {
        Simulator::Schedule(Seconds(0.0), &CameraSystem::start, camera);
    }
    Simulator::Schedule(Seconds(0.4), &CircuitBreakerGateway::start, gateway);
    Simulator::Schedule(Seconds(0.5), &IntegratedSurveillanceSystem::start, iss);
    Simulator::Schedule(Seconds(5.0), &EnergyEfficientSystem::start, ees);

    Simulator::Run();
    metrics.process_results();

    for (auto& camera : camera_systems) {
        camera->stop();
    }
    gateway->stop();
    iss->stop();
    ees->stop();

    Simulator::Destroy();
}


int main(){
    std::string cameras_csv = "../experiments/cb-smarthome/datasets/cameras.csv";
    std::string iss_csv = "../experiments/cb-smarthome/datasets/iss.csv";
    std::string ees_csv = "../experiments/cb-smarthome/datasets/ees.csv";
    std::string cb_csv = "../experiments/cb-smarthome/datasets/circuit-breaker.csv";

    std::string results_csv = "../experiments/cb-smarthome/results-gateway-cb.csv";

    LogComponentEnableAll(LOG_PREFIX_TIME);
    LogComponentEnableAll(LOG_PREFIX_NODE);

    LogComponentEnable("CameraSystem",                 LOG_LEVEL_INFO);
    LogComponentEnable("IntegratedSurveillanceSystem", LOG_LEVEL_INFO);
    LogComponentEnable("EnergyEfficientSystem",        LOG_LEVEL_INFO);
    LogComponentEnable("CircuitBreakerGateway",        LOG_LEVEL_INFO);

    std::map<int, std::vector<CameraConfig>> cameras_config = SimulationConfig::load_camera_scenarios(cameras_csv);
    std::map<int, std::vector<IssConfig>> iss_config = SimulationConfig::load_iss_scenarios(iss_csv);
    std::map<int, std::vector<EesConfig>> ees_config = SimulationConfig::load_ees_scenarios(ees_csv);
    std::map<int, std::vector<CircuitBreakerConfig>> cb_config = SimulationConfig::load_circuit_breaker_scenarios(cb_csv);

    // Calcula as combinações entre câmeras, ISS, CB (no gateway) e EES.
    std::vector<ScenarioCombination> combinations = SimulationConfig::combine_scenarios(cameras_config, iss_config, cb_config, ees_config);
    NS_LOG_UNCOND("Combinações possíveis: " << combinations.size());

    std::ofstream results(results_csv);
    results << "cenario_cameras,cenario_iss,cenario_cb,cenario_ees,fallback," << SimulationMetrics::csv_header() << "\n";

    for (int i = 0; i < (int) combinations.size(); i++){
        const ScenarioCombination& combination = combinations[i];

        auto cameras_it = cameras_config.find(combination.camera_scenario);
        auto iss_it = iss_config.find(combination.iss_scenario);
        auto cb_it = cb_config.find(combination.cb_scenario);
        auto ees_it = ees_config.find(combination.ees_scenario);

        NS_LOG_UNCOND("Combinação " << i << ": câmeras=" << combination.camera_scenario << " ISS=" << combination.iss_scenario
                      << " CB=" << combination.cb_scenario << " EES=" << combination.ees_scenario);
        SimulationMetrics metrics;
        execute(i, cameras_it->second, iss_it->second.front(), ees_it->second.front(), cb_it->second.front(), metrics);

        results << combination.camera_scenario << "," << combination.iss_scenario << "," << combination.cb_scenario << ","
                << combination.ees_scenario << "," << cb_it->second.front().fallback << "," << metrics.csv_row() << std::endl;
    }

    return 0;
}
