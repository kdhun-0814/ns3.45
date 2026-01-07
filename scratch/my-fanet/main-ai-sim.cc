/* scratch/my-fanet/main-ai-sim.cc */

// [1] Standard Library (MUST be first)
#include <cstdlib>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <memory>
#include <new>
#include <string>
#include <vector>

// [2] NS-3 Core Modules
#include "ns3/aodv-helper.h"
#include "ns3/core-module.h"
#include "ns3/internet-module.h"
#include "ns3/ipv4-flow-classifier.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/traffic-control-helper.h"
#include "ns3/wifi-module.h"

// [3] User Custom Headers (MUST be last)
#include "fanet-queue-disc.h"
#include "fanet-stats.h"
#include "my-packet-tag.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("MainAiSim");

// -----------------------------------------------------------------------------
// FanetSinkApp
// -----------------------------------------------------------------------------
class FanetSinkApp : public Application
{
  public:
    FanetSinkApp()
        : m_socket(0),
          m_port(0)
    {
    }

    virtual ~FanetSinkApp()
    {
        m_socket = 0;
    }

    void Setup(Ptr<Socket> socket, uint16_t port)
    {
        m_socket = socket;
        m_port = port;
    }

  private:
    virtual void StartApplication(void)
    {
        m_socket->Bind(InetSocketAddress(Ipv4Address::GetAny(), m_port));
        m_socket->SetRecvCallback(MakeCallback(&FanetSinkApp::HandleRead, this));
    }

    virtual void StopApplication(void)
    {
        if (m_socket)
        {
            m_socket->Close();
            m_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
        }
    }

    void HandleRead(Ptr<Socket> socket)
    {
        Ptr<Packet> packet;
        Address from;
        while ((packet = socket->RecvFrom(from)))
        {
            MyPacketTag tag;
            if (packet->PeekPacketTag(tag))
            {
                Time now = Simulator::Now();
                Time delay = now - tag.GetCreationTime();
                FanetStats::Get().IncRx(tag.GetDataType(), tag.GetTrafficClass(), delay);
            }
        }
    }

    Ptr<Socket> m_socket;
    uint16_t m_port;
};

// -----------------------------------------------------------------------------
// FanetSenderApp
// -----------------------------------------------------------------------------
class FanetSenderApp : public Application
{
  public:
    FanetSenderApp()
        : m_socket(0),
          m_peer(),
          m_eventStartTime(Seconds(0)),
          m_sendEvent(),
          m_running(false)
    {
    }

    virtual ~FanetSenderApp()
    {
        m_socket = 0;
    }

    void Setup(Ptr<Socket> socket, Address peer, Time eventStartTime)
    {
        m_socket = socket;
        m_peer = peer;
        m_eventStartTime = eventStartTime;
    }

  private:
    virtual void StartApplication(void)
    {
        m_running = true;
        m_socket->Bind();
        m_socket->Connect(m_peer);

        // Schedule all 3 types
        Simulator::Schedule(m_eventStartTime,
                            &FanetSenderApp::ScheduleNextPacket,
                            this,
                            0); // Scalar
        Simulator::Schedule(m_eventStartTime,
                            &FanetSenderApp::ScheduleNextPacket,
                            this,
                            1); // Voice
        Simulator::Schedule(m_eventStartTime,
                            &FanetSenderApp::ScheduleNextPacket,
                            this,
                            2); // Image
    }

    virtual void StopApplication(void)
    {
        m_running = false;
        if (m_socket)
        {
            m_socket->Close();
        }
    }

    // Assign Priority based on Probability
    // Low (10-20%?): Priority 6-8 (User said "Low ones 20%")
    // High (5%?): Priority 1-2 (User said "High ones 5%")
    // Middle: Remaining
    uint8_t AssignPriority()
    {
        int r = rand() % 100;
        if (r < 20)
        {
            return 1; // High (20%)
        }
        if (r < 30)
        {
            return 2;
        }
        if (r < 40)
        {
            return 3;
        }
        if (r < 50)
        {
            return 4;
        }
        if (r < 60)
        {
            return 5;
        }
        if (r < 70)
        {
            return 6;
        }
        if (r < 80)
        {
            return 7;
        }
        return 8; // Low
    }

    void ScheduleNextPacket(uint8_t dataType)
    {
        if (!m_running)
        {
            return;
        }

        SendPacket(dataType);

        // Schedule next
        Time interval;
        if (dataType == 0)
        {
            interval = Seconds(5.0); // [Realistic] Scalar: 0.2Hz (5s)
        }
        else if (dataType == 1)
        {
            interval = Seconds(2.0); // [Realistic] Voice: 0.5Hz (2s)
        }
        else
        {
            interval = Seconds(8.0); // [Realistic] Image: 0.125Hz (8s)
        }

        Simulator::Schedule(interval, &FanetSenderApp::ScheduleNextPacket, this, dataType);
    }

    void SendPacket(uint8_t dataType)
    {
        uint32_t packetSize;
        Time Tmax;

        if (dataType == 0) // Scalar
        {
            packetSize = 128; // [Fixed] Realistic Small Packet
            Tmax = MilliSeconds(1000);
        }
        else if (dataType == 1) // Voice
        {
            packetSize = 512; // [Fixed] Realistic Medium Packet
            Tmax = MilliSeconds(500);
        }
        else // Image
        {
            packetSize = 1400; // [Fixed] Realistic Large Packet (MTU)
            Tmax = MilliSeconds(2000);
        }

        uint8_t priority = AssignPriority();

        // Deadline Logic
        Time Tmin = MilliSeconds(20);
        // Penalty = (Priority - 1) / 7.0
        // P1 -> 0, P8 -> 1.
        double penalty = (priority - 1) / 7.0;
        Time deadline = Simulator::Now() + Tmin + Tmax * (1.0 - penalty);

        Ptr<Packet> packet = Create<Packet>(packetSize);
        MyPacketTag tag;
        tag.SetDataType(dataType);
        tag.SetTrafficClass(priority);
        tag.SetCreationTime(Simulator::Now());
        tag.SetDeadline(deadline);
        // Set other dummy values
        tag.SetSensorValue(0.0);
        tag.SetEventProb(1.0);
        tag.SetHasROI(dataType == 2);

        packet->AddPacketTag(tag);
        m_socket->Send(packet);

        // Update Stats
        FanetStats::Get().IncTx(dataType, priority);
    }

    Ptr<Socket> m_socket;
    Address m_peer;
    Time m_eventStartTime;
    EventId m_sendEvent;
    bool m_running;
};

void
PrintToFile()
{
    std::ofstream reportFile("fanet_report.txt", std::ios::out | std::ios::trunc);
    if (reportFile.is_open())
    {
        reportFile << "=== FINAL REPORT (Scheduled) ===\n";
        FanetStats::Get().PrintReport(reportFile);
        reportFile.close();
        // std::cout << "[DEBUG] Report written to fanet_report.txt (Scheduled)" << std::endl;
    }
}

// OpenGym periodic notification
void
ScheduleNextStateRead(double envStepTime, Ptr<OpenGymInterface> openGym)
{
    Simulator::Schedule(Seconds(envStepTime), &ScheduleNextStateRead, envStepTime, openGym);
    openGym->NotifyCurrentState();
}

int
main(int argc, char* argv[])
{
    setenv("BOOST_INTERPROCESS_SHARED_DIR", "/home/kdhun/ns-3.45", 1);

    double simTime = 100.0;  // Increased to allow AODV convergence
    double eventStart = 1.0; // Start traffic early
    bool useAi = false;
    uint32_t heuristicQuantum = 500;

    CommandLine cmd;
    cmd.AddValue("simTime", "Simulation Time", simTime);
    cmd.AddValue("eventStart", "Event Start Time", eventStart);
    cmd.AddValue("useAi", "Use AI Quantum", useAi);
    cmd.AddValue("heuristicQuantum", "Fixed Quantum Value", heuristicQuantum);
    cmd.Parse(argc, argv);

    // Reset Stats
    FanetStats::Get().Reset();

    NodeContainer sinkNode;
    sinkNode.Create(1);
    NodeContainer relayL1;
    relayL1.Create(2);
    NodeContainer peakNode;
    peakNode.Create(3);
    NodeContainer relayL2;
    relayL2.Create(4);
    NodeContainer sourceNodes;
    sourceNodes.Create(6);

    NodeContainer allNodes;
    allNodes.Add(sinkNode);
    allNodes.Add(relayL1);
    allNodes.Add(peakNode);
    allNodes.Add(relayL2);
    allNodes.Add(sourceNodes);

    MobilityHelper mobility;
    Ptr<ListPositionAllocator> sinkPos = CreateObject<ListPositionAllocator>();
    sinkPos->Add(Vector(0.0, 0.0, 10.0));
    mobility.SetPositionAllocator(sinkPos);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(sinkNode);

    Ptr<RandomBoxPositionAllocator> l1Alloc = CreateObject<RandomBoxPositionAllocator>();
    l1Alloc->SetAttribute("X", StringValue("ns3::UniformRandomVariable[Min=100.0|Max=200.0]"));
    l1Alloc->SetAttribute("Y", StringValue("ns3::UniformRandomVariable[Min=-50.0|Max=50.0]"));
    l1Alloc->SetAttribute("Z", StringValue("ns3::UniformRandomVariable[Min=50.0|Max=150.0]"));
    mobility.SetPositionAllocator(l1Alloc);
    mobility.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                              "PositionAllocator",
                              PointerValue(l1Alloc));
    mobility.Install(relayL1);

    Ptr<RandomBoxPositionAllocator> peakAlloc = CreateObject<RandomBoxPositionAllocator>();
    peakAlloc->SetAttribute("X", StringValue("ns3::UniformRandomVariable[Min=250.0|Max=350.0]"));
    peakAlloc->SetAttribute("Y", StringValue("ns3::UniformRandomVariable[Min=-50.0|Max=50.0]"));
    peakAlloc->SetAttribute("Z", StringValue("ns3::UniformRandomVariable[Min=150.0|Max=250.0]"));
    mobility.SetPositionAllocator(peakAlloc);
    mobility.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                              "PositionAllocator",
                              PointerValue(peakAlloc));
    mobility.Install(peakNode);

    Ptr<RandomBoxPositionAllocator> l2Alloc = CreateObject<RandomBoxPositionAllocator>();
    l2Alloc->SetAttribute("X", StringValue("ns3::UniformRandomVariable[Min=400.0|Max=500.0]"));
    l2Alloc->SetAttribute("Y", StringValue("ns3::UniformRandomVariable[Min=-50.0|Max=50.0]"));
    l2Alloc->SetAttribute("Z", StringValue("ns3::UniformRandomVariable[Min=50.0|Max=150.0]"));
    mobility.SetPositionAllocator(l2Alloc);
    mobility.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                              "PositionAllocator",
                              PointerValue(l2Alloc));
    mobility.Install(relayL2);

    Ptr<RandomBoxPositionAllocator> srcAlloc = CreateObject<RandomBoxPositionAllocator>();
    srcAlloc->SetAttribute("X", StringValue("ns3::UniformRandomVariable[Min=550.0|Max=650.0]"));
    srcAlloc->SetAttribute("Y", StringValue("ns3::UniformRandomVariable[Min=-100.0|Max=100.0]"));
    srcAlloc->SetAttribute("Z", StringValue("ns3::UniformRandomVariable[Min=10.0|Max=100.0]"));
    mobility.SetPositionAllocator(srcAlloc);
    mobility.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                              "PositionAllocator",
                              PointerValue(srcAlloc));
    mobility.Install(sourceNodes);

    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211n); // [Fixed] Use 802.11n for HtMcs compatibility

    // [Fixed] Disable RTS/CTS (Threshold > MTU) and set stable DataMode
    wifi.SetRemoteStationManager("ns3::ConstantRateWifiManager",
                                 "DataMode",
                                 StringValue("HtMcs0"),
                                 "ControlMode",
                                 StringValue("HtMcs0"),
                                 "RtsCtsThreshold",
                                 StringValue("2346"));
    YansWifiChannelHelper wifiChannel;
    wifiChannel.SetPropagationDelay("ns3::ConstantSpeedPropagationDelayModel");
    wifiChannel.AddPropagationLoss("ns3::LogDistancePropagationLossModel",
                                   "Exponent",
                                   DoubleValue(2.0));
    wifiChannel.AddPropagationLoss("ns3::NakagamiPropagationLossModel");
    YansWifiPhyHelper wifiPhy;
    wifiPhy.SetErrorRateModel("ns3::NistErrorRateModel"); // [Fixed] More accurate error model
    wifiPhy.SetChannel(wifiChannel.Create());
    WifiMacHelper wifiMac;
    // [Fixed] FrameRetryLimit increased to 10 for better reliability
    wifiMac.SetType("ns3::AdhocWifiMac", "FrameRetryLimit", UintegerValue(10));

    wifiPhy.Set("TxPowerStart",
                DoubleValue(30.0)); // [Fixed] High Power (30dBm) for better reliability
    wifiPhy.Set("TxPowerEnd", DoubleValue(30.0));

    NetDeviceContainer stdDevices;
    stdDevices.Add(wifi.Install(wifiPhy, wifiMac, sinkNode));
    stdDevices.Add(wifi.Install(wifiPhy, wifiMac, sourceNodes));

    // Reverting High Power back to Standard for Symmetric Links
    // But keeping variable separated for clarity if we want to change later.
    // Ideally use same phy settings for now.
    NetDeviceContainer highPowerDevices;
    highPowerDevices.Add(wifi.Install(wifiPhy, wifiMac, relayL1));
    highPowerDevices.Add(wifi.Install(wifiPhy, wifiMac, peakNode));
    highPowerDevices.Add(wifi.Install(wifiPhy, wifiMac, relayL2));

    NetDeviceContainer allDevices;
    allDevices.Add(stdDevices);
    allDevices.Add(highPowerDevices);

    InternetStackHelper stack;
    AodvHelper aodv;
    // [Added] AODV Queue Optimization for higher PDR baseline (30-40%)
    aodv.Set("MaxQueueLen", UintegerValue(200));
    aodv.Set("MaxQueueTime", TimeValue(Seconds(10)));
    stack.SetRoutingHelper(aodv);
    stack.Install(allNodes);

    // ------------------------------------------------------------
    // OpenGym Interface Setup (if AI enabled)
    // ------------------------------------------------------------
    Ptr<OpenGymInterface> openGymInterface = nullptr;
    if (useAi)
    {
        NS_LOG_UNCOND("Setting up OpenGym Interface...");

        Ptr<FanetGymManager> gymManager = FanetGymManager::GetInstance();
        openGymInterface = CreateObject<OpenGymInterface>(5555);

        // Set all callbacks
        openGymInterface->SetGetActionSpaceCb(
            MakeCallback(&FanetGymManager::GetActionSpace, gymManager));
        openGymInterface->SetGetObservationSpaceCb(
            MakeCallback(&FanetGymManager::GetObservationSpace, gymManager));
        openGymInterface->SetGetGameOverCb(MakeCallback(&FanetGymManager::GetGameOver, gymManager));
        openGymInterface->SetGetObservationCb(
            MakeCallback(&FanetGymManager::GetObservation, gymManager));
        openGymInterface->SetGetRewardCb(MakeCallback(&FanetGymManager::GetReward, gymManager));
        openGymInterface->SetGetExtraInfoCb(
            MakeCallback(&FanetGymManager::GetExtraInfo, gymManager));
        openGymInterface->SetExecuteActionsCb(
            MakeCallback(&FanetGymManager::ExecuteActions, gymManager));

        NS_LOG_UNCOND("OpenGym Interface initialized on port 5555");
    }

    // ------------------------------------------------------------
    // Traffic Control (QueueDisc) Installation
    // ------------------------------------------------------------
    TrafficControlHelper tch;
    tch.SetRootQueueDisc("ns3::FanetQueueDisc",
                         "MaxQueueSize",
                         UintegerValue(100),
                         "UseAi",
                         BooleanValue(useAi),
                         "BaseQuantum",
                         UintegerValue(heuristicQuantum),
                         "MaxAoI",
                         TimeValue(Seconds(1.0)));
    tch.Install(allDevices);

    Ipv4AddressHelper address;
    address.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = address.Assign(allDevices);

    uint16_t port = 9;

    // Sink Application
    Ptr<FanetSinkApp> sinkApp = CreateObject<FanetSinkApp>();
    Ptr<Socket> sinkSocket = Socket::CreateSocket(sinkNode.Get(0), UdpSocketFactory::GetTypeId());
    sinkApp->Setup(sinkSocket, port);
    sinkNode.Get(0)->AddApplication(sinkApp);
    sinkApp->SetStartTime(Seconds(0.0));
    sinkApp->SetStopTime(Seconds(simTime));

    // Sender Applications
    Address dstAddr = InetSocketAddress(interfaces.GetAddress(0), port);
    // [Fixed] Stop traffic 30s before end to allow queues to drain & AODV to settle
    double stopTrafficTime = std::max(0.0, simTime - 30.0);

    for (uint32_t i = 0; i < sourceNodes.GetN(); ++i)
    {
        Ptr<Socket> ns = Socket::CreateSocket(sourceNodes.Get(i), UdpSocketFactory::GetTypeId());
        Ptr<FanetSenderApp> app = CreateObject<FanetSenderApp>();
        app->Setup(ns, dstAddr, Seconds(eventStart));
        sourceNodes.Get(i)->AddApplication(app);

        app->SetStartTime(Seconds(eventStart));
        app->SetStopTime(Seconds(stopTrafficTime)); // [Fixed] Explicit cool-down
    }

    // OpenGym periodic notifications
    double envStepTime = 0.1; // 100ms
    if (useAi && openGymInterface)
    {
        // CRITICAL: Initialize connection BEFORE simulation starts
        // This will block until Python connects!
        NS_LOG_UNCOND("Initializing OpenGym connection (will wait for Python)...");
        openGymInterface->Init();
        NS_LOG_UNCOND("Python connected! Starting periodic notifications...");

        Simulator::Schedule(Seconds(0.0), &ScheduleNextStateRead, envStepTime, openGymInterface);
        NS_LOG_UNCOND("OpenGym periodic notifications scheduled (every " << envStepTime << "s)");
    }

    Simulator::Stop(Seconds(simTime + 1.0));
    Simulator::Schedule(Seconds(simTime), &PrintToFile);

    NS_LOG_UNCOND("Simulation start");
    Simulator::Run();
    NS_LOG_UNCOND("Simulation stop");

    // Notify OpenGym that simulation ended
    if (useAi && openGymInterface)
    {
        openGymInterface->NotifySimulationEnd();
    }

    std::cout << "\n[DEBUG] SIMULATION FINISHED. PRINTING REPORT...\n" << std::endl;

    // File Output to ensure we see the result
    std::ofstream reportFile("fanet_report.txt", std::ios::out | std::ios::trunc);
    if (reportFile.is_open())
    {
        FanetStats::Get().PrintReport(reportFile);
        reportFile.close();
        std::cout << "[DEBUG] Report written to fanet_report.txt" << std::endl;
    }
    else
    {
        std::cout << "[ERROR] Unable to open fanet_report.txt" << std::endl;
        FanetStats::Get().PrintReport(std::cout);
    }

    Simulator::Destroy();
    return 0;
}