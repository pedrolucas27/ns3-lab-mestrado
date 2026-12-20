#ifndef SIMULATION_CONFIG_H
#define SIMULATION_CONFIG_H

#include <map>
#include <string>
#include <vector>

namespace ns3 {

// Parâmetros de uma câmera (linha de cameras.csv).
struct CameraConfig {
    int scenario_index;             // Cenário da linha
    std::string camera_id;
    std::string location;
    double initial_energy;          // Energia inicial do buffer (J)
    double energy_capacity;         // Capacidade máxima do buffer (J)
    double energy_per_capture;      // Energia gasta por captura (J)
    double energy_per_transmission; // Energia gasta por transmissão (J)
    double min_energy_threshold;    // Carga mínima para responder (J)
    double harvest_value;           // Energia colhida por ciclo (J)
    double harvest_interval;        // Intervalo entre colheitas (s)
    double recording_interval;      // Intervalo da gravação local (s)
};

// Parâmetros do ISS (linha de iss.csv).
struct IssConfig {
    int scenario_index;             // Cenário da linha
    double camera_timeout;          // Timeout por câmera (s)
};

// Parâmetros do EES (linha de ees.csv).
struct EesConfig {
    int scenario_index;             // Cenário da linha
    int requests_total;             // Total de requisições ao ISS
    double request_interval;        // Intervalo entre requisições (s)
};

// Parâmetros do circuit breaker (linha de circuit-breaker.csv).
struct CircuitBreakerConfig {
    int scenario_index;                 // Cenário da linha
    double open_state_duration;         // Tempo em OPEN (s)
    double window_duration;             // Janela de contagem de falhas (s)
    double failure_rate_threshold;      // Taxa de falha que abre o circuito (0 a 1)
    int minimum_number_of_calls;        // Chamadas mínimas para abrir
    int permitted_calls_in_half_open;   // Sondagens em HALF_OPEN
    std::string fallback;               // "fail_fast" ou "masking"
};

// Combinação de cenários de câmeras, ISS e EES.
struct ScenarioCombination {
    int camera_scenario;            // scenario_index em cameras.csv
    int iss_scenario;               // scenario_index em iss.csv
    int ees_scenario;               // scenario_index em ees.csv
    int cb_scenario = -1;           // scenario_index em circuit-breaker.csv (-1 = sem CB)
};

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
