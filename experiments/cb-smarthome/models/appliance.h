#ifndef APPLIANCE_H
#define APPLIANCE_H

#include <string>

namespace ns3 {

// Classe que representa um aparelho doméstico inteligente que consome energia quando ativo/ligado.
class Appliance {
private:
    std::string m_name;       // Nome do aparelho
    std::string m_location;   // Localização do aparelho
    double m_power_on;        // Potência quando ativo (W)
    bool m_active;            // Estado do aparelho (ativo ou inativo)

public:
    Appliance(std::string name,
              std::string location,
              double power_on,
              bool active): 
              m_name(name), 
              m_location(location), 
              m_power_on(power_on), 
              m_active(active) {}

    double get_power_on(){              // Retorna a potência quando ativo (W)
        return m_power_on;
    }

    bool is_active(){                   // Retorna true se o aparelho estiver ativo, false caso contrário
        return m_active; 
    }
    
    std::string get_location(){         // Retorna a localização do aparelho
        return m_location; 
    }

    void set_active(bool active){       // Define o estado do aparelho (ativo ou inativo)
        m_active = active; 
    }
};
}

#endif // APPLIANCE_H