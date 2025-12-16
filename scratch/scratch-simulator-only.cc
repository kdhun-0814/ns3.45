/*
 * FANET 토폴로지 시뮬레이션 - 고밀도 멀티홉 (High Density Multi-hop)
 *
 * 문제 해결: 20dBm(표준 Wi-Fi) 출력으로는 200m+ 간격 통신이 불안정하여 PDR 0% 발생.
 * 해결 방안: 릴레이 드론의 수를 대폭 늘려(총 30대), 노드 간격을 150m 이하로 좁힘.
 *
 * 토폴로지: 치밀한 "징검다리" 구조
 * gNB(0) <-> [Relay Chain 100m~150m spacing] <-> Hub <-> [Relay Chain] <-> Source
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

NS_LOG_COMPONENT_DEFINE("FanetHighDensity");

int
main(int argc, char* argv[])
{
    // AODV 라우팅 불안정 해소를 위한 충분한 시간 설정
    double simulationTime = 100.0;
    bool verbose = true;

    CommandLine cmd;
    cmd.AddValue("time", "Simulation time", simulationTime);
    cmd.Parse(argc, argv);

    // ---------------------------------------------------------
    // 1. 노드 생성 (총 36대) - Source 확장
    // ---------------------------------------------------------
    // - Source (12): 재난 현장 정찰 (6 -> 12대로 증가, 범위 확장)
    // - Relay Down (10): 내리막 구간
    // - Hub (2): 산 정상
    // - Relay Up (10): 오르막 구간
    // - Sink (2): 지상 기지국
    
    NodeContainer drones;
    drones.Create(36);

    NodeContainer sourceNodes;
    NodeContainer relayDownNodes;
    NodeContainer hubNodes;
    NodeContainer relayUpNodes;
    NodeContainer sinkNodes;

    int idx = 0;
    for(int i=0; i<12; ++i) sourceNodes.Add(drones.Get(idx++));    // 0~11 (증가됨)
    for(int i=0; i<10; ++i) relayDownNodes.Add(drones.Get(idx++)); // 12~21
    for(int i=0; i<2; ++i) hubNodes.Add(drones.Get(idx++));        // 22~23
    for(int i=0; i<10; ++i) relayUpNodes.Add(drones.Get(idx++));   // 24~33
    for(int i=0; i<2; ++i) sinkNodes.Add(drones.Get(idx++));       // 34~35

    // ---------------------------------------------------------
    // 2. 와이파이 설정 (20dBm 표준 출력 유지)
    // ---------------------------------------------------------
    YansWifiPhyHelper phy;
    YansWifiChannelHelper channel;
    channel.SetPropagationDelay("ns3::ConstantSpeedPropagationDelayModel");
    
    // Friis 모델: 장애물 없는 공중 환경 가정
    channel.AddPropagationLoss("ns3::FriisPropagationLossModel");
    phy.SetChannel(channel.Create());

    WifiHelper wifi;
    // 802.11g 모드로 약간 변경 (더 안정적인 OFDM 시도) 하거나 b 유지
    // 여기서는 커버리지가 중요하므로 802.11b DSSS 유지
    wifi.SetStandard(WIFI_STANDARD_80211b); 
    wifi.SetRemoteStationManager("ns3::ConstantRateWifiManager",
                                 "DataMode", StringValue("DsssRate2Mbps"), // 속도 낮춤 -> 수신 감도 향상
                                 "ControlMode", StringValue("DsssRate1Mbps"));
    
    WifiMacHelper mac;
    mac.SetType("ns3::AdhocWifiMac");

    NetDeviceContainer devices;

    // [A] 전체 노드 20dBm (표준) 적용
    // 촘촘한 간격(150m)으로 커버
    phy.Set("TxPowerStart", DoubleValue(20.0));
    phy.Set("TxPowerEnd", DoubleValue(20.0));
    
    devices.Add(wifi.Install(phy, mac, sourceNodes));
    devices.Add(wifi.Install(phy, mac, relayDownNodes));
    devices.Add(wifi.Install(phy, mac, relayUpNodes));
    devices.Add(wifi.Install(phy, mac, sinkNodes));
    
    // Hub는 여전히 중요하므로 조금 더 줌 (23dBm) - 선택 사항
    phy.Set("TxPowerStart", DoubleValue(23.0));
    phy.Set("TxPowerEnd", DoubleValue(23.0));
    devices.Add(wifi.Install(phy, mac, hubNodes));

    // ---------------------------------------------------------
    // 3. 이동성 모델 (고밀도 체인)
    // ---------------------------------------------------------
    MobilityHelper mobility;
    Ptr<ListPositionAllocator> staticPosAlloc = CreateObject<ListPositionAllocator>();

    // (1) Sink: (0, 0, 0)
    staticPosAlloc->Add(Vector(0.0, 0.0, 0.0));
    staticPosAlloc->Add(Vector(20.0, 0.0, 0.0)); // Backup sink

    // (2) Relay Up (오르막): 0m -> 800m 구간
    // 10대의 드론으로 100m~150m 간격 유지
    // X좌표: 100, 180, 260, 340, 420, 500, 580, 660, 740, 780
    // Z좌표: 고도 점진적 상승
    double x_start = 100.0;
    double x_step = 70.0; // 70m 간격! (매우 촘촘하게)
    for(int i=0; i<10; ++i) {
        double x = x_start + i * x_step;
        double z = x; // 45도 경사 가정
        if (z > 750) z = 750;
        // Y축으로 약간 지그재그 배치하여 간섭 분산
        double y = (i % 2 == 0) ? 30.0 : -30.0; 
        staticPosAlloc->Add(Vector(x, y, z));
    }

    // (3) Hub (정상): X=800
    staticPosAlloc->Add(Vector(800.0, -20.0, 800.0));
    staticPosAlloc->Add(Vector(800.0, 20.0, 800.0));

    // (4) Relay Down (내리막): 800m -> 1600m 구간
    x_start = 850.0;
    for(int i=0; i<10; ++i) {
        double x = x_start + i * x_step; // 70m 간격
        double z = 800.0 - (i * 70.0);
        if (z < 50) z = 50.0;
        double y = (i % 2 == 0) ? 50.0 : -50.0; // 부채꼴처럼 살짝 넓게
        staticPosAlloc->Add(Vector(x, y, z));
    }

    NodeContainer fixedNodes;
    fixedNodes.Add(sinkNodes);
    fixedNodes.Add(relayUpNodes);
    fixedNodes.Add(hubNodes);
    fixedNodes.Add(relayDownNodes);
    
    mobility.SetPositionAllocator(staticPosAlloc);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(fixedNodes);

    // (5) Source: X=1600m 이후 영역 (범위 확장)
    mobility.SetPositionAllocator("ns3::GridPositionAllocator",
                                  "MinX", DoubleValue(1550.0), 
                                  "MinY", DoubleValue(-250.0), // Y축 시작점 확장 (-100 -> -250)
                                  "DeltaX", DoubleValue(50.0),
                                  "DeltaY", DoubleValue(50.0),
                                  "GridWidth", UintegerValue(4), // 그리드 넓게
                                  "LayoutType", StringValue("RowFirst"));
    
    mobility.SetMobilityModel("ns3::RandomWalk2dMobilityModel",
                              "Mode", StringValue("Time"),
                              "Time", StringValue("2s"),
                              "Speed", StringValue("ns3::UniformRandomVariable[Min=3.0|Max=8.0]"), // 속도 약간 다양화
                              "Bounds", RectangleValue(Rectangle(1500, 2200, -500, 500))); // 탐색 구역 대폭 확장 (700m x 1000m)
    
    mobility.Install(sourceNodes);

    for (uint32_t i = 0; i < sourceNodes.GetN(); ++i) {
        Ptr<MobilityModel> mob = sourceNodes.Get(i)->GetObject<MobilityModel>();
        Vector pos = mob->GetPosition();
        pos.z = 50.0;
        mob->SetPosition(pos);
    }

    // ---------------------------------------------------------
    // 4. 라우팅 & 애플리케이션
    // ---------------------------------------------------------
    InternetStackHelper internet;
    AodvHelper aodv;
    internet.SetRoutingHelper(aodv);
    internet.Install(drones);

    Ipv4AddressHelper ipv4;
    ipv4.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = ipv4.Assign(devices);

    // Sink IP (Index 34)
    // Add 순서: Source(12) -> RelayDown(10) -> RelayUp(10) -> Sink(2) -> Hub(2) ??
    // devices.Add 코드 확인: [Source, RelayDown, RelayUp, Sink, Hub]
    // 0~11: Source
    // 12~21: Relay Down
    // 22~31: Relay Up
    // 32~33: Sink (Index 32가 첫번째 Sink)
    
    Ipv4Address sinkAddress = interfaces.GetAddress(32);

    UdpEchoServerHelper echoServer(9);
    ApplicationContainer serverApps = echoServer.Install(sinkNodes);
    serverApps.Start(Seconds(1.0));
    serverApps.Stop(Seconds(simulationTime));

    UdpEchoClientHelper echoClient(sinkAddress, 9);
    echoClient.SetAttribute("MaxPackets", UintegerValue(100));
    echoClient.SetAttribute("Interval", TimeValue(Seconds(1.0)));
    echoClient.SetAttribute("PacketSize", UintegerValue(512)); // 패킷 사이즈 줄임 (안정성)

    ApplicationContainer clientApps = echoClient.Install(sourceNodes);
    clientApps.Start(Seconds(10.0)); // 라우팅 구축 시간 확보
    clientApps.Stop(Seconds(simulationTime));

    // ---------------------------------------------------------
    // 5. 결과 출력
    // ---------------------------------------------------------
    FlowMonitorHelper flowmon;
    Ptr<FlowMonitor> monitor = flowmon.InstallAll();

    std::cout << "시뮬레이션 시작: 36대 드론 확장 배치 (Source 12대, 광역 탐색)" << std::endl;
    std::cout << "Source(12)->Relay(20)->Hub(2)->Sink(2)" << std::endl;
    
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
        if (t.destinationAddress == sinkAddress)
        {
            totalTx += i.second.txPackets;
            totalRx += i.second.rxPackets;
        }
    }

    double pdr = (totalTx > 0) ? (double)totalRx / totalTx * 100 : 0;
    std::cout << "------------------------------------------------" << std::endl;
    std::cout << "시뮬레이션 결과: PDR = " << pdr << " % (" << totalRx << "/" << totalTx << ")" << std::endl;
    std::cout << "------------------------------------------------" << std::endl;

    Simulator::Destroy();
    return 0;
}
