#ifndef SIMULATION_CONFIG_H
#define SIMULATION_CONFIG_H

#include "../models/types.h"

#include <map>
#include <string>
#include <vector>

namespace ns3 {

// Leitura dos datasets da simulação.
class SimulationConfig {
public:
    // Lê as câmeras do CSV.
    static std::vector<CameraConfig> load_camera_configs(const std::string& path);

    // Agrupa as câmeras por scenario_index.
    static std::map<int, std::vector<CameraConfig>> load_camera_scenarios(const std::string& path);

    // Lê os ISSs do CSV.
    static std::vector<IssConfig> load_iss_configs(const std::string& path);

    // Agrupa os ISSs por scenario_index.
    static std::map<int, std::vector<IssConfig>> load_iss_scenarios(const std::string& path);

    // Lê os EESs do CSV.
    static std::vector<EesConfig> load_ees_configs(const std::string& path);

    // Agrupa os EESs por scenario_index.
    static std::map<int, std::vector<EesConfig>> load_ees_scenarios(const std::string& path);

    // Lê os circuit breakers do CSV.
    static std::vector<CircuitBreakerConfig> load_circuit_breaker_configs(const std::string& path);

    // Agrupa os circuit breakers por scenario_index.
    static std::map<int, std::vector<CircuitBreakerConfig>> load_circuit_breaker_scenarios(const std::string& path);

    // Gera o produto cartesiano entre os cenários dos três componentes.
    static std::vector<ScenarioCombination> combine_scenarios(
        const std::map<int, std::vector<CameraConfig>>& cameras,
        const std::map<int, std::vector<IssConfig>>& iss,
        const std::map<int, std::vector<EesConfig>>& ees
    );

    // Gera o produto cartesiano incluindo o CB do ISS (cada ISS combinado com cada CB).
    static std::vector<ScenarioCombination> combine_scenarios(
        const std::map<int, std::vector<CameraConfig>>& cameras,
        const std::map<int, std::vector<IssConfig>>& iss,
        const std::map<int, std::vector<CircuitBreakerConfig>>& circuit_breakers,
        const std::map<int, std::vector<EesConfig>>& ees
    );
};

} // namespace ns3

#endif // SIMULATION_CONFIG_H
