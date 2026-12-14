#include "ns3/core-module.h"
#include "ns3/network-module.h"
#include "ns3/internet-module.h"
#include "ns3/csma-module.h"

#include "models/camera-system.h"
#include "models/integrated-surveillance-system.h"
#include "models/energy-efficient-system.h"
#include "models/appliance.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("SmartHomeExperiment");

Ptr<EnergyBuffer> create_energy_buffer(double initial_energy, double capacity) {
    return Create<EnergyBuffer>(initial_energy, capacity);
}

Ptr<CameraSystem> create_camera_system(
    std::string camera_id,
    std::string location,
    Ptr<Node> node,
    Ptr<EnergyBuffer> energy_buffer,
    double energy_per_capture,
    double energy_per_transmission,
    double min_energy_threshold,
    double harvest_value,
    double harvest_interval,
    double recording_interval
) {
    return Create<CameraSystem>(
        camera_id,
        location,
        node,
        energy_buffer,
        energy_per_capture,
        energy_per_transmission,
        min_energy_threshold,
        harvest_value,
        harvest_interval,
        recording_interval
    );
}


int main(int argc, char *argv[])
{
    LogComponentEnableAll(LOG_PREFIX_TIME);
    LogComponentEnableAll(LOG_PREFIX_NODE);

    LogComponentEnable("CameraSystem",                 LOG_LEVEL_INFO);
    LogComponentEnable("IntegratedSurveillanceSystem", LOG_LEVEL_INFO);
    LogComponentEnable("EnergyEfficientSystem",        LOG_LEVEL_INFO);

    NodeContainer nodes;
    nodes.Create(5); // 0-2: CS, 3: ISS, 4: EES

    CsmaHelper csma;
    csma.SetChannelAttribute("DataRate", StringValue("100Mbps"));
    csma.SetChannelAttribute("Delay",    TimeValue(NanoSeconds(1000)));
    NetDeviceContainer devices = csma.Install(nodes);

    InternetStackHelper stack;
    stack.Install(nodes);

    Ipv4AddressHelper address;
    address.SetBase("10.1.1.0", "255.255.255.0");
    address.Assign(devices);

    Ptr<EnergyBuffer> eb1 = create_energy_buffer(100.0, 100.0);
    Ptr<EnergyBuffer> eb2 = create_energy_buffer(90.0, 100.0);
    Ptr<EnergyBuffer> eb3 = create_energy_buffer(80.0, 100.0);

    Ptr<CameraSystem> cs1 = create_camera_system("CS#1", "sala", nodes.Get(0), eb1, 5.0, 10.0, 30.0, 5.0, 10.0, 30.0);
    Ptr<CameraSystem> cs2 = create_camera_system("CS#2", "cozinha", nodes.Get(1), eb2, 5.0, 10.0, 30.0, 5.0, 10.0, 30.0);
    Ptr<CameraSystem> cs3 = create_camera_system("CS#3", "quarto", nodes.Get(2), eb3, 5.0, 10.0, 30.0, 5.0, 10.0, 30.0);
    std::vector<Ptr<CameraSystem>> camera_systems {cs1, cs2, cs3};

    Ptr<IntegratedSurveillanceSystem> iss = Create<IntegratedSurveillanceSystem>(nodes.Get(3), camera_systems, 5.0);
    
    Appliance app1("luz_sala", "sala", 10.0, false);
    Appliance app2("luz_cozinha", "cozinha", 10.0, true);
    Appliance app3("luz_quarto", "quarto", 10.0, true);
    std::vector<Appliance> appliances {app1, app2, app3};

    Ptr<EnergyEfficientSystem> ees = Create<EnergyEfficientSystem>(nodes.Get(4), iss, appliances, 1000, 1.0);
    
    for (auto& camera : camera_systems){
        Simulator::Schedule(Seconds(0.0), &CameraSystem::start, camera);
    }
    Simulator::Schedule(Seconds(0.5), &IntegratedSurveillanceSystem::start, iss);
    Simulator::Schedule(Seconds(5.0), &EnergyEfficientSystem::start, ees);

    Simulator::Run();

    for (auto& camera : camera_systems){
        camera->stop();
    }
    iss->stop();
    ees->stop();

    Simulator::Destroy();
    
    return 0;
}