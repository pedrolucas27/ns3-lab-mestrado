#include "ns3/core-module.h"

#include "simulation/scenarios.h"
#include "simulation/simulation-config.h"

#include <fstream>

using namespace ns3;

int main() {
    const std::string base = "../experiments/cb-smarthome/";

    auto cameras = SimulationConfig::load_camera_scenarios(base + "datasets/cameras.csv");
    auto iss     = SimulationConfig::load_iss_scenarios(base + "datasets/iss.csv");
    auto ees     = SimulationConfig::load_ees_scenarios(base + "datasets/ees.csv");
    auto cb      = SimulationConfig::load_circuit_breaker_scenarios(base + "datasets/circuit-breaker.csv");

    std::ofstream results(base + "results.csv");
    results << "cenario,cenario_cameras,cenario_iss,cenario_cb,cenario_ees,fallback,"
            << SimulationMetrics::csv_header() << "\n";

    // Cenário 1: sem CB.
    auto cenarios_sem_cb = SimulationConfig::combine_scenarios(cameras, iss, ees);
    for (int i = 0; i < (int) cenarios_sem_cb.size(); i++){
        const ScenarioCombination& combination = cenarios_sem_cb[i];

        auto cameras_it = cameras.find(combination.camera_scenario);
        auto iss_it = iss.find(combination.iss_scenario);
        auto ees_it = ees.find(combination.ees_scenario);

        SimulationMetrics metrics;
        execute_sem_cb(cameras_it->second, iss_it->second.front(), ees_it->second.front(), metrics);

        results << "sem_cb," << combination.camera_scenario << "," << combination.iss_scenario << ",," << combination.ees_scenario << ",,"
                << metrics.csv_row() << std::endl;
    }

    // Cenário 2 e 3: CB no gateway.
    auto cenarios_gateway_cb = SimulationConfig::combine_scenarios(cameras, iss, cb, ees);
    for (int i = 0; i < (int) cenarios_gateway_cb.size(); i++){
        const ScenarioCombination& combination = cenarios_gateway_cb[i];

        auto cameras_it = cameras.find(combination.camera_scenario);
        auto iss_it = iss.find(combination.iss_scenario);
        auto cb_it = cb.find(combination.cb_scenario);
        auto ees_it = ees.find(combination.ees_scenario);

        SimulationMetrics metrics;
        execute_gateway_cb(cameras_it->second, iss_it->second.front(), ees_it->second.front(), cb_it->second.front(), metrics);

        results << "gateway_cb," << combination.camera_scenario << "," << combination.iss_scenario << "," << combination.cb_scenario << "," << combination.ees_scenario << ","
                << cb_it->second.front().fallback << "," << metrics.csv_row() << std::endl;
    }

    // Cenário 4 e 5: CB no ISS.
    auto cenarios_iss_cb = SimulationConfig::combine_scenarios(cameras, iss, cb, ees);
    for (int i = 0; i < (int) cenarios_iss_cb.size(); i++){
        const ScenarioCombination& combination = cenarios_iss_cb[i];

        auto cameras_it = cameras.find(combination.camera_scenario);
        auto iss_it = iss.find(combination.iss_scenario);
        auto cb_it = cb.find(combination.cb_scenario);
        auto ees_it = ees.find(combination.ees_scenario);

        SimulationMetrics metrics;
        execute_iss_cb(cameras_it->second, iss_it->second.front(), ees_it->second.front(), cb_it->second.front(), metrics);

        results << "iss_cb," << combination.camera_scenario << "," << combination.iss_scenario << "," << combination.cb_scenario << "," << combination.ees_scenario << ","
                << cb_it->second.front().fallback << "," << metrics.csv_row() << std::endl;
    }

    return 0;
}