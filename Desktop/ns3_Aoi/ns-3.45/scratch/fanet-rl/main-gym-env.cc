#include "fan_tag.h"
#include "fanet-queue-disc.h"

#include "ns3/address.h"
#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/data-rate.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/node-list.h"
#include "ns3/olsr-module.h"
#include "ns3/opengym-module.h"
#include "ns3/random-variable-stream.h"
#include "ns3/socket.h"
#include "ns3/traffic-control-module.h"
#include "ns3/wifi-module.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("FanetGymEnv");

// --- Global IAT and Jitter Tracking ---
Time g_lastRxTime[3] = {Seconds(0), Seconds(0), Seconds(0)};
double g_avgIat[3] = {0.0, 0.0, 0.0};
double g_jitter[3] = {0.0, 0.0, 0.0};

void
RxCallback(Ptr<const Packet> packet, const Address& address)
{
    AntigravityTag tag;
    if (packet->PeekPacketTag(tag))
    {
        uint8_t type = tag.GetTrafficType();
        if (type < 3) // 0: Scalar, 1: Voice, 2: Image
        {
            Time now = Simulator::Now();
            if (!g_lastRxTime[type].IsZero())
            {
                Time iat = now - g_lastRxTime[type];
                double iatSeconds = iat.GetSeconds();
                double diff = std::abs(iatSeconds - g_avgIat[type]);

                g_jitter[type] = (g_jitter[type] * 0.9) + (diff * 0.1);
                g_avgIat[type] = (g_avgIat[type] * 0.9) + (iatSeconds * 0.1);
            }
            g_lastRxTime[type] = now;
        }
    }
}

// --- Custom Application with Random Traffic ---
class FanetApplication : public Application
{
  public:
    static TypeId GetTypeId(void);
    FanetApplication();
    virtual ~FanetApplication();
    void Setup(Ptr<Socket> socket,
               Address address,
               uint32_t packetSize,
               uint8_t priority,
               uint8_t trafficType);
    void SetBurstProbability(double probability);
    void SetPriority(uint8_t priority);

    uint8_t GetTrafficType(void) const
    {
        return m_trafficType;
    }

  private:
    virtual void StartApplication(void);
    virtual void StopApplication(void);
    void SendPacket(void);
    void ScheduleNextTx(void);

    Ptr<Socket> m_socket;
    Address m_peer;
    uint32_t m_packetSize;
    EventId m_sendEvent;
    bool m_running;
    uint32_t m_packetsSent;

    uint8_t m_priority;
    uint8_t m_trafficType;

    // Probability of generating a packet per tick (10ms)
    double m_burstProbability;

    Ptr<UniformRandomVariable> m_probRng;
};

TypeId
FanetApplication::GetTypeId(void)
{
    static TypeId tid =
        TypeId("FanetApplication").SetParent<Application>().AddConstructor<FanetApplication>();
    return tid;
}

FanetApplication::FanetApplication()
    : m_socket(0),
      m_packetSize(1024),
      m_running(false),
      m_packetsSent(0),
      m_priority(0),
      m_trafficType(0),
      m_burstProbability(0.01) // 1% chance every 10ms initially
{
    m_probRng = CreateObject<UniformRandomVariable>();
}

FanetApplication::~FanetApplication()
{
    m_socket = 0;
}

void
FanetApplication::Setup(Ptr<Socket> socket,
                        Address address,
                        uint32_t packetSize,
                        uint8_t priority,
                        uint8_t trafficType)
{
    m_socket = socket;
    m_peer = address;
    m_packetSize = packetSize;
    m_priority = priority;
    m_trafficType = trafficType;
}

void
FanetApplication::SetBurstProbability(double probability)
{
    m_burstProbability = probability;
}

void
FanetApplication::SetPriority(uint8_t priority)
{
    m_priority = priority;
}

void
FanetApplication::StartApplication(void)
{
    m_running = true;
    m_packetsSent = 0;
    m_socket->Bind();
    m_socket->Connect(m_peer);
    ScheduleNextTx();
}

void
FanetApplication::StopApplication(void)
{
    m_running = false;
    if (m_sendEvent.IsPending())
    {
        Simulator::Cancel(m_sendEvent);
    }
    if (m_socket)
    {
        m_socket->Close();
    }
}

void
FanetApplication::SendPacket(void)
{
    if (!m_running)
    {
        return;
    }
    Ptr<Packet> packet = Create<Packet>(m_packetSize);
    AntigravityTag tag(m_packetsSent, m_priority, m_trafficType);
    tag.SetBirthTime(Simulator::Now());
    packet->AddPacketTag(tag);
    m_socket->Send(packet);
    m_packetsSent++;
}

void
FanetApplication::ScheduleNextTx(void)
{
    if (m_running)
    {
        // 1. Roll a dice to decide if we send a packet NOW
        if (m_probRng->GetValue(0.0, 1.0) < m_burstProbability)
        {
            SendPacket();
        }

        // 2. Schedule the next probability check tick in exactly 10ms
        m_sendEvent =
            Simulator::Schedule(MilliSeconds(10), &FanetApplication::ScheduleNextTx, this);
    }
}

// --- FanetGymEnv : OpenGym Interface ---
class FanetGymEnv : public OpenGymEnv
{
  public:
    static TypeId GetTypeId(void);
    FanetGymEnv();
    virtual ~FanetGymEnv();

    virtual void DoDispose(void) override;
    virtual Ptr<OpenGymSpace> GetActionSpace(void) override;
    virtual Ptr<OpenGymSpace> GetObservationSpace(void) override;
    virtual bool GetGameOver(void) override;
    virtual Ptr<OpenGymDataContainer> GetObservation(void) override;
    virtual float GetReward(void) override;
    virtual std::string GetExtraInfo(void) override;
    virtual bool ExecuteActions(Ptr<OpenGymDataContainer> action) override;

    void SetApps(std::vector<Ptr<FanetApplication>> apps);
    void UpdateTrafficPhase();

  private:
    uint32_t m_steps;
    std::vector<Ptr<FanetApplication>> m_apps;
    int m_currentPhase;

    uint32_t CalculateGlobalCongestion();
    uint32_t CalculateMaxAoILevel();
};

TypeId
FanetGymEnv::GetTypeId(void)
{
    static TypeId tid = TypeId("FanetGymEnv").SetParent<OpenGymEnv>().AddConstructor<FanetGymEnv>();
    return tid;
}

FanetGymEnv::FanetGymEnv()
    : m_steps(0),
      m_currentPhase(-1)
{
    SetOpenGymInterface(OpenGymInterface::Get());
}

FanetGymEnv::~FanetGymEnv()
{
}

void
FanetGymEnv::DoDispose(void)
{
}

void
FanetGymEnv::SetApps(std::vector<Ptr<FanetApplication>> apps)
{
    m_apps = apps;
}

Ptr<OpenGymSpace>
FanetGymEnv::GetActionSpace(void)
{
    Ptr<OpenGymDiscreteSpace> space = CreateObject<OpenGymDiscreteSpace>(4);
    return space;
}

Ptr<OpenGymSpace>
FanetGymEnv::GetObservationSpace(void)
{
    std::vector<uint32_t> shape;
    shape.push_back(1); // 1 discrete state index
    std::string dtype = TypeNameGet<uint32_t>();
    Ptr<OpenGymBoxSpace> space = CreateObject<OpenGymBoxSpace>(0, 107, shape, dtype);
    return space;
}

bool
FanetGymEnv::GetGameOver(void)
{
    return Simulator::Now().GetSeconds() > 300.0;
}

Ptr<OpenGymDataContainer>
FanetGymEnv::GetObservation(void)
{
    Ptr<OpenGymBoxContainer<uint32_t>> box =
        CreateObject<OpenGymBoxContainer<uint32_t>>(std::vector<uint32_t>{1});

    // We must observe the state from the Sender Nodes (6 to 11)
    uint32_t validNodes = 0;
    uint32_t sumChannel = 0, sumCongestion = 0, sumRatio = 0, sumS_Aoi = 0;

    if (NodeList::GetNNodes() > 11)
    {
        for (uint32_t i = 6; i <= 11; ++i)
        {
            Ptr<Node> node = NodeList::GetNode(i);
            Ptr<TrafficControlLayer> tc = node->GetObject<TrafficControlLayer>();
            if (tc)
            {
                Ptr<QueueDisc> qd = tc->GetRootQueueDiscOnDevice(0);
                if (qd)
                {
                    Ptr<SarsaDdrQueue> sqd = DynamicCast<SarsaDdrQueue>(qd);
                    if (sqd)
                    {
                        SarsaDdrQueue::State s =
                            sqd->GetCurrentState(1); // Use Q1 as representative or average
                        sumChannel += s.channelStatus;
                        sumCongestion += s.congestion;
                        sumRatio += s.queueRatio;
                        sumS_Aoi += s.sAoiLevel;
                        validNodes++;
                    }
                }
            }
        }
    }

    uint16_t stateIndex = 0;
    if (validNodes > 0)
    {
        // Reconstruct an average "Global State"
        int avgChannel = sumChannel / validNodes;
        int avgCongestion = sumCongestion / validNodes;
        int avgRatio = sumRatio / validNodes;
        int avgSAoi = sumS_Aoi / validNodes;

        stateIndex = avgChannel * (4 * 3 * 3) + avgCongestion * (3 * 3) + avgRatio * 3 + avgSAoi;
    }

    box->AddValue(stateIndex);
    return box;
}

float
FanetGymEnv::GetReward(void)
{
    float totalReward = 0.0;
    uint32_t validNodes = 0;

    if (NodeList::GetNNodes() > 11)
    {
        // Fetch reward from sender SarsaDdrQueue instances
        for (uint32_t i = 6; i <= 11; ++i)
        {
            Ptr<Node> node = NodeList::GetNode(i);
            Ptr<TrafficControlLayer> tc = node->GetObject<TrafficControlLayer>();
            if (tc)
            {
                Ptr<QueueDisc> qd = tc->GetRootQueueDiscOnDevice(0);
                if (qd)
                {
                    Ptr<SarsaDdrQueue> sqd = DynamicCast<SarsaDdrQueue>(qd);
                    if (sqd)
                    {
                        totalReward += sqd->CalculateReward();

                        validNodes++;
                    }
                }
            }
        }
    }

    // Return the average reward to stabilize learning
    if (validNodes > 0)
    {
        return totalReward / validNodes;
    }
    return 0.0;
}

std::string
FanetGymEnv::GetExtraInfo(void)
{
    return "FanetGymEnv";
}

bool
FanetGymEnv::ExecuteActions(Ptr<OpenGymDataContainer> action)
{
    Ptr<OpenGymDiscreteContainer> discrete = DynamicCast<OpenGymDiscreteContainer>(action);
    if (!discrete)
    {
        return false;
    }

    uint32_t act = discrete->GetValue();

    // For 4D space, discrete actions are 0,1,2,3 mapped to weights
    // 0.5, 1.0, 2.0, 4.0
    double actionWeights[4] = {0.5, 1.0, 2.0, 4.0};
    if (act > 3)
    {
        act = 3; // bounds check
    }
    double selectedWeight = actionWeights[act];

    // Base Quantum Capacity C = 3000 Bytes per internal cycle
    uint32_t baseCapacity = 3000;
    uint32_t targetQuantum = baseCapacity * selectedWeight;

    if (NodeList::GetNNodes() > 11)
    {
        // Broadcast Action to Source Nodes (6 to 11)
        for (uint32_t i = 6; i <= 11; ++i)
        {
            Ptr<Node> node = NodeList::GetNode(i);
            Ptr<TrafficControlLayer> tc = node->GetObject<TrafficControlLayer>();
            if (tc)
            {
                Ptr<QueueDisc> qd = tc->GetRootQueueDiscOnDevice(0);
                if (qd)
                {
                    Ptr<SarsaDdrQueue> sqd = DynamicCast<SarsaDdrQueue>(qd);
                    if (sqd)
                    {
                        // Apply the global AI action to all queues on this node
                        sqd->SetAttribute("ActionIndex", UintegerValue(act));
                        sqd->UpdateQuantumAll(targetQuantum);
                    }
                }
            }
        }
    }

    m_steps++;
    UpdateTrafficPhase();
    Simulator::Schedule(Seconds(0.5), &FanetGymEnv::Notify, this);
    return true;
}

void
FanetGymEnv::UpdateTrafficPhase()
{
    Time now = Simulator::Now();
    double s = now.GetSeconds();
    int nextPhase = 0; // Steady
    if (s >= 50 && s < 200)
    {
        nextPhase = 1; // Burst
    }
    else if (s >= 200)
    {
        nextPhase = 2; // Recession
    }

    if (nextPhase != m_currentPhase)
    {
        m_currentPhase = nextPhase;
        NS_LOG_UNCOND("Phase Changed to " << m_currentPhase << " at " << s << "s");
    }

    // Randomly update priority configurations (Simulating dynamic KLD shifts)
    // Evaluated every 0.5s via UpdateTrafficPhase
    Ptr<UniformRandomVariable> uv = CreateObject<UniformRandomVariable>();

    for (auto app : m_apps)
    {
        // 1. CONSTANT LOAD: The generation probability is always high and static (e.g. 80%)
        //    to maintain a heavy ~5Mbps load and induce congestion
        app->SetBurstProbability(0.80);

        // 2. DYNAMIC COMPOSITION: Shift Priorities based on Phase and Probability
        if (m_currentPhase == 1) // Phase 1: Event/Disaster Phase (50~200s)
        {
            // Burst (50~200s)
            // 50% P1 (Emergency), 25% P2 (Significant), 15% P3 (Minor), 10% P4 (Routine)
            double roll = uv->GetValue(0.0, 1.0);
            if (roll < 0.50)
            {
                app->SetPriority(1); // 50% P1 (Emergency)
            }
            else if (roll < 0.75) // 0.50 + 0.25
            {
                app->SetPriority(2); // 25% P2 (Significant)
            }
            else if (roll < 0.90) // 0.75 + 0.15
            {
                app->SetPriority(3); // 15% P3 (Minor)
            }
            else
            {
                app->SetPriority(4); // 10% P4 (Routine)
            }
        }
        else if (m_currentPhase == 2) // Phase 2: Recession Phase (200s~)
        {
            // Recession (200s~)
            // 10% P1, 20% P2, 40% P3, 30% P4
            double roll = uv->GetValue(0.0, 1.0);
            if (roll < 0.10)
            {
                app->SetPriority(1); // 10% P1
            }
            else if (roll < 0.30) // 0.10 + 0.20
            {
                app->SetPriority(2); // 20% P2
            }
            else if (roll < 0.70) // 0.30 + 0.40
            {
                app->SetPriority(3); // 40% P3
            }
            else
            {
                app->SetPriority(4); // 30% P4
            }
        }
        else // Phase 0: Normal/Steady Phase (0~50s)
        {
            // Normal (0~50s)
            // 5% P1, 10% P2, 25% P3, 60% P4
            double roll = uv->GetValue(0.0, 1.0);
            if (roll < 0.05)
            {
                app->SetPriority(1); // 5% P1
            }
            else if (roll < 0.15) // 0.05 + 0.10
            {
                app->SetPriority(2); // 10% P2
            }
            else if (roll < 0.40) // 0.15 + 0.25
            {
                app->SetPriority(3); // 25% P3
            }
            else
            {
                app->SetPriority(4); // 60% P4
            }
        }
    }
}

uint32_t
FanetGymEnv::CalculateGlobalCongestion()
{
    return 10;
}

uint32_t
FanetGymEnv::CalculateMaxAoILevel()
{
    return 1;
}

// --- Standalone Baseline Logic ---
void
BaselineStep(Ptr<FanetGymEnv> gymEnv)
{
    gymEnv->UpdateTrafficPhase();

    // Simple Progress Logging every 10 simulation seconds
    static double lastPrint = 0.0;
    double now = Simulator::Now().GetSeconds();

    if (now - lastPrint >= 10.0)
    {
        // Print carriage return to update line in place
        std::cout << "Baseline Simulation Progress: " << std::fixed << std::setprecision(1) << now
                  << "s / 300.0s\r" << std::flush;
        lastPrint = now;
    }

    Simulator::Schedule(Seconds(0.5), &BaselineStep, gymEnv);
}

// --- Main ---

int
main(int argc, char* argv[])
{
    // Force registration of SarsaDdrQueue TypeId to avoid NS_FATAL in scratch
    SarsaDdrQueue::GetTypeId();

    bool useAi = false;
    uint32_t openGymPort = 5555;
    uint32_t simSeed = 1;

    CommandLine cmd;
    cmd.AddValue("useAi", "Enable AI Scheduler (true) or Baseline (false)", useAi);
    cmd.AddValue("openGymPort", "Port number for OpenGym", openGymPort);
    cmd.AddValue("simSeed", "Seed for random generator", simSeed);
    cmd.Parse(argc, argv);

    Config::SetDefault("ns3::SarsaDdrQueue::UseAi", BooleanValue(useAi));
    RngSeedManager::SetSeed(simSeed);
    RngSeedManager::SetRun(1);

    if (useAi)
    {
        NS_LOG_UNCOND("Running in SARSA AI Mode (Adaptive Quantum/Deadline)");
    }
    else
    {
        NS_LOG_UNCOND("Running in Traditional DRR Baseline Mode (Fixed Quantum=1500B)");
    }

    // 0. PHY Configuration (TxPower 22.0 dBm: Connection OK, Congestion High)
    Config::SetDefault("ns3::WifiPhy::TxPowerStart", DoubleValue(22.0));
    Config::SetDefault("ns3::WifiPhy::TxPowerEnd", DoubleValue(22.0));

    Ptr<FanetGymEnv> gymEnv = CreateObject<FanetGymEnv>();

    if (useAi)
    {
        // OpenGym Interface
        Ptr<OpenGymInterface> openGym = OpenGymInterface::Get(openGymPort);
        gymEnv->SetOpenGymInterface(openGym);
        // Moved gymEnv->Notify() to the end of topology setup
    }
    else
    {
        // Baseline Mode: Schedule internal updates without OpenGym
        Simulator::Schedule(Seconds(0.5), &BaselineStep, gymEnv);
    }

    NodeContainer nodes;
    nodes.Create(12);
    NodeContainer sink = NodeContainer(nodes.Get(0));
    NodeContainer relayL1 = NodeContainer(nodes.Get(1), nodes.Get(2));
    NodeContainer relayL2 = NodeContainer(nodes.Get(3), nodes.Get(4), nodes.Get(5));
    NodeContainer sources = NodeContainer(nodes.Get(6),
                                          nodes.Get(7),
                                          nodes.Get(8),
                                          nodes.Get(9),
                                          nodes.Get(10),
                                          nodes.Get(11));

    // Mobility
    MobilityHelper mobility;
    mobility.SetMobilityModel("ns3::RandomWalk2dMobilityModel",
                              "Speed",
                              StringValue("ns3::UniformRandomVariable[Min=1.0|Max=5.0]"));

    // Sink: (0,0,0)
    Ptr<ListPositionAllocator> sinkPos = CreateObject<ListPositionAllocator>();
    sinkPos->Add(Vector(0.0, 0.0, 0.0));
    mobility.SetPositionAllocator(sinkPos);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(sink);

    // Relay L1: X(60~80), Y(-30~30), Z(40)
    Ptr<ListPositionAllocator> l1Pos = CreateObject<ListPositionAllocator>();
    l1Pos->Add(Vector(70.0, 0.0, 40.0));
    l1Pos->Add(Vector(70.0, 10.0, 40.0));
    mobility.SetPositionAllocator(l1Pos);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(relayL1);

    // Relay L2: X(130~150), Y(-60~60), Z(80)
    Ptr<ListPositionAllocator> l2Pos = CreateObject<ListPositionAllocator>();
    l2Pos->Add(Vector(140.0, -20.0, 80.0));
    l2Pos->Add(Vector(140.0, 0.0, 80.0));
    l2Pos->Add(Vector(140.0, 20.0, 80.0));
    mobility.SetPositionAllocator(l2Pos);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(relayL2);

    // Sources: X(200~220), Y(-100~100), Z(120)
    Ptr<ListPositionAllocator> sPos = CreateObject<ListPositionAllocator>();
    for (int i = 0; i < 6; ++i)
    {
        sPos->Add(Vector(210, -50 + i * 20, 120.0));
    }
    mobility.SetPositionAllocator(sPos);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(sources);

    // Wifi
    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211n);
    YansWifiPhyHelper wifiPhy;
    YansWifiChannelHelper wifiChannel = YansWifiChannelHelper::Default();
    wifiPhy.SetChannel(wifiChannel.Create());
    WifiMacHelper wifiMac;
    wifiMac.SetType("ns3::AdhocWifiMac");
    NetDeviceContainer devices = wifi.Install(wifiPhy, wifiMac, nodes);

    // Routing
    OlsrHelper olsr;
    InternetStackHelper internet;
    internet.SetRoutingHelper(olsr);
    internet.Install(nodes);

    Ipv4AddressHelper ipv4;
    ipv4.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = ipv4.Assign(devices);

    // Traffic Control
    TrafficControlHelper tch;
    tch.SetRootQueueDisc("ns3::SarsaDdrQueue", "Alpha", DoubleValue(0.1));
    tch.Uninstall(devices);
    QueueDiscContainer qDiscs = tch.Install(devices);

    for (uint32_t i = 0; i < qDiscs.GetN(); ++i)
    {
        Ptr<QueueDisc> qd = qDiscs.Get(i);
        for (int j = 0; j < 5; ++j)
        {
            qd->AddInternalQueue(CreateObject<DropTailQueue<QueueDiscItem>>());
        }
    }

    // Apps
    std::vector<Ptr<FanetApplication>> apps;
    uint16_t port = 9;
    PacketSinkHelper sinkHelper("ns3::UdpSocketFactory",
                                InetSocketAddress(Ipv4Address::GetAny(), port));
    sinkHelper.Install(nodes.Get(0)).Start(Seconds(0)); // Sink

    // Sources
    for (int i = 6; i <= 11; ++i)
    {
        Ptr<Socket> ns = Socket::CreateSocket(nodes.Get(i), UdpSocketFactory::GetTypeId());
        Ptr<FanetApplication> app = CreateObject<FanetApplication>();
        uint8_t type = (i - 6) / 2;
        uint8_t priority = i % 4; // 0, 1, 2, 3

        app->Setup(ns, InetSocketAddress(interfaces.GetAddress(0), port), 1024, priority, type);
        nodes.Get(i)->AddApplication(app);
        app->SetStartTime(Seconds(1.0));
        app->SetStopTime(Seconds(300.0));
        apps.push_back(app);
    }

    gymEnv->SetApps(apps);

    // FlowMonitor
    FlowMonitorHelper flowmon;
    Ptr<FlowMonitor> monitor = flowmon.InstallAll();

    Simulator::Stop(Seconds(300.0));

    // Notify OpenGym to establish connection AFTER all nodes and Queues
    // are built
    if (useAi)
    {
        gymEnv->Notify();
    }

    // Connect to PacketSink Rx trace to calculate IAT and Jitter
    Config::ConnectWithoutContext("/NodeList/0/ApplicationList/0/$ns3::PacketSink/Rx",
                                  MakeCallback(&RxCallback));

    Simulator::Run();

    monitor->CheckForLostPackets();
    monitor->SerializeToXmlFile("fanet-kpi-results.xml", true, true);

    // --- Statistics ---
    double totalTx = 0;
    double totalRx = 0;
    double totalDelay = 0;
    double totalThroughput = 0;

    Ptr<Ipv4FlowClassifier> classifier = DynamicCast<Ipv4FlowClassifier>(flowmon.GetClassifier());
    std::map<FlowId, FlowMonitor::FlowStats> stats = monitor->GetFlowStats();

    for (std::map<FlowId, FlowMonitor::FlowStats>::const_iterator i = stats.begin();
         i != stats.end();
         ++i)
    {
        // Ipv4FlowClassifier::FiveTuple t =
        // classifier->FindFlow(i->first);
        if (i->second.rxPackets > 0)
        {
            totalTx += i->second.txPackets;
            totalRx += i->second.rxPackets;
            totalDelay += i->second.delaySum.GetSeconds();
            totalThroughput += i->second.rxBytes * 8.0 / 300.0 / 1024 / 1024; // Mbps
        }
        else
        {
            totalTx += i->second.txPackets;
        }
    }

    double avgPdr = (totalTx > 0) ? (totalRx * 100.0 / totalTx) : 0.0;
    double avgDelay = (totalRx > 0) ? (totalDelay / totalRx) : 0.0;

    NS_LOG_UNCOND("\n=== Simulation Results (" << (useAi ? "AI-SARSA" : "Traditional-DRR")
                                               << ") ===");
    NS_LOG_UNCOND("Total Tx Packets: " << totalTx);
    NS_LOG_UNCOND("Total Rx Packets: " << totalRx);
    NS_LOG_UNCOND("PDR: " << avgPdr << " %");
    NS_LOG_UNCOND("Average Delay: " << avgDelay << " s");
    NS_LOG_UNCOND("Throughput: " << totalThroughput << " Mbps");
    NS_LOG_UNCOND("--- IAT & Jitter Analysis ---");
    NS_LOG_UNCOND("Type 0 (Scalar) - Avg IAT: " << g_avgIat[0] << " s, Jitter: " << g_jitter[0]
                                                << " s");
    NS_LOG_UNCOND("Type 1 (Voice)  - Avg IAT: " << g_avgIat[1] << " s, Jitter: " << g_jitter[1]
                                                << " s");
    NS_LOG_UNCOND("Type 2 (Image)  - Avg IAT: " << g_avgIat[2] << " s, Jitter: " << g_jitter[2]
                                                << " s");
    NS_LOG_UNCOND("=========================================\n");

    gymEnv->NotifySimulationEnd();
    Simulator::Destroy();
    return 0;
}
