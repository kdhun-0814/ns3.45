/*
 * FANET Simulation Script: Hierarchical Topology & RL-DRR (ns3-gym Integrated)
 *
 * 시나리오 (Scenario):
 * 1. Topology: gNB (Sink, 지상/후방) -> Relays (중계, 고도 유지) -> Scouts (정찰, 전방 확산/부채꼴)
 * 2. Routing: AODV, OLSR (GSLR 제외)
 * 3. Scheduling: RL-DRR (Reinforcement Learning based Deficit Round Robin) via Unity/Gym
 *
 * 주요 특징:
 * - 계층적 병목 현상(Hierarchical Bottleneck) 재현
 * - 시맨틱 중요도(Semantic Importance) 기반 트래픽 생성 (Scalar, Voice, Video)
 * - RL 에이전트(SARSA)가 혼잡도에 따라 Quantum 조절
 */

#include "ns3/aodv-module.h"
#include "ns3/applications-module.h"
#include "ns3/config-store-module.h"
#include "ns3/core-module.h"
#include "ns3/flow-monitor-module.h"
#include "ns3/internet-module.h"
#include "ns3/mobility-module.h"
#include "ns3/network-module.h"
#include "ns3/olsr-module.h"
#include "ns3/traffic-control-module.h"
#include "ns3/wifi-module.h"

#include <fstream>
#include <iostream>
#include <map>
#include <string>
#include <vector>

// Custom Components
#include "fanet-gym-env.h"
#include "rl-drr-queue-disc.h"

using namespace ns3;

NS_LOG_COMPONENT_DEFINE("FanetTopology");

int
main(int argc, char* argv[])
{
    std::string routingProtocol = "AODV"; // AODV or OLSR
    uint32_t nScouts = 10;
    uint32_t nRelays = 3;
    double simulationTime = 100.0; // seconds
    bool enablePcap = false;

    uint32_t openGymPort = 5555;
    uint32_t simSeed = 1;

    CommandLine cmd;
    cmd.AddValue("routing", "Routing protocol: AODV, OLSR", routingProtocol);
    cmd.AddValue("nScouts", "Number of Scout nodes (정찰 노드 수)", nScouts);
    cmd.AddValue("nRelays", "Number of Relay nodes (중계 노드 수)", nRelays);
    cmd.AddValue("time", "Simulation time (seconds)", simulationTime);
    cmd.AddValue("openGymPort", "Port number for OpenGym", openGymPort);
    cmd.AddValue("simSeed", "Simulation seed", simSeed);
    cmd.Parse(argc, argv);

    RngSeedManager::SetSeed(simSeed);
    RngSeedManager::SetRun(1);

    // Initialize OpenGymInterface with correct port explicitly
    OpenGymInterface::Get(openGymPort);

    // ---------------------------------------------------------
    // 1. 노드 생성 (Node Creation)
    // ---------------------------------------------------------
    NodeContainer gnbNode; // Sink Node (기지국)
    gnbNode.Create(1);

    NodeContainer relayNodes; // Relay Nodes (중계기)
    relayNodes.Create(nRelays);

    NodeContainer scoutNodes; // Scout Nodes (정찰기)
    scoutNodes.Create(nScouts);

    NodeContainer allNodes = NodeContainer(gnbNode, relayNodes, scoutNodes);

    // ---------------------------------------------------------
    // 2. 이동성 모델 설정 (Mobility Model - Hierarchical Fan-Shape)
    // ---------------------------------------------------------
    MobilityHelper mobility;

    // gNB: 고정된 위치 (높은 고도, 후방) - (0, 0, 100)
    Ptr<ListPositionAllocator> gnbAllocator = CreateObject<ListPositionAllocator>();
    gnbAllocator->Add(Vector(0.0, 0.0, 100.0));
    mobility.SetPositionAllocator(gnbAllocator);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel");
    mobility.Install(gnbNode);

    // Relays: 중간 고도, 횡으로 넓게 배치 (Fan의 목 부분)
    // (x, 50, 50) 위치에 일렬 배치
    Ptr<ListPositionAllocator> relayAllocator = CreateObject<ListPositionAllocator>();
    for (uint32_t i = 0; i < nRelays; ++i)
    {
        double x = (i - (nRelays - 1) / 2.0) * 50.0; // 중심을 기준으로 좌우 대칭 배치
        relayAllocator->Add(Vector(x, 50.0, 50.0));
    }
    mobility.SetPositionAllocator(relayAllocator);
    mobility.SetMobilityModel("ns3::ConstantPositionMobilityModel"); // 고정 위치 (또는 호버링)
    mobility.Install(relayNodes);

    // Scouts: 낮은 고도, 전방에 넓게 산개 (Fan의 넓은 부분)
    // Y: 150~250, Z: 10~30, X: -200~200
    mobility.SetPositionAllocator("ns3::RandomBoxPositionAllocator",
                                  "X",
                                  StringValue("ns3::UniformRandomVariable[Min=-200.0|Max=200.0]"),
                                  "Y",
                                  StringValue("ns3::UniformRandomVariable[Min=150.0|Max=250.0]"),
                                  "Z",
                                  StringValue("ns3::UniformRandomVariable[Min=10.0|Max=30.0]"));

    // GaussMarkov 모델로 불규칙한 정찰 비행 모사
    mobility.SetMobilityModel(
        "ns3::GaussMarkovMobilityModel",
        "Bounds",
        BoxValue(Box(-250, 250, 100, 300, 0, 50)),
        "TimeStep",
        TimeValue(Seconds(0.5)),
        "Alpha",
        DoubleValue(0.85),
        "MeanVelocity",
        StringValue("ns3::UniformRandomVariable[Min=5|Max=10]"),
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
    // 3. Wifi 및 채널 설정 (Wifi / Ad-hoc Channel Setup)
    // ---------------------------------------------------------
    WifiHelper wifi;
    wifi.SetStandard(WIFI_STANDARD_80211n); // 802.11n 사용

    YansWifiPhyHelper wifiPhy;
    YansWifiChannelHelper wifiChannel = YansWifiChannelHelper::Default();
    wifiPhy.SetChannel(wifiChannel.Create());

    // Boost Tx Power for longer range (~300m+)
    wifiPhy.Set("TxPowerStart", DoubleValue(25.0)); // dBm
    wifiPhy.Set("TxPowerEnd", DoubleValue(25.0));

    WifiMacHelper wifiMac;
    wifiMac.SetType("ns3::AdhocWifiMac"); // Ad-hoc 모드

    NetDeviceContainer devices = wifi.Install(wifiPhy, wifiMac, allNodes);

    // ---------------------------------------------------------
    // 4. 인터넷 스택 및 라우팅 설정 (Internet Stack & Routing)
    // ---------------------------------------------------------
    InternetStackHelper internet;
    Ipv4ListRoutingHelper listRouting;
    Ipv4StaticRoutingHelper staticRouting;
    listRouting.Add(staticRouting, 0);

    if (routingProtocol == "AODV")
    {
        AodvHelper aodv;
        listRouting.Add(aodv, 10);
        internet.SetRoutingHelper(listRouting);
    }
    else if (routingProtocol == "OLSR")
    {
        OlsrHelper olsr;
        listRouting.Add(olsr, 10);
        internet.SetRoutingHelper(listRouting);
    }
    else
    {
        NS_FATAL_ERROR("Unsupported routing protocol: " << routingProtocol);
    }

    internet.Install(allNodes);

    // ---------------------------------------------------------
    // 5. 트래픽 제어 및 RL-DRR 설치 (Traffic Control & RL-DRR)
    // ---------------------------------------------------------
    // Scout 및 Relay 노드에 RL-DRR 큐 디스크(스케줄러)를 설치하여
    // 업링크 트래픽 혼잡 시 우선순위 제어 수행
    TrafficControlHelper tch;
    tch.SetRootQueueDisc("ns3::RlDrrQueueDisc");
    QueueDiscContainer qdiscs = tch.Install(devices);

    // Gym Env Setup
    Ptr<FanetGymEnv> gymEnv = CreateObject<FanetGymEnv>();
    // Gym runs 1 env usually, connecting to one or aggregation?
    // User scenario implies central control or distributed?
    // SARSA is usually per-agent. Here we simplify to Single Agent controlling one bottleneck
    // (e.g., Relay or Scout Representative). Let's attach to the first Scout/Relay QDisc for demo.
    if (qdiscs.GetN() > 0)
    {
        Ptr<RlDrrQueueDisc> qd = qdiscs.Get(0)->GetObject<RlDrrQueueDisc>();
        if (qd)
        {
            gymEnv->SetQueueDisc(qd);
        }
    }
    // Make sure OpenGym is scheduled
    // gymEnv->NotifySimulationStart(); // Method does not exist, connection is automatic

    // ---------------------------------------------------------
    // 6. IP 주소 할당 (IP Address Assignment)
    // ---------------------------------------------------------
    Ipv4AddressHelper ipv4;
    ipv4.SetBase("10.1.1.0", "255.255.255.0");
    Ipv4InterfaceContainer interfaces = ipv4.Assign(devices);

    // gNB (Sink) 설정: Scout들의 데이터 목적지
    // gNB는 첫 번째 노드이므로 10.1.1.1로 가정
    Ipv4Address gnbAddr = interfaces.GetAddress(0);

    // ---------------------------------------------------------
    // 7. 애플리케이션 트래픽 생성 (Traffic Generation)
    // ---------------------------------------------------------

    // (1) 수신 서버 (gNB)
    UdpServerHelper serverScalar(1000); // Port 1000: Scalar (High Prio)
    UdpServerHelper serverVoice(1001);  // Port 1001: Voice (Medium Prio)
    UdpServerHelper serverVideo(1002);  // Port 1002: Video (Low Prio)

    ApplicationContainer serverApps;
    serverApps.Add(serverScalar.Install(gnbNode.Get(0)));
    serverApps.Add(serverVoice.Install(gnbNode.Get(0)));
    serverApps.Add(serverVideo.Install(gnbNode.Get(0)));
    serverApps.Start(Seconds(1.0));
    serverApps.Stop(Seconds(simulationTime));

    // (2) 클라이언트 (Scouts -> gNB)

    // Traffic 1: 스칼라 센서 데이터 (Scalar Sensor)
    // - 매우 작음 (50 bytes), 주기적 (100ms), 높은 우선순위 (ToS: 0xE0)
    UdpClientHelper scalarClient(gnbAddr, 1000);
    scalarClient.SetAttribute("Interval", TimeValue(MilliSeconds(100)));
    scalarClient.SetAttribute("PacketSize", UintegerValue(50));
    scalarClient.SetAttribute("Tos",
                              UintegerValue(0xE0)); // DSCP 56 (CS7 or Network Control) -> High Prio

    // Traffic 2: 음성 데이터 (Voice Audio)
    // - 중간 크기 (160 bytes), 짧은 주기 (20ms), 중간 우선순위 (ToS: 0xA0)
    UdpClientHelper voiceClient(gnbAddr, 1001);
    voiceClient.SetAttribute("Interval", TimeValue(MilliSeconds(20)));
    voiceClient.SetAttribute("PacketSize", UintegerValue(160));
    voiceClient.SetAttribute("Tos", UintegerValue(0xA0)); // DSCP 40 (CS5 or EF) -> Medium Prio

    // Traffic 3: 비디오/이미지 데이터 (Video/Image)
    // - 대용량 (1024 bytes), 버스트 전송 (500kbps), 낮은 우선순위 (ToS: 0x00 - Best Effort)
    OnOffHelper videoClient("ns3::UdpSocketFactory", InetSocketAddress(gnbAddr, 1002));
    videoClient.SetConstantRate(DataRate("500kbps"));
    videoClient.SetAttribute("PacketSize", UintegerValue(1024));
    // OnOffHelper는 기본적으로 ToS 0 (Best Effort) 사용 -> Low Prio

    // Scout 노드별 역할 분배 (Role Distribution)
    for (uint32_t i = 0; i < nScouts; ++i)
    {
        ApplicationContainer apps;

        // 모든 정찰 드론은 기본적으로 센서 데이터를 전송
        apps.Add(scalarClient.Install(scoutNodes.Get(i)));

        if (i % 2 == 0)
        {
            // 짝수 드론: 비디오 전송 (고대역폭 유발)
            apps.Add(videoClient.Install(scoutNodes.Get(i)));
        }
        else
        {
            // 홀수 드론: 음성 전송
            apps.Add(voiceClient.Install(scoutNodes.Get(i)));
        }

        // 트래픽 시작 시간을 분산시켜 급격한 초기 충돌 방지
        apps.Start(Seconds(2.0 + i * 0.1));
        apps.Stop(Seconds(simulationTime - 1.0));
    }

    // ---------------------------------------------------------
    // 8. 시뮬레이션 실행 및 결과 수집 (Run & Metrics)
    // ---------------------------------------------------------
    FlowMonitorHelper flowmon;
    Ptr<FlowMonitor> monitor = flowmon.InstallAll();

    if (enablePcap)
    {
        wifiPhy.EnablePcapAll("fanet-topology");
    }

    NS_LOG_UNCOND("------------------------------------------------");
    NS_LOG_UNCOND("Simulation Started: " << routingProtocol);
    NS_LOG_UNCOND("Topology: 1 gNB <- " << nRelays << " Relays <- " << nScouts << " Scouts");
    NS_LOG_UNCOND("------------------------------------------------");

    Simulator::Stop(Seconds(simulationTime));
    Simulator::Run();

    // FlowMonitor 통계 출력
    monitor->CheckForLostPackets();
    Ptr<Ipv4FlowClassifier> classifier = DynamicCast<Ipv4FlowClassifier>(flowmon.GetClassifier());
    std::map<FlowId, FlowMonitor::FlowStats> stats = monitor->GetFlowStats();

    uint32_t totalTx = 0;
    uint32_t totalRx = 0;
    double totalDelay = 0;

    for (std::map<FlowId, FlowMonitor::FlowStats>::const_iterator i = stats.begin();
         i != stats.end();
         ++i)
    {
        Ipv4FlowClassifier::FiveTuple t = classifier->FindFlow(i->first);
        // gNB로 향하는 데이터만 집계 (간소화)
        if (t.destinationAddress == gnbAddr)
        {
            totalTx += i->second.txPackets;
            totalRx += i->second.rxPackets;
            totalDelay += i->second.delaySum.GetSeconds();
        }
    }

    double pdr = (totalTx > 0) ? (double)totalRx / totalTx * 100 : 0;
    double avgDelay = (totalRx > 0) ? totalDelay / totalRx : 0;

    NS_LOG_UNCOND("------------------------------------------------");
    NS_LOG_UNCOND("Result Summary (" << routingProtocol << ")");
    NS_LOG_UNCOND("Total Tx (to gNB): " << totalTx);
    NS_LOG_UNCOND("Total Rx (at gNB): " << totalRx);
    NS_LOG_UNCOND("PDR: " << pdr << " %");
    NS_LOG_UNCOND("Avg Delay: " << avgDelay << " s");
    NS_LOG_UNCOND("------------------------------------------------");

    Simulator::Destroy();

    return 0;
}
