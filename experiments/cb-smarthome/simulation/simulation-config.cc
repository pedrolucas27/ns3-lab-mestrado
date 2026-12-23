#include "simulation-config.h"

#include "dataset-loader.h"

#include <stdexcept>

namespace ns3 {

std::vector<CameraConfig> SimulationConfig::load_camera_configs(const std::string& path) {
    std::vector<CameraConfig> configs;
    for (const CsvRow& row : read_csv(path)) {
        CameraConfig c;
        c.scenario_index          = get_int(row, "scenario_index", path);
        c.camera_id               = get_field(row, "camera_id", path);
        c.initial_energy          = get_double(row, "initial_energy", path);
        c.energy_capacity         = get_double(row, "energy_capacity", path);
        c.energy_per_capture      = get_double(row, "energy_per_capture", path);
        c.energy_per_transmission = get_double(row, "energy_per_transmission", path);
        c.min_energy_threshold    = get_double(row, "min_energy_threshold", path);
        c.harvest_value           = get_double(row, "harvest_value", path);
        c.harvest_interval        = get_double(row, "harvest_interval", path);
        c.recording_interval      = get_double(row, "recording_interval", path);
        configs.push_back(c);
    }
    return configs;
}

std::map<int, std::vector<CameraConfig>> SimulationConfig::load_camera_scenarios(const std::string& path) {
    std::map<int, std::vector<CameraConfig>> scenarios;
    for (const CameraConfig& camera : load_camera_configs(path)) {
        scenarios[camera.scenario_index].push_back(camera);
    }
    return scenarios;
}

std::vector<IssConfig> SimulationConfig::load_iss_configs(const std::string& path) {
    std::vector<IssConfig> configs;
    for (const CsvRow& row : read_csv(path)) {
        IssConfig c;
        c.scenario_index = get_int(row, "scenario_index", path);
        c.camera_timeout  = get_double(row, "camera_timeout", path);
        c.gateway_timeout = get_double(row, "gateway_timeout", path);
        if (c.gateway_timeout <= 0) {
            throw std::runtime_error("gateway_timeout deve ser positivo em " + path);
        }
        configs.push_back(c);
    }
    return configs;
}

std::map<int, std::vector<IssConfig>> SimulationConfig::load_iss_scenarios(const std::string& path) {
    std::map<int, std::vector<IssConfig>> scenarios;
    for (const IssConfig& iss : load_iss_configs(path)) {
        scenarios[iss.scenario_index].push_back(iss);
    }
    return scenarios;
}

std::vector<EesConfig> SimulationConfig::load_ees_configs(const std::string& path) {
    std::vector<EesConfig> configs;
    for (const CsvRow& row : read_csv(path)) {
        EesConfig c;
        c.scenario_index   = get_int(row, "scenario_index", path);
        c.requests_total   = get_int(row, "requests_total", path);
        c.request_interval = get_double(row, "request_interval", path);
        configs.push_back(c);
    }
    return configs;
}

std::map<int, std::vector<EesConfig>> SimulationConfig::load_ees_scenarios(const std::string& path) {
    std::map<int, std::vector<EesConfig>> scenarios;
    for (const EesConfig& ees : load_ees_configs(path)) {
        scenarios[ees.scenario_index].push_back(ees);
    }
    return scenarios;
}

std::vector<CircuitBreakerConfig> SimulationConfig::load_circuit_breaker_configs(const std::string& path) {
    std::vector<CircuitBreakerConfig> configs;
    for (const CsvRow& row : read_csv(path)) {
        CircuitBreakerConfig c;
        c.scenario_index               = get_int(row, "scenario_index", path);
        c.open_state_duration          = get_double(row, "open_state_duration", path);
        c.window_duration              = get_double(row, "window_duration", path);
        c.failure_rate_threshold       = get_double(row, "failure_rate_threshold", path);
        c.minimum_number_of_calls      = get_int(row, "minimum_number_of_calls", path);
        c.permitted_calls_in_half_open = get_int(row, "permitted_calls_in_half_open", path);
        c.fallback                     = get_field(row, "fallback", path);
        if (c.fallback != "fail_fast" && c.fallback != "masking") {
            throw std::runtime_error("Fallback inválido '" + c.fallback + "' em " + path);
        }
        configs.push_back(c);
    }
    return configs;
}

std::map<int, std::vector<CircuitBreakerConfig>> SimulationConfig::load_circuit_breaker_scenarios(const std::string& path) {
    std::map<int, std::vector<CircuitBreakerConfig>> scenarios;
    for (const CircuitBreakerConfig& cb : load_circuit_breaker_configs(path)) {
        scenarios[cb.scenario_index].push_back(cb);
    }
    return scenarios;
}

std::vector<ScenarioCombination> SimulationConfig::combine_scenarios(
    const std::map<int, std::vector<CameraConfig>>& cameras,
    const std::map<int, std::vector<IssConfig>>& iss,
    const std::map<int, std::vector<EesConfig>>& ees
) {
    std::vector<ScenarioCombination> combinations;
    combinations.reserve(cameras.size() * iss.size() * ees.size());
    for (const auto& [camera_scenario, cameras_config] : cameras) {
        for (const auto& [iss_scenario, iss_config] : iss) {
            for (const auto& [ees_scenario, ees_config] : ees) {
                combinations.push_back({camera_scenario, iss_scenario, ees_scenario});
            }
        }
    }
    return combinations;
}

std::vector<ScenarioCombination> SimulationConfig::combine_scenarios(
    const std::map<int, std::vector<CameraConfig>>& cameras,
    const std::map<int, std::vector<IssConfig>>& iss,
    const std::map<int, std::vector<CircuitBreakerConfig>>& circuit_breakers,
    const std::map<int, std::vector<EesConfig>>& ees
) {
    std::vector<ScenarioCombination> combinations;
    combinations.reserve(cameras.size() * iss.size() * circuit_breakers.size() * ees.size());
    for (const auto& [camera_scenario, cameras_config] : cameras) {
        for (const auto& [iss_scenario, iss_config] : iss) {
            for (const auto& [cb_scenario, cb_config] : circuit_breakers) {
                for (const auto& [ees_scenario, ees_config] : ees) {
                    combinations.push_back({camera_scenario, iss_scenario, ees_scenario, cb_scenario});
                }
            }
        }
    }
    return combinations;
}

} // namespace ns3
