#include "ns3/core-module.h"

#include "simulation/scenarios.h"
#include "simulation/simulation-config.h"

#include <fstream>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <map>
#include <set>
#include <string>
#include <vector>

using namespace ns3;

using Clock = std::chrono::steady_clock;

static double elapsed_minutes(Clock::time_point start) {
    return std::chrono::duration<double, std::ratio<60>>(Clock::now() - start).count();
}

// OFAT: mantém o ponto base (tudo 0) e as combinações com um único fator alterado.
static bool is_ofat(const ScenarioCombination& c, bool varies_cb = false) {
    return (c.camera_scenario != 0) + (c.iss_scenario != 0) + (c.ees_scenario != 0) + varies_cb <= 1;
}

// O fallback é fixo em cada OFAT: o primeiro cenário de CB de cada tipo é o ponto base dele.
static std::set<int> cb_base_scenarios(const std::map<int, std::vector<CircuitBreakerConfig>>& cb) {
    std::set<int> bases;
    std::set<std::string> fallbacks;
    for (const auto& [scenario, config] : cb) {
        if (fallbacks.insert(config.front().fallback).second) bases.insert(scenario);
    }
    return bases;
}

// O gateway_timeout só é usado com o CB no gateway; nos demais cenários, variá-lo repete o ponto base.
static bool varies_gateway_timeout(const IssConfig& config, const IssConfig& base) {
    return config.gateway_timeout != base.gateway_timeout;
}

int main() {
    const auto total_start = Clock::now();
    std::cout << std::fixed << std::setprecision(2);

    const std::string BASE = "../experiments/cb-smarthome/";

    auto cameras = SimulationConfig::load_camera_scenarios(BASE + "analises/ofat/datasets/cameras.csv");
    auto iss     = SimulationConfig::load_iss_scenarios(BASE + "analises/ofat/datasets/iss.csv");
    auto ees     = SimulationConfig::load_ees_scenarios(BASE + "analises/ofat/datasets/ees.csv");
    auto cb      = SimulationConfig::load_circuit_breaker_scenarios(BASE + "analises/ofat/datasets/circuit-breaker.csv");
    const auto cb_bases = cb_base_scenarios(cb);

    std::ofstream results(BASE + "analises/ofat/results/results-ofat.csv");
    results << "cenario,cenario_cameras,cenario_iss,cenario_cb,cenario_ees,fallback,"
            << SimulationMetrics::csv_header() << "\n";

    // Cenário 1: sem CB.
    auto cenarios_sem_cb = SimulationConfig::combine_scenarios(cameras, iss, ees);
    for (int i = 0; i < (int) cenarios_sem_cb.size(); i++){
        const ScenarioCombination& combination = cenarios_sem_cb[i];
        if (!is_ofat(combination)) continue;

        auto cameras_it = cameras.find(combination.camera_scenario);
        auto iss_it = iss.find(combination.iss_scenario);
        auto ees_it = ees.find(combination.ees_scenario);

        if (varies_gateway_timeout(iss_it->second.front(), iss.at(0).front())) continue;

        SimulationMetrics metrics;
        execute_sem_cb(cameras_it->second, iss_it->second.front(), ees_it->second.front(), metrics);

        results << "sem_cb," << combination.camera_scenario << "," << combination.iss_scenario << ",," << combination.ees_scenario << ",,"
                << metrics.csv_row() << std::endl;
    }

    // Cenário 2 e 3: CB no gateway.
    auto cenarios_gateway_cb = SimulationConfig::combine_scenarios(cameras, iss, cb, ees);
    for (int i = 0; i < (int) cenarios_gateway_cb.size(); i++){
        const ScenarioCombination& combination = cenarios_gateway_cb[i];
        if (!is_ofat(combination, !cb_bases.count(combination.cb_scenario))) continue;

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
        if (!is_ofat(combination, !cb_bases.count(combination.cb_scenario))) continue;

        auto cameras_it = cameras.find(combination.camera_scenario);
        auto iss_it = iss.find(combination.iss_scenario);
        auto cb_it = cb.find(combination.cb_scenario);
        auto ees_it = ees.find(combination.ees_scenario);

        if (varies_gateway_timeout(iss_it->second.front(), iss.at(0).front())) continue;

        SimulationMetrics metrics;
        execute_iss_cb(cameras_it->second, iss_it->second.front(), ees_it->second.front(), cb_it->second.front(), metrics);

        results << "iss_cb," << combination.camera_scenario << "," << combination.iss_scenario << "," << combination.cb_scenario << "," << combination.ees_scenario << ","
                << cb_it->second.front().fallback << "," << metrics.csv_row() << std::endl;
    }

    std::cout << "Tempo total: " << elapsed_minutes(total_start) << " min" << std::endl;

    return 0;
}
