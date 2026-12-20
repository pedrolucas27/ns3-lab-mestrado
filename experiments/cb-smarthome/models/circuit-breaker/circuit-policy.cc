#include "circuit-policy.h"

#include "ns3/simulator.h"

namespace ns3
{

std::string
state_name(CircuitBreakerState state)
{
    switch (state)
    {
    case CircuitBreakerState::CLOSED:
        return "CLOSED";
    case CircuitBreakerState::OPEN:
        return "OPEN";
    case CircuitBreakerState::HALF_OPEN:
        return "HALF_OPEN";
    }
    return "UNKNOWN";
}

CircuitPolicy::CircuitPolicy(Time open_state_duration,
                             Time window_duration,
                             double failure_rate_threshold,
                             int minimum_number_of_calls,
                             int permitted_calls_in_half_open)
    : m_state(CircuitBreakerState::CLOSED),
      m_open_state_duration(open_state_duration),
      m_window_duration(window_duration),
      m_window_start(Simulator::Now()),
      m_open_at(Seconds(0)),
      m_total_calls(0),
      m_failed_calls(0),
      m_failure_rate_threshold(failure_rate_threshold),
      m_minimum_number_of_calls(minimum_number_of_calls),
      m_permitted_calls_in_half_open(permitted_calls_in_half_open),
      m_permitted_calls_used(0)
{
}

bool
CircuitPolicy::allow_request()
{
    if (m_state == CircuitBreakerState::OPEN)
    {
        if (Simulator::Now() - m_open_at < m_open_state_duration)
        {
            return false;
        }
        half_open();
    }

    if (m_state == CircuitBreakerState::HALF_OPEN)
    {
        if (m_permitted_calls_used >= m_permitted_calls_in_half_open)
        {
            return false;
        }
        m_permitted_calls_used++;
    }

    return true;
}

void
CircuitPolicy::record_result(CallOutcome outcome)
{
    if (m_state == CircuitBreakerState::OPEN)
    {
        return; // Resultado de uma chamada anterior à abertura do circuito.
    }

    if (m_state == CircuitBreakerState::CLOSED &&
        Simulator::Now() - m_window_start >= m_window_duration)
    {
        reset_window();
    }

    m_total_calls++;
    if (outcome == CallOutcome::FAILURE)
    {
        m_failed_calls++;
    }

    const double failure_rate =
        static_cast<double>(m_failed_calls) / m_total_calls; // Taxa na janela.

    if (m_state == CircuitBreakerState::HALF_OPEN)
    {
        if (m_total_calls >= m_permitted_calls_in_half_open)
        {
            if (failure_rate > m_failure_rate_threshold)
            {
                open();
            }
            else
            {
                close();
            }
        }
        return;
    }

    if (m_total_calls >= m_minimum_number_of_calls && failure_rate > m_failure_rate_threshold)
    {
        open();
    }
}

CircuitBreakerState
CircuitPolicy::state() const
{
    return m_state;
}

void
CircuitPolicy::reset_window()
{
    m_total_calls = 0;
    m_failed_calls = 0;
    m_window_start = Simulator::Now();
}

void
CircuitPolicy::open()
{
    m_state = CircuitBreakerState::OPEN;
    m_open_at = Simulator::Now();
}

void
CircuitPolicy::close()
{
    m_state = CircuitBreakerState::CLOSED;
    reset_window();
}

void
CircuitPolicy::half_open()
{
    m_state = CircuitBreakerState::HALF_OPEN;
    reset_window();
    m_permitted_calls_used = 0;
}

} // namespace ns3
