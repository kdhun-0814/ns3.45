/*
 * FANET Topology Verification Script
 *
 * Goal: Verify hierarchical node placement and basic AODV connectivity.
 * - Nodes: 1 gNB (Sink), 3 Relays, 10 Scouts
 * - Mobility: gNB (Static), Relays (Line), Scouts (GaussMarkov Box)
 * - Routing: AODV
 * - Traffic: Simple UDP Echo (Scouts -> gNB)
 */

#include "ns3/aodv-module.h"
#include "ns3/applications-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/wifi-module.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("FanetTopologyOnly");

int
main(int argc, char* argv[])
{
    uint32_t nScouts = 10;
    uint32_t nRelays = 3;
    double simulationTime = 50.0; // Shorter time for quick verify
    bool verbose = true;

    CommandLine cmd;
    cmd.AddValue("nScouts", "Number of Scout nodes", nScouts);
    cmd.AddValue("nRelays", "Number of Relay nodes", nRelays);
    cmd.AddValue("time", "Simulation time", simulationTime);
    cmd.Parse(argc, argv);

    if (verbose)
    {
        LogComponentEnable("UdpEchoClientApplication", LOG_LEVEL_INFO);
        LogComponentEnable("UdpEchoServerApplication", LOG_LEVEL_INFO);
    }

    // 1. Node Creation
    NodeContainer gnbNode;
    gnbNode.Create(1);
    NodeContainer relayNodes;
    relayNodes.Create(nRelays);
    NodeContainer scoutNodes;
    scoutNodes.Create(nScouts);
    NodeContainer allNodes = NodeContainer(gnbNode, relayNodes, scoutNodes);

    // ---------------------------------------------------------
    // 2. 이동성 모델 설정 (Mobility Model)
    // ---------------------------------------------------------
    MobilityHelper mobility;

    // (1) gNB (기지국): 고정 위치 (Static)
    // - 위치: (0, 0, 100) -> 100m 상공에서 전체를 관장
    Ptr<ListPositionAllocator> gnbAllocator = CreateObject<ListPositionAllocator>();
    gnbAllocator->Add(Vector(0.0, 0.0, 100.0));
    mobility.SetPositionAllocator(gnbAllocator);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(gnbNode);

    // (2) Relays (중계 노드): 일렬 배치 (Line)
    // - 역할: 정찰기(Scout)와 기지국(gNB) 사이를 연결하는 다리 역할
    // - 배치: Y=50, Z=50 고도에서 X축을 따라 50m 간격으로 횡대 배치
    Ptr<ListPositionAllocator> relayAllocator = CreateObject<ListPositionAllocator>();
    for (uint32_t i = 0; i < nRelays; ++i)
    {
        double x = (i - (nRelays - 1) / 2.0) * 50.0; // 중심을 기준으로 좌우 대칭
        relayAllocator->Add(Vector(x, 50.0, 50.0));
    }
    mobility.SetPositionAllocator(relayAllocator);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel"); // 현재는 고정 (추후 이동 가능)
    mobility.Install(relayNodes);

    // (3) Scouts (정찰/소스 노드): 랜덤 박스 영역 비행 (Random Box)
    // - 역할: 데이터를 생성하여 기지국으로 전송 ("산" -> Source/Scout)
    // - 배치: 전방 영역 (Y: 150~250m)에 넓게 분포
    mobility.SetPositionAllocator("ns3::RandomBoxPositionAllocator",
                                  "X",
                                  StringValue("ns3::UniformRandomVariable[Min=-200.0|Max=200.0]"),
                                  "Y",
                                  StringValue("ns3::UniformRandomVariable[Min=150.0|Max=250.0]"),
                                  "Z",
                                  StringValue("ns3::UniformRandomVariable[Min=10.0|Max=30.0]"));

    // - 이동: GaussMarkov 모델 사용하여 부드럽고 불규칙한 정찰 비행 모사
    mobility.SetMobilityModel(
        "ns3::GaussMarkovMobilityModel",
        "Bounds",
        BoxValue(Box(-250, 250, 100, 300, 0, 50)),
        "TimeStep",
        TimeValue(Seconds(0.5)),
        "Alpha",
        DoubleValue(0.85),
        "MeanVelocity",
        StringValue("ns3::UniformRandomVariable[Min=5|Max=10]"), // 속도: 5~10 m/s
        "MeanDirection",
        StringValue("ns3::UniformRandomVariable[Min=0|Max=6.283185307]"),
        "MeanPitch",
        StringValue("ns3::UniformRandomVariable[Min=0.05|Max=0.05]"),
        "NormalVelocity",
        StringValue("ns3::NormalRandomVariable[Mean=0.0|Variance=0.0|Bound=0.0]"),
        "NormalDirection",
        StringValue("ns3::NormalRandomVariable[Mean=0.0|Variance=0.2|Bound=1.0]"),
        "NormalPitch",
        StringValue("ns3::NormalRandomVariable[Mean=0.0|Variance=0.02|Bound=0.04]"));
    mobility.Install(scoutNodes);

    // ---------------------------------------------------------
    // 3. 와이파이 설정 (Wifi Configuration)
    // ---------------------------------------------------------
    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211n); // 802.11n 고속 모드 사용
    YansWifiPhyHelper wifiPhy;
    YansWifiChannelHelper wifiChannel = YansWifiChannelHelper::Default();
    wifiPhy.SetChannel(wifiChannel.Create());

    // [PDR 향상 팁 1] 전송 파워(Tx Power) 증가
    // - 기본값(약 16dBm)보다 높은 25dBm 사용으로 통신 거리 확장
    wifiPhy.Set("TxPowerStart", DoubleValue(25.0));
    wifiPhy.Set("TxPowerEnd", DoubleValue(25.0));

    // [PDR 향상 팁 2] 낮은 전송률(MCS) 강제 사용 (옵션)
    // - 거리가 멀면 속도를 낮춰서(예: MCS 0) 안정성을 높이는 것이 유리함
    // wifi.SetRemoteStationManager("ns3::ConstantRateWifiManager",
    //                              "DataMode", StringValue("HtMcs0"),
    //                              "ControlMode", StringValue("HtMcs0"));

    WifiMacHelper wifiMac;
    wifiMac.SetType("ns3::AdhocWifiMac"); // 인프라 없으므로 Ad-hoc
    NetDeviceContainer devices = wifi.Install(wifiPhy, wifiMac, allNodes);

    // 4. Internet & Routing (AODV)
    InternetStackHelper internet;
    AodvHelper aodv;
    internet.SetRoutingHelper(aodv);
    internet.Install(allNodes);

    Ipv4AddressHelper ipv4;
    ipv4.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = ipv4.Assign(devices);

    // 5. Traffic (Simple UDP Echo)
    // gNB = Server
    UdpEchoServerHelper echoServer(9);
    ApplicationContainer serverApps = echoServer.Install(gnbNode.Get(0));
    serverApps.Start(Seconds(1.0));
    serverApps.Stop(Seconds(simulationTime));

    Ipv4Address gnbAddr = interfaces.GetAddress(0);

    // Scouts = Clients
    UdpEchoClientHelper echoClient(gnbAddr, 9);
    echoClient.SetAttribute("MaxPackets", UintegerValue(100));
    echoClient.SetAttribute("Interval", TimeValue(Seconds(1.0)));
    echoClient.SetAttribute("PacketSize", UintegerValue(1024));

    ApplicationContainer clientApps = echoClient.Install(scoutNodes);
    clientApps.Start(Seconds(2.0));
    clientApps.Stop(Seconds(simulationTime));

    // 6. Stats
    FlowMonitorHelper flowmon;
    Ptr<FlowMonitor> monitor = flowmon.InstallAll();

    NS_LOG_UNCOND("Running Topology Verification...");
    Simulator::Stop(Seconds(simulationTime));
    Simulator::Run();

    monitor->CheckForLostPackets();
    Ptr<Ipv4FlowClassifier> classifier = DynamicCast<Ipv4FlowClassifier>(flowmon.GetClassifier());
    std::map<FlowId, FlowMonitor::FlowStats> stats = monitor->GetFlowStats();

    uint32_t totalTx = 0;
    uint32_t totalRx = 0;

    for (auto i : stats)
    {
        Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(i.first);
        if (t.destinationAddress == gnbAddr)
        {
            totalTx += i.second.txPackets;
            totalRx += i.second.rxPackets;
        }
    }

    double pdr = (totalTx > 0) ? (double)totalRx / totalTx * 100 : 0;
    NS_LOG_UNCOND("Result: PDR = " << pdr << " % (" << totalRx << "/" << totalTx << ")");

    Simulator::Destroy();
    return 0;
}
