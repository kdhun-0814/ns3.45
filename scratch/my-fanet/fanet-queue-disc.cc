/* scratch/my-fanet/fanet-queue-disc.cc */
#include "fanet-queue-disc.h"

#include "my-packet-tag.h" // Tag Definition

#include "ns3/boolean.h"
#include "ns3/double.h"
#include "ns3/drop-tail-queue.h"
#include "ns3/log.h"
#include "ns3/object-factory.h"
#include "ns3/queue.h"
#include "ns3/simulator.h"
#include "ns3/string.h"
#include "ns3/uinteger.h"

#include <cmath>
#include <iostream>
#include <vector>

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("FanetQueueDisc");

// =================================================================
// FanetQueueDisc Implementation
// =================================================================
NS_OBJECT_ENSURE_REGISTERED(FanetQueueDisc);

TypeId
FanetQueueDisc::GetTypeId(void)
{
    static TypeId tid =
        TypeId("ns3::FanetQueueDisc")
            .SetParent<QueueDisc>()
            .SetGroupName("TrafficControl")
            .AddConstructor<FanetQueueDisc>()
            .AddAttribute("MaxQueueSize",
                          "Max queue size in packets per sub-queue",
                          UintegerValue(100),
                          MakeUintegerAccessor(&FanetQueueDisc::m_maxQueueSize),
                          MakeUintegerChecker<uint32_t>())
            .AddAttribute("NotifyInterval",
                          "Interval for AI notification",
                          TimeValue(MilliSeconds(10)),
                          MakeTimeAccessor(&FanetQueueDisc::m_notifyInterval),
                          MakeTimeChecker())
            .AddAttribute("UseAi",
                          "Enable AI quantum control (true) or use fixed baseline (false)",
                          BooleanValue(true),
                          MakeBooleanAccessor(&FanetQueueDisc::m_useAi),
                          MakeBooleanChecker())
            .AddAttribute("BaseQuantum",
                          "Baseline quantum value in bytes for DRR",
                          UintegerValue(800),
                          MakeUintegerAccessor(&FanetQueueDisc::m_baseQuantum),
                          MakeUintegerChecker<uint32_t>())
            .AddAttribute("MaxAoI",
                          "Maximum Age of Information threshold",
                          TimeValue(Seconds(1.0)),
                          MakeTimeAccessor(&FanetQueueDisc::m_maxAoI),
                          MakeTimeChecker());
    return tid;
}

FanetQueueDisc::FanetQueueDisc()
    : QueueDisc(QueueDiscSizePolicy::MULTIPLE_QUEUES, QueueSizeUnit::PACKETS)
{
    NS_LOG_FUNCTION(this);
    m_currentMode = 0;
    m_currentQueue = 1;             // Start DRR from first data queue
    m_lastDropTime = Seconds(-1.0); // Avoid immediate penalties on startup
    m_lastEnqueuedPackets = 0;      // Initialize delta tracking
    m_lastDroppedPackets = 0;       // Initialize delta tracking

    // Initialize stats
    m_txHigh = 0;
    m_txLow = 0;
    m_dropHigh = 0;
    m_dropLow = 0;
    m_lastTxHigh = 0;
    m_lastTxLow = 0;
    m_lastDropHigh = 0;
    m_lastDropLow = 0;

    m_isRegistered = false; // Not registered yet
}

FanetQueueDisc::~FanetQueueDisc()
{
    NS_LOG_FUNCTION(this);
}

void
FanetQueueDisc::DoDispose(void)
{
    NS_LOG_FUNCTION(this);
    FanetGymManager::GetInstance()->UnregisterDisc(this);
    QueueDisc::DoDispose();
}

void
FanetQueueDisc::InitializeParams(void)
{
    NS_LOG_FUNCTION(this);

    // Create 9 queues: Queue 0 = Control (SP), Queue 1-8 = Data (DRR)
    for (uint32_t i = 0; i < NUM_QUEUES; ++i)
    {
        ObjectFactory factory;
        factory.SetTypeId("ns3::DropTailQueue<QueueDiscItem>");
        factory.Set("MaxSize", QueueSizeValue(QueueSize(QueueSizeUnit::PACKETS, m_maxQueueSize)));
        Ptr<Queue<QueueDiscItem>> queue = factory.Create<Queue<QueueDiscItem>>();
        AddInternalQueue(queue);

        // Initialize DRR state for all queues (Queue 0 won't use DRR but initialize anyway)
        m_deficit.push_back(0);
        m_quantum.push_back(m_baseQuantum);
    }

    NS_LOG_INFO("FanetQueueDisc initialized with " << NUM_QUEUES << " queues, "
                                                   << "UseAi=" << m_useAi
                                                   << ", BaseQuantum=" << m_baseQuantum);

    // Removed eager registration - using lazy registration in DoEnqueue instead
    // FanetGymManager::GetInstance()->RegisterDisc(this);
}

bool
FanetQueueDisc::CheckConfig(void)
{
    NS_LOG_FUNCTION(this);
    // Queues are added in InitializeParams, which runs AFTER CheckConfig
    // So we cannot check GetNInternalQueues() here
    // Configuration is valid if we reach this point
    return true;
}

// ----------------------------------------------------------------
// Core Packet Handling
// ----------------------------------------------------------------
bool
FanetQueueDisc::DoEnqueue(Ptr<QueueDiscItem> item)
{
    NS_LOG_FUNCTION(this << item);

    // Lazy registration: Register only when first packet arrives (real active queue)
    if (!m_isRegistered)
    {
        FanetGymManager::GetInstance()->RegisterDisc(this);
        m_isRegistered = true;
        NS_LOG_UNCOND("Active Queue Registered to GymManager!");
    }

    Ptr<Packet> packet = item->GetPacket();
    MyPacketTag tag;
    uint8_t queueIndex = 8; // Default: lowest priority data queue

    // Step 1: Classify packet - Control vs Data
    // TODO: Add proper control packet detection (AODV/ARP)
    // For now, use tag-based classification

    if (packet->PeekPacketTag(tag))
    {
        // Get priority from tag (1-8 for data packets)
        uint8_t priority = tag.GetTrafficClass();

        // Map to queue index (Queue 0 reserved for control, Queue 1-8 for data)
        if (priority == 0)
        {
            queueIndex = CONTROL_QUEUE; // Control packet
        }
        else
        {
            queueIndex = std::min<uint8_t>(priority, 8); // Data packet (1-8)

            // Step 2: AoI Filtering (only for data packets)
            Time creationTime = tag.GetCreationTime();
            Time currentTime = Simulator::Now();
            Time age = currentTime - creationTime;

            if (age > m_maxAoI)
            {
                // Drop packet due to excessive age
                NS_LOG_LOGIC("Dropped packet due to AoI: age=" << age.GetSeconds() << "s > maxAoI="
                                                               << m_maxAoI.GetSeconds() << "s");

                // Track Group Drops
                if (queueIndex >= 1 && queueIndex <= 4)
                {
                    m_dropLow++;
                }
                else if (queueIndex >= 5 && queueIndex <= 8)
                {
                    m_dropHigh++;
                }

                DropBeforeEnqueue(item, "AoI_Exceeded");
                return false;
            }
        }
    }

    // Step 3: Enqueue to appropriate queue
    bool ret = GetInternalQueue(queueIndex)->Enqueue(item);
    if (!ret)
    {
        m_lastDropTime = Simulator::Now();

        // Track Group Drops
        if (queueIndex >= 1 && queueIndex <= 4)
        {
            m_dropLow++;
        }
        else if (queueIndex >= 5 && queueIndex <= 8)
        {
            m_dropHigh++;
        }

        DropBeforeEnqueue(item, "QueueFull");
        return false;
    }

    NS_LOG_LOGIC("Enqueued packet to Queue " << (int)queueIndex);
    return true;
}

Ptr<QueueDiscItem>
FanetQueueDisc::DoDequeue(void)
{
    NS_LOG_FUNCTION(this);

    // Step 1: STRICT PRIORITY - Always check Queue 0 (Control) first
    Ptr<QueueDiscItem> item = GetInternalQueue(CONTROL_QUEUE)->Dequeue();
    if (item != nullptr)
    {
        NS_LOG_LOGIC("SP dequeued control packet from Queue 0");
        return item;
    }

    // Step 2: DRR for Queue 1-8 (Data packets)
    uint32_t numDataQueues = NUM_QUEUES - 1; // 8 queues

    // Work-conserving loop guard (prevent infinite loop)
    int maxLoopGuard = numDataQueues * 10;

    while (maxLoopGuard-- > 0)
    {
        // Round-robin through Queue 1-8
        m_currentQueue = (m_currentQueue % numDataQueues) + 1;
        uint32_t qIdx = m_currentQueue;

        // Peek to check if queue has packets
        Ptr<const QueueDiscItem> peeked = GetInternalQueue(qIdx)->Peek();

        if (peeked == nullptr)
        {
            // [FIX 2] Reset deficit for empty queue (prevent credit accumulation)
            m_deficit[qIdx] = 0;
            continue;
        }

        // Add quantum to deficit
        m_deficit[qIdx] += m_quantum[qIdx];

        uint32_t pktSize = peeked->GetSize();

        // [FIX 1] Work-conserving: If deficit sufficient, dequeue
        if (m_deficit[qIdx] >= pktSize)
        {
            item = GetInternalQueue(qIdx)->Dequeue();
            m_deficit[qIdx] -= pktSize;

            NS_LOG_LOGIC("DRR dequeued from Queue " << qIdx << ", size=" << pktSize
                                                    << ", deficit=" << m_deficit[qIdx]);

            // Track Group Tx
            if (qIdx >= 1 && qIdx <= 4)
            {
                m_txLow++;
            }
            else if (qIdx >= 5 && qIdx <= 8)
            {
                m_txHigh++;
            }

            return item;
        }

        // Deficit insufficient, continue to next queue
        // Quantum already added, so next round will have more deficit
        // This prevents deadlock: eventually deficit >= pktSize
    }

    // All queues empty or max iterations reached
    return nullptr;
}

Ptr<const QueueDiscItem>
FanetQueueDisc::DoPeek(void)
{
    NS_LOG_FUNCTION(this);
    for (uint32_t i = 0; i < GetNInternalQueues(); ++i)
    {
        Ptr<const QueueDiscItem> item = GetInternalQueue(i)->Peek();
        if (PeekPointer(item) != nullptr)
        {
            return item;
        }
    }
    return nullptr;
}

// ----------------------------------------------------------------
// AI/RL Interface
// ----------------------------------------------------------------
// Helper to get total bytes in a group
uint32_t
FanetQueueDisc::GetGroupByteOccupancy(bool highGroup)
{
    uint32_t totalBytes = 0;
    uint32_t startQ = highGroup ? 5 : 1;
    uint32_t endQ = highGroup ? 8 : 4;

    for (uint32_t i = startQ; i <= endQ; ++i)
    {
        Ptr<Queue<QueueDiscItem>> q = GetInternalQueue(i);
        if (q)
        {
            totalBytes += q->GetNBytes();
        }
    }
    return totalBytes;
}

std::vector<float>
FanetQueueDisc::GetStateVector()
{
    // New State Definition: [LowCongestionLevel, HighCongestionLevel, AvgAoI, Reserved]
    // Congestion Levels: 0=Empty/Low, 1=Medium, 2=High

    // 1. Calculate Byte Occupancy
    uint32_t lowBytes = GetGroupByteOccupancy(false); // Q1-4
    uint32_t highBytes = GetGroupByteOccupancy(true); // Q5-8

    // Thresholds (Tunable)
    // Assuming each queue is max 100 packets * 1500 bytes = 150KB
    // Group max = 4 * 150KB = 600KB
    const uint32_t THRESH_LOW = 1500 * 10;   // ~15KB (Start of congestion)
    const uint32_t THRESH_HIGH = 1500 * 100; // ~150KB (Heavy congestion)

    float lowLevel = 0.0f;
    if (lowBytes > THRESH_HIGH)
    {
        lowLevel = 2.0f;
    }
    else if (lowBytes > THRESH_LOW)
    {
        lowLevel = 1.0f;
    }

    float highLevel = 0.0f;
    if (highBytes > THRESH_HIGH)
    {
        highLevel = 2.0f;
    }
    else if (highBytes > THRESH_LOW)
    {
        highLevel = 1.0f;
    }

    // 2. Separate Avg AoI for High/Low
    Time totalAoIHigh = MilliSeconds(0);
    Time totalAoILow = MilliSeconds(0);
    uint32_t activeQHigh = 0;
    uint32_t activeQLow = 0;
    Time now = Simulator::Now();

    for (uint32_t i = 1; i <= 8; ++i)
    {
        Ptr<Queue<QueueDiscItem>> q = GetInternalQueue(i);
        if (q && !q->IsEmpty())
        {
            Ptr<const QueueDiscItem> item = q->Peek();
            if (item)
            {
                Ptr<Packet> p = item->GetPacket();
                MyPacketTag tag;
                if (p->PeekPacketTag(tag))
                {
                    Time age = now - tag.GetCreationTime();
                    if (i <= 4)
                    {
                        totalAoILow += age;
                        activeQLow++;
                    }
                    else
                    {
                        totalAoIHigh += age;
                        activeQHigh++;
                    }
                }
            }
        }
    }
    float aoiHigh = (activeQHigh > 0) ? (float)totalAoIHigh.GetSeconds() / activeQHigh : 0.0f;
    float aoiLow = (activeQLow > 0) ? (float)totalAoILow.GetSeconds() / activeQLow : 0.0f;

    // 3. Stats Deltas
    uint32_t dTxHigh = m_txHigh - m_lastTxHigh;
    uint32_t dTxLow = m_txLow - m_lastTxLow;
    uint32_t dDropHigh = m_dropHigh - m_lastDropHigh;
    uint32_t dDropLow = m_dropLow - m_lastDropLow;

    // Update snapshots
    m_lastTxHigh = m_txHigh;
    m_lastTxLow = m_txLow;
    m_lastDropHigh = m_dropHigh;
    m_lastDropLow = m_dropLow;

    // 4. Channel State Proxy: Bad if any High Priority packet dropped recently
    float channelState = (dDropHigh > 0) ? 1.0f : 0.0f;

    // Extended State Vector for Python Agent
    // [LowCong, HighCong, ChanState, TxHigh, DropHigh, TxLow, DropLow, AoI_High, AoI_Low]
    // Note: Python agent key only uses [0,1,2]. Others often for Reward only.
    std::vector<float> state;
    state.push_back(lowLevel);
    state.push_back(highLevel);
    state.push_back(channelState);

    state.push_back((float)dTxHigh);
    state.push_back((float)dDropHigh);
    state.push_back((float)dTxLow);
    state.push_back((float)dDropLow);

    state.push_back(aoiHigh);
    state.push_back(aoiLow);

    return state;
}

float
FanetQueueDisc::GetLastReward()
{
    float reward = 0.1f; // Base survival reward

    // Penalty for recent drops
    Time timeSinceLastDrop = Simulator::Now() - m_lastDropTime;
    if (timeSinceLastDrop < MilliSeconds(100))
    {
        reward -= 10.0f; // Heavy penalty for recent drop
    }

    // Bonus for low queue occupancy (good throughput)
    uint32_t totalOccupancy = 0;
    for (uint32_t i = 1; i <= 8; ++i)
    {
        totalOccupancy += GetInternalQueue(i)->GetNPackets();
    }

    if (totalOccupancy < 10)
    {
        reward += 5.0f; // Bonus for low latency
    }
    else if (totalOccupancy > 50)
    {
        reward -= 2.0f; // Penalty for high latency
    }

    return reward;
}

void
FanetQueueDisc::SetMode(uint32_t mode)
{
    m_currentMode = mode;

    if (!m_useAi)
    {
        // Baseline mode: keep fixed quantum
        return;
    }

    // AI mode: Adjust quantum based on action
    // Mode encodes quantum allocation strategy
    switch (mode)
    {
    case 0: // Equal allocation
        for (uint32_t i = 1; i <= 8; ++i)
        {
            m_quantum[i] = m_baseQuantum;
        }
        NS_LOG_INFO("AI Mode 0: Equal quantum (" << m_baseQuantum << " bytes)");
        break;

    case 1: // Prioritize high group (Q1-4)
        for (uint32_t i = 1; i <= 4; ++i)
        {
            m_quantum[i] = m_baseQuantum * 2;
        }
        for (uint32_t i = 5; i <= 8; ++i)
        {
            m_quantum[i] = m_baseQuantum / 2;
        }
        NS_LOG_INFO("AI Mode 1: Prioritize high group");
        break;

    case 2: // Balanced
        for (uint32_t i = 1; i <= 4; ++i)
        {
            m_quantum[i] = m_baseQuantum * 3 / 2;
        }
        for (uint32_t i = 5; i <= 8; ++i)
        {
            m_quantum[i] = m_baseQuantum;
        }
        NS_LOG_INFO("AI Mode 2: Balanced");
        break;

    case 3: // Prioritize low group (fairness mode)
        for (uint32_t i = 1; i <= 4; ++i)
        {
            m_quantum[i] = m_baseQuantum;
        }
        for (uint32_t i = 5; i <= 8; ++i)
        {
            m_quantum[i] = m_baseQuantum * 3 / 2;
        }
        NS_LOG_INFO("AI Mode 3: Prioritize low group (fairness)");
        break;

    default:
        NS_LOG_WARN("Unknown AI mode: " << mode << ", using equal allocation");
        for (uint32_t i = 1; i <= 8; ++i)
        {
            m_quantum[i] = m_baseQuantum;
        }
        break;
    }
}

// ----------------------------------------------------------------
// Manager Proxies
// ----------------------------------------------------------------
Ptr<OpenGymSpace>
FanetQueueDisc::GetObservationSpace()
{
    return nullptr;
} // Not used directly

Ptr<OpenGymSpace>
FanetQueueDisc::GetActionSpace()
{
    return nullptr;
} // Not used directly

Ptr<OpenGymDataContainer>
FanetQueueDisc::GetObservation()
{
    return nullptr;
}

float
FanetQueueDisc::GetReward()
{
    return 0;
}

bool
FanetQueueDisc::GetGameOver()
{
    return false;
}

std::string
FanetQueueDisc::GetExtraInfo()
{
    return "";
}

bool
FanetQueueDisc::ExecuteActions(Ptr<OpenGymDataContainer> action)
{
    return true;
}

// =================================================================
// FanetGymManager Implementation
// =================================================================
NS_OBJECT_ENSURE_REGISTERED(FanetGymManager);

Ptr<FanetGymManager> FanetGymManager::m_instance = nullptr;

TypeId
FanetGymManager::GetTypeId(void)
{
    static TypeId tid = TypeId("ns3::FanetGymManager")
                            .SetParent<OpenGymEnv>()
                            .SetGroupName("OpenGym")
                            .AddConstructor<FanetGymManager>();
    return tid;
}

Ptr<FanetGymManager>
FanetGymManager::GetInstance()
{
    if (!m_instance)
    {
        m_instance = CreateObject<FanetGymManager>();
    }
    return m_instance;
}

FanetGymManager::FanetGymManager()
{
    NS_LOG_FUNCTION(this);
    m_interval = MilliSeconds(10); // [Fixed] 10ms Step time as per spec
}

FanetGymManager::~FanetGymManager()
{
    NS_LOG_FUNCTION(this);
}

void
FanetGymManager::DoDispose()
{
    NS_LOG_FUNCTION(this);
    m_discs.clear();
    OpenGymEnv::DoDispose();
}

void
FanetGymManager::RegisterDisc(FanetQueueDisc* disc)
{
    m_discs.push_back(disc);
    NS_LOG_INFO("FanetGymManager: Queue disc registered. Total count: " << m_discs.size());

    if (!m_notifyEvent.IsPending())
    {
        NS_LOG_INFO("FanetGymManager: First disc registered, scheduling initial Notify");
        // Schedule first notify immediately to establish connection
        Simulator::Schedule(MilliSeconds(10), &FanetGymManager::Notify, this);
    }
}

void
FanetGymManager::UnregisterDisc(FanetQueueDisc* disc)
{
    // Remove disc logic... (simplified for brevity)
}

void
FanetGymManager::Notify()
{
    NS_LOG_FUNCTION(this);
    NS_LOG_INFO("FanetGymManager::Notify() called at " << Simulator::Now().GetSeconds() << "s");

    // Trigger OpenGym step (this will call GetObservation, GetReward, ExecuteActions)
    OpenGymEnv::Notify();
}

void
FanetGymManager::ScheduleNextNotify()
{
    m_notifyEvent = Simulator::Schedule(m_interval, &FanetGymManager::Notify, this);
}

// ----------------------------------------------------------------
// OpenGym Interface Implementation
// ----------------------------------------------------------------
Ptr<OpenGymSpace>
FanetGymManager::GetObservationSpace()
{
    // Define State Space: [Q0_Len, Q1_Len, Q2_Len, Q3_Len] * NumDiscs
    // Simplified: Just 4 integers per disc
    uint32_t numDims = m_discs.size() * 4;
    std::vector<uint32_t> shape = {numDims};
    std::string dtype = TypeNameGet<uint32_t>();
    Ptr<OpenGymBoxSpace> space = CreateObject<OpenGymBoxSpace>(0.0, 1000.0, shape, dtype);
    return space;
}

Ptr<OpenGymSpace>
FanetGymManager::GetActionSpace()
{
    // Define Action Space: Box for 17 agents
    // Each agent has 4 discrete quantum strategies (0-3)
    // 0: Equal, 1: Prioritize High, 2: Balanced, 3: Prioritize Low
    uint32_t numAgents = m_discs.size();
    std::vector<uint32_t> shape = {numAgents};
    std::string dtype = TypeNameGet<uint32_t>();
    Ptr<OpenGymBoxSpace> space = CreateObject<OpenGymBoxSpace>(0.0, 3.0, shape, dtype);
    return space;
}

Ptr<OpenGymDataContainer>
FanetGymManager::GetObservation()
{
    NS_LOG_INFO("GetObservation called. Registered queues: " << m_discs.size());

    // Force 16 queues to match Python expectations, even if not all registered yet
    uint32_t numQueues = 16;
    uint32_t featuresPerQueue = 9; // [Fixed] Updated to 9 features

    std::vector<uint32_t> shape = {numQueues * featuresPerQueue}; // 16 * 9 = 144
    Ptr<OpenGymBoxContainer<float>> box = CreateObject<OpenGymBoxContainer<float>>(shape);

    // Loop exactly 16 times, padding with zeros if queue not registered
    for (uint32_t i = 0; i < numQueues; i++)
    {
        if (i < m_discs.size() && m_discs[i])
        {
            // Queue exists - get real data with new format
            // [State: LowCongestionLevel, HighCongestionLevel, AvgAoI, Reserved]
            std::vector<float> discState = m_discs[i]->GetStateVector();
            for (float val : discState)
            {
                box->AddValue(val);
            }
        }
        else
        {
            // Queue not registered yet - pad with zeros
            for (uint32_t k = 0; k < featuresPerQueue; k++)
            {
                box->AddValue(0.0f);
            }
        }
    }

    NS_LOG_INFO("Total observation size: 64 (forced)");
    return box;
}

float
FanetGymManager::GetReward()
{
    // Static variables to remember previous values across function calls
    static uint32_t lastTotalTx = 0;
    static uint32_t lastTotalDrop = 0;

    uint32_t currTx = 0;
    uint32_t currDrop = 0;

    // Sum statistics from all registered queues
    for (auto q : m_discs)
    {
        if (q)
        {
            QueueDisc::Stats stats = q->GetStats();
            currTx += stats.nTotalDequeuedPackets;  // Total packets transmitted
            currDrop += stats.nTotalDroppedPackets; // Total packets dropped
        }
    }

    // Calculate delta (change since last call)
    uint32_t deltaTx = currTx - lastTotalTx;
    uint32_t deltaDrop = currDrop - lastTotalDrop;

    // Update state for next call
    lastTotalTx = currTx;
    lastTotalDrop = currDrop;

    // Reward formula: throughput is good (+1), drops are bad (-5)
    float reward = (float)deltaTx - (float)(deltaDrop * 5.0f);

    return reward;
}

bool
FanetGymManager::GetGameOver()
{
    return false;
}

std::string
FanetGymManager::GetExtraInfo()
{
    return "FanetGym";
}

void
FanetQueueDisc::SetGroupQuantum(uint32_t highQuantum, uint32_t lowQuantum)
{
    // Q0 is Control (Strict Priority) - Ignored in DRR Quantum settings usually,
    // but if it participates in DRR, giving it HUGE quantum ensures priority.
    // However, our logic says Q0 is Strict Priority in DoDequeue.

    // Q1-4 (Low Group)
    for (uint32_t i = 1; i <= 4; ++i)
    {
        if (i < m_quantum.size())
        {
            m_quantum[i] = lowQuantum;
        }
    }

    // Q5-8 (High Group)
    for (uint32_t i = 5; i <= 8; ++i)
    {
        if (i < m_quantum.size())
        {
            m_quantum[i] = highQuantum;
        }
    }
}

bool
FanetGymManager::ExecuteActions(Ptr<OpenGymDataContainer> action)
{
    NS_LOG_FUNCTION(this);

    Ptr<OpenGymBoxContainer<float>> box = DynamicCast<OpenGymBoxContainer<float>>(action);
    if (box == nullptr)
    {
        NS_LOG_WARN("ExecuteActions: Invalid action container type (expected Box)");
        ScheduleNextNotify();
        return false;
    }

    std::vector<float> actionData = box->GetData();

    if (actionData.size() != m_discs.size())
    {
        NS_LOG_WARN("ExecuteActions: Action vector size mismatch. Expected "
                    << m_discs.size() << ", got " << actionData.size());
        ScheduleNextNotify();
        return false;
    }

    NS_LOG_INFO("FanetGymManager: Executing " << actionData.size() << " actions on queue discs");

    for (size_t i = 0; i < m_discs.size(); ++i)
    {
        if (m_discs[i] != nullptr)
        {
            // Action is now Mode 0-4
            uint32_t mode = static_cast<uint32_t>(std::round(actionData[i]));
            mode = std::min(std::max(mode, 0u), 4u);

            m_discs[i]->SetMode(mode);

            uint32_t base = 1500; // Base MTU
            uint32_t qHigh = 0;
            uint32_t qLow = 0;

            switch (mode)
            {
            case 0:
                qHigh = 2 * base;
                qLow = 2 * base;
                break; // Fair
            case 1:
                qHigh = 3 * base;
                qLow = 2 * base;
                break; // Slight High
            case 2:
                qHigh = 5 * base;
                qLow = 2 * base;
                break; // Balanced (Default)
            case 3:
                qHigh = 10 * base;
                qLow = 1 * base;
                break; // Heavy High
            case 4:
                qHigh = 20 * base;
                qLow = 200;
                break; // Emergency
            default:
                qHigh = 5 * base;
                qLow = 2 * base;
                break;
            }

            // Apply Quantum Ratios
            m_discs[i]->SetGroupQuantum(qHigh, qLow);

            // Debug log: verify actions are being applied (print occasionally to avoid spam)
            if (i == 0 && Simulator::Now().GetMilliSeconds() % 100 == 0)
            {
                NS_LOG_UNCOND("Agent Action Applied: Queue0 Mode=" << mode << ", qHigh=" << qHigh
                                                                   << ", qLow=" << qLow);
            }
        }
    }

    ScheduleNextNotify();
    return true;
}

} // namespace ns3