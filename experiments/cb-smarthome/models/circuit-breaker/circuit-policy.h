#ifndef CIRCUIT_POLICY_H
#define CIRCUIT_POLICY_H

#include "ns3/nstime.h"

#include <string>

namespace ns3{

enum class CircuitBreakerState {
    CLOSED,   
    OPEN,     
    HALF_OPEN 
};

// Resultado de uma chamada individual.
enum class CallOutcome {
    SUCCESS,
    FAILURE
};

std::string state_name(CircuitBreakerState state);

// Máquina de estado que faz a gestão do circuito.
class CircuitPolicy{
  public:
    CircuitPolicy(
        Time open_state_duration,         
        Time window_duration,             
        double failure_rate_threshold,    
        int minimum_number_of_calls,      
        int permitted_calls_in_half_open
    );

    /// Decide se a chamada pode sair. Pode transitar OPEN -> HALF_OPEN.
    bool allow_request();

    /// Informa o desfecho de uma chamada que saiu. Pode abrir ou fechar o circuito.
    void record_result(CallOutcome outcome);

    CircuitBreakerState state() const;

  private:
    void reset_window();
    void open();
    void close();
    void half_open();

    CircuitBreakerState m_state;        // Estado atual do circuito.
    Time m_open_state_duration;         // Tempo que o circuito permanece aberto antes de sondar.
    Time m_window_duration;             // Duração da janela de observação de falhas.
    Time m_window_start;                // Instante em que a janela corrente começou.
    Time m_open_at;                     // Instante em que o circuito abriu pela última vez.
    int m_total_calls;                  // Chamadas computadas na janela corrente.
    int m_failed_calls;                 // Quantas dessas chamadas falharam.
    double m_failure_rate_threshold;    // Fração de falhas acima da qual o circuito abre (0..1).
    int m_minimum_number_of_calls;      // Mínimo de chamadas na janela antes de avaliar o limiar.
    int m_permitted_calls_in_half_open; // Sondagens permitidas por passagem em HALF_OPEN.
    int m_permitted_calls_used;         // Sondagens já consumidas na passagem corrente.
};

} // namespace ns3

#endif // CIRCUIT_POLICY_H
