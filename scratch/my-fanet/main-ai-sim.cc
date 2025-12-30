/* scratch/my-fanet/main-ai-sim.cc */
#include "fanet-queue-disc.h" // [수정] AI 없는 버전 헤더
#include "my-packet-tag.h"

#include "ns3/aodv-module.h"
#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/traffic-control-module.h"
#include "ns3/wifi-module.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("MainAiSim");

class CustomSenderApp : public Application
{
  public:
    CustomSenderApp()
        : m_socket(0),
          m_peer(),
          m_packetSize(0),
          m_nPackets(0),
          m_dataRate(0),
          m_sendEvent(),
          m_running(false),
          m_tc(0)
    {
    }

    virtual ~CustomSenderApp()
    {
        m_socket = 0;
    }

    void Setup(Ptr<Socket> socket,
               Address peer,
               uint32_t packetSize,
               uint32_t nPackets,
               DataRate dataRate,
               uint8_t tc)
    {
        m_socket = socket;
        m_peer = peer;
        m_packetSize = packetSize;
        m_nPackets = nPackets;
        m_dataRate = dataRate;
        m_tc = tc;
    }

  private:
    virtual void StartApplication(void)
    {
        m_running = true;
        m_packetsSent = 0;
        m_socket->Bind();
        m_socket->Connect(m_peer);
        SendPacket();
    }

    virtual void StopApplication(void)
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

    void SendPacket(void)
    {
        if (m_packetsSent < m_nPackets)
        {
            Ptr<Packet> packet = Create<Packet>(m_packetSize);
            MyPacketTag tag;
            tag.SetTrafficClass(m_tc);
            tag.SetCreationTime(Simulator::Now());
            packet->AddPacketTag(tag); // 태그 부착 (데이터 패킷임)
            m_socket->Send(packet);
            m_packetsSent++;
            Time tNext(Seconds(m_packetSize * 8 / static_cast<double>(m_dataRate.GetBitRate())));
            m_sendEvent = Simulator::Schedule(tNext, &CustomSenderApp::SendPacket, this);
        }
    }

    Ptr<Socket> m_socket;
    Address m_peer;
    uint32_t m_packetSize;
    uint32_t m_nPackets;
    DataRate m_dataRate;
    EventId m_sendEvent;
    bool m_running;
    uint32_t m_packetsSent;
    uint8_t m_tc;
};

int
main(int argc, char* argv[])
{
    double simTime = 100.0;
    CommandLine cmd;
    cmd.Parse(argc, argv);

    NodeContainer sinkNode;
    sinkNode.Create(1);
    NodeContainer relayL1;
    relayL1.Create(2);
    NodeContainer peakNode;
    peakNode.Create(3); // [Funnel] 1개 → 3개 (병목 해소)
    NodeContainer relayL2;
    relayL2.Create(4); // [Funnel] 2개 → 4개 (부하 분산)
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
    l1Alloc->SetAttribute("X", StringValue("ns3::UniformRandomVariable[Min=400.0|Max=800.0]"));
    l1Alloc->SetAttribute("Y", StringValue("ns3::UniformRandomVariable[Min=-200.0|Max=200.0]"));
    l1Alloc->SetAttribute("Z", StringValue("ns3::UniformRandomVariable[Min=300.0|Max=500.0]"));
    mobility.SetPositionAllocator(l1Alloc);
    mobility.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                              "Speed",
                              StringValue("ns3::UniformRandomVariable[Min=0.5|Max=1.5]"),
                              "Pause",
                              StringValue("ns3::ConstantRandomVariable[Constant=2.0]"),
                              "PositionAllocator",
                              PointerValue(l1Alloc));
    mobility.Install(relayL1);

    Ptr<RandomBoxPositionAllocator> peakAlloc = CreateObject<RandomBoxPositionAllocator>();
    peakAlloc->SetAttribute("X", StringValue("ns3::UniformRandomVariable[Min=1150.0|Max=1250.0]"));
    peakAlloc->SetAttribute("Y", StringValue("ns3::UniformRandomVariable[Min=-50.0|Max=50.0]"));
    peakAlloc->SetAttribute("Z", StringValue("ns3::UniformRandomVariable[Min=780.0|Max=820.0]"));
    mobility.SetPositionAllocator(peakAlloc);
    mobility.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                              "Speed",
                              StringValue("ns3::UniformRandomVariable[Min=0.0|Max=0.5]"),
                              "Pause",
                              StringValue("ns3::ConstantRandomVariable[Constant=10.0]"),
                              "PositionAllocator",
                              PointerValue(peakAlloc));
    mobility.Install(peakNode);

    Ptr<RandomBoxPositionAllocator> l2Alloc = CreateObject<RandomBoxPositionAllocator>();
    l2Alloc->SetAttribute("X", StringValue("ns3::UniformRandomVariable[Min=1600.0|Max=2000.0]"));
    l2Alloc->SetAttribute("Y", StringValue("ns3::UniformRandomVariable[Min=-200.0|Max=200.0]"));
    l2Alloc->SetAttribute("Z", StringValue("ns3::UniformRandomVariable[Min=300.0|Max=500.0]"));
    mobility.SetPositionAllocator(l2Alloc);
    mobility.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                              "Speed",
                              StringValue("ns3::UniformRandomVariable[Min=0.5|Max=1.5]"),
                              "Pause",
                              StringValue("ns3::ConstantRandomVariable[Constant=2.0]"),
                              "PositionAllocator",
                              PointerValue(l2Alloc));
    mobility.Install(relayL2);

    Ptr<RandomBoxPositionAllocator> srcAlloc = CreateObject<RandomBoxPositionAllocator>();
    srcAlloc->SetAttribute("X", StringValue("ns3::UniformRandomVariable[Min=2400.0|Max=3000.0]"));
    srcAlloc->SetAttribute("Y", StringValue("ns3::UniformRandomVariable[Min=-300.0|Max=300.0]"));
    srcAlloc->SetAttribute("Z", StringValue("ns3::UniformRandomVariable[Min=50.0|Max=150.0]"));
    mobility.SetPositionAllocator(srcAlloc);
    mobility.SetMobilityModel("ns3::RandomWaypointMobilityModel",
                              "Speed",
                              StringValue("ns3::UniformRandomVariable[Min=8.0|Max=12.0]"),
                              "Pause",
                              StringValue("ns3::ConstantRandomVariable[Constant=0.0]"),
                              "PositionAllocator",
                              PointerValue(srcAlloc));
    mobility.Install(sourceNodes);

    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211g);
    YansWifiChannelHelper wifiChannel;
    wifiChannel.SetPropagationDelay("ns3::ConstantSpeedPropagationDelayModel");
    wifiChannel.AddPropagationLoss("ns3::LogDistancePropagationLossModel",
                                   "Exponent",
                                   DoubleValue(2.0)); // [A+ Fix] 평지 수준으로 완화
    wifiChannel.AddPropagationLoss("ns3::NakagamiPropagationLossModel");
    YansWifiPhyHelper wifiPhy;
    wifiPhy.SetChannel(wifiChannel.Create());
    WifiMacHelper wifiMac;
    wifiMac.SetType("ns3::AdhocWifiMac");

    wifiPhy.Set("TxPowerStart", DoubleValue(23.0));
    wifiPhy.Set("TxPowerEnd", DoubleValue(23.0)); // [A+ Fix] Source도 고출력
    NetDeviceContainer stdDevices;
    stdDevices.Add(wifi.Install(wifiPhy, wifiMac, sinkNode));
    stdDevices.Add(wifi.Install(wifiPhy, wifiMac, sourceNodes));

    wifiPhy.Set("TxPowerStart", DoubleValue(23.0));
    wifiPhy.Set("TxPowerEnd", DoubleValue(23.0)); // [A+ Fix] RxSensitivity 제한 해제
    NetDeviceContainer highPowerDevices;
    highPowerDevices.Add(wifi.Install(wifiPhy, wifiMac, relayL1));
    highPowerDevices.Add(wifi.Install(wifiPhy, wifiMac, peakNode));
    highPowerDevices.Add(wifi.Install(wifiPhy, wifiMac, relayL2));

    NetDeviceContainer allDevices;
    allDevices.Add(stdDevices);
    allDevices.Add(highPowerDevices);

    InternetStackHelper stack;
    AodvHelper aodv;
    stack.SetRoutingHelper(aodv);
    stack.Install(allNodes);

    // [수정된 부분: 우리가 만든 순수 C++ 큐디스크 설치]
    TrafficControlHelper tch;
    tch.SetRootQueueDisc("ns3::FanetQueueDisc", "MaxPackets", UintegerValue(100));
    tch.Install(allDevices);

    Ipv4AddressHelper address;
    address.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = address.Assign(allDevices);

    uint16_t port = 9;
    PacketSinkHelper sinkHelper("ns3::UdpSocketFactory",
                                InetSocketAddress(Ipv4Address::GetAny(), port));
    ApplicationContainer sinkApps = sinkHelper.Install(sinkNode);
    sinkApps.Start(Seconds(0.0));
    sinkApps.Stop(Seconds(simTime));

    Address dstAddr = InetSocketAddress(interfaces.GetAddress(0), port);
    for (uint32_t i = 0; i < sourceNodes.GetN(); ++i)
    {
        Ptr<Socket> ns = Socket::CreateSocket(sourceNodes.Get(i), UdpSocketFactory::GetTypeId());
        Ptr<CustomSenderApp> app = CreateObject<CustomSenderApp>();
        app->Setup(ns, dstAddr, 1024, 10, DataRate("500kbps"), i % 8);
        sourceNodes.Get(i)->AddApplication(app);
        app->SetStartTime(Seconds(10.0 + i * 0.5));
        app->SetStopTime(Seconds(simTime));
    }

    FlowMonitorHelper flowmon;
    Ptr<FlowMonitor> monitor = flowmon.Install(allNodes);

    Simulator::Stop(Seconds(simTime));
    Simulator::Run();

    monitor->CheckForLostPackets();
    Ptr<Ipv4FlowClassifier> classifier = DynamicCast<Ipv4FlowClassifier>(flowmon.GetClassifier());
    std::map<FlowId, FlowMonitor::FlowStats> stats = monitor->GetFlowStats();

    uint32_t totalTx = 0, totalRx = 0;
    for (const auto& i : stats)
    {
        Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(i.first);
        if (t.sourceAddress == "10.1.1.1")
        {
            continue;
        }
        NS_LOG_UNCOND("Flow " << t.sourceAddress << " -> " << t.destinationAddress << " : Tx "
                              << i.second.txPackets << " / Rx " << i.second.rxPackets);
        totalTx += i.second.txPackets;
        totalRx += i.second.rxPackets;
    }
    if (totalTx > 0)
    {
        NS_LOG_UNCOND("Total PDR: " << ((double)totalRx / totalTx) * 100.0 << " %");
    }
    Simulator::Destroy();
    return 0;
}