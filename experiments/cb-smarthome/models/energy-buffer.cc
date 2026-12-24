#include "energy-buffer.h"

#include <algorithm>

namespace ns3{

EnergyBuffer::EnergyBuffer(double initial_energy, double capacity)
    : energy_amount(std::min(initial_energy, capacity)),
      max_energy(capacity)
{
}

bool EnergyBuffer::consume_energy(double amount)
{
    if (energy_amount >= amount)
    {
        energy_amount -= amount;
        return true;
    }
    return false;
}

void EnergyBuffer::recharge(double amount)
{
    energy_amount += amount;
    if (energy_amount > max_energy)
    {
        energy_amount = max_energy;
    }
}

double EnergyBuffer::get_energy_amount() const
{
    return energy_amount;
}

double EnergyBuffer::get_max_energy_amount() const
{
    return max_energy;
}

} // namespace ns3
