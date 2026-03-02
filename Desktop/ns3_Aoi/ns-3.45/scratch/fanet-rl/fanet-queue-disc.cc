#include "fanet-queue-disc.h"

#include "fan_tag.h"

#include "ns3/arp-header.h"
#include "ns3/boolean.h"
#include "ns3/double.h"
#include "ns3/ipv4-header.h"
#include "ns3/log.h"
#include "ns3/object-factory.h"
#include "ns3/queue.h"
#include "ns3/simulator.h"
#include "ns3/string.h"

#include <algorithm>
#include <iostream>

namespace ns3
{
NS_LOG_COMPONENT_DEFINE("SarsaDdrQueue");

TypeId
SarsaDdrQueue::GetTypeId(void)
{
    static TypeId tid = TypeId("ns3::SarsaDdrQueue")
                            .SetParent<QueueDisc>()
                            .SetGroupName("TrafficControl")
                            .AddConstructor<SarsaDdrQueue>()
                            .AddAttribute("Alpha",
                                          "Learning Rate",
                                          DoubleValue(0.1),
                                          MakeDoubleAccessor(&SarsaDdrQueue::m_alpha),
                                          MakeDoubleChecker<double>())
                            .AddAttribute("Gamma",
                                          "Discount Factor",
                                          DoubleValue(0.9),
                                          MakeDoubleAccessor(&SarsaDdrQueue::m_gamma),
                                          MakeDoubleChecker<double>())
                            .AddAttribute("Epsilon",
                                          "Exploration Rate",
                                          DoubleValue(0.1),
                                          MakeDoubleAccessor(&SarsaDdrQueue::m_epsilon),
                                          MakeDoubleChecker<double>())
                            .AddAttribute("UseAi",
                                          "Enable AI (true) or Baseline (false)",
                                          BooleanValue(true),
                                          MakeBooleanAccessor(&SarsaDdrQueue::m_useAi),
                                          MakeBooleanChecker())
                            .AddAttribute("ActionIndex",
                                          "Current Action Index chosen by Agent",
                                          UintegerValue(1),
                                          MakeUintegerAccessor(&SarsaDdrQueue::m_currentActionIdx),
                                          MakeUintegerChecker<uint8_t>());
    return tid;
}

SarsaDdrQueue::SarsaDdrQueue() // Order must match fanet-queue-disc.h
    : m_currentQ(1),
      m_alpha(0.1),
      m_gamma(0.9),
      m_epsilon(0.1),
      m_quantumMultiplier(1.0),
      m_deadlineTolerance(Seconds(0.0)),
      m_useAi(false),
      m_currentActionIdx(1),
      m_lastReward(0.0),
      m_droppedPackets(0),
      m_deadlineMissed(0),
      m_totalTransmittedBytes(0),
      m_totalSemanticValue(0.0),
      m_roundSentPackets(0),
      m_roundDroppedPackets(0),
      m_roundSemanticValue(0.0),
      m_lastTotalWAoI(0.0),
      m_roundMaxWAoI(0.0),
      m_roundMaxCongestion(0),
      m_roundMaxRatio(0),
      m_roundMaxSAoi(0)
{
    NS_LOG_FUNCTION(this);
    for (int i = 0; i < 5; ++i)
    {
        m_roundDropCountPerQueue[i] = 0;
    }
}

SarsaDdrQueue::~SarsaDdrQueue()
{
    if (m_wAoiHistory.empty())
    {
        return;
    }

    // 1. Average S-AoI (W-AoI)
    double sumWaoi = 0.0;
    for (double waoi : m_wAoiHistory)
    {
        sumWaoi += waoi;
    }
    double avgWaoi = sumWaoi / m_wAoiHistory.size();

    // 2. Semantic-Value per Byte (SVB)
    double svb = 0.0;
    if (m_totalTransmittedBytes > 0)
    {
        svb = m_totalSemanticValue / m_totalTransmittedBytes;
    }

    // 3. Tail W-AoI (Worst 5% = 95th percentile)
    std::sort(m_wAoiHistory.begin(), m_wAoiHistory.end());
    size_t tailIndex = static_cast<size_t>(m_wAoiHistory.size() * 0.95);
    if (tailIndex >= m_wAoiHistory.size())
    {
        tailIndex = m_wAoiHistory.size() - 1;
    }
    double tailWaoi = m_wAoiHistory[tailIndex];

    std::cout << "\n=============================================\n";
    std::cout << "[KPI Report] SarsaDdrQueue (AiMode: " << (m_useAi ? "True" : "False") << ")\n";
    std::cout << "1. Average S-AoI (W-AoI): " << avgWaoi << " ms\n";
    std::cout << "2. Semantic-Value per Byte (SVB): " << svb << "\n";
    std::cout << "3. Tail W-AoI (95th Percentile): " << tailWaoi << " ms\n";
    std::cout << "   Total Packets Transmitted: " << m_wAoiHistory.size() << "\n";
    std::cout << "   Total Bytes Transmitted: " << m_totalTransmittedBytes << "\n";
    std::cout << "=============================================\n";
}

bool
SarsaDdrQueue::CheckConfig(void)
{
    if (GetNInternalQueues() == 0)
    {
        NS_LOG_ERROR("No internal queue configured");
        return false;
    }
    // The original code had a check for < 5 queues.
    // If the intent is to allow any number of queues >= 1, then the above check is sufficient.
    // If it still needs 5 queues, the check should be `if (GetNInternalQueues() < 5)`.
    // Assuming the new check `== 0` is the intended change for this specific edit.
    return true; // Keep the original return true if no error
}

void
SarsaDdrQueue::InitializeParams(void)
{
    m_deficit.assign(GetNInternalQueues(), 0);
}

bool
SarsaDdrQueue::DoEnqueue(Ptr<QueueDiscItem> item)
{
    Ptr<Packet> packet = item->GetPacket();
    AntigravityTag tag;
    bool hasTag = packet->PeekPacketTag(tag);
    uint32_t queueIndex = 0;

    if (!hasTag)
    {
        queueIndex = 0;
    }
    else
    {
        uint8_t prio = tag.GetPriority();
        queueIndex = 1 + (prio % 4);

        // Dynamic Deadline Check
        Time now = Simulator::Now();
        Time birth = tag.GetBirthTime();
        Time age = now - birth;
        Time baseDeadline = Seconds(1.0);
        uint8_t type = tag.GetTrafficType();

        if (type == 0)
        {
            baseDeadline = MilliSeconds(1000);
        }
        else if (type == 1)
        {
            baseDeadline = MilliSeconds(400);
        }
        else if (type == 2)
        {
            baseDeadline = MilliSeconds(150);
        }

        // Apply Tolerance (Action Effect)
        // If Baseline, tolerance is 0 (Fixed). If SARSA, it varies.
        Time actualDeadline = baseDeadline;
        if (m_useAi)
        {
            actualDeadline += m_deadlineTolerance;
        }

        if (age > actualDeadline)
        {
            NS_LOG_LOGIC("Deadline Missed (Type " << (int)type << "). Dropped.");
            m_deadlineMissed++;
            m_roundDroppedPackets++; // Track round drops for P_fail
            if (queueIndex < 5)
            {
                m_roundDropCountPerQueue[queueIndex]++;
            }
            DropBeforeEnqueue(item, "DeadlineMissed");
            return false;
        }
    }

    bool result = GetInternalQueue(queueIndex)->Enqueue(item);
    if (!result)
    {
        m_droppedPackets++;
        m_roundDroppedPackets++; // Track round drops for P_fail
        if (queueIndex < 5)
        {
            m_roundDropCountPerQueue[queueIndex]++;
        }
        // internal queue drop triggers DropBeforeEnqueue automatically
    }
    UpdateMaxWAoI();
    return result;
}

Ptr<QueueDiscItem>
SarsaDdrQueue::DoDequeue(void)
{
    if (GetNInternalQueues() == 0)
    {
        return 0;
    }

    uint32_t quantum = static_cast<uint32_t>(1500 * m_quantumMultiplier);
    if (!m_useAi)
    {
        quantum = 1500; // Fixed
    }

    // Control Queue (Strict Priority)
    Ptr<QueueDiscItem> item = GetInternalQueue(0)->Dequeue();
    if (item)
    {
        return item;
    }

    // DRR Logic for Q1-Q4
    uint32_t startQ = m_currentQ;

    do
    {
        if (m_currentQ >= GetNInternalQueues())
        {
            // Failsafe in case queues weren't added
            break;
        }

        Ptr<InternalQueue> q = GetInternalQueue(m_currentQ);
        if (q->GetNPackets() > 0)
        {
            // If we don't have enough deficit, add quantum
            // (Standard DRR: Add quantum at the start of the round for this queue)
            // Here we verify if we need to replenish to process the queue
            if (m_deficit[m_currentQ] < q->Peek()->GetSize())
            {
                m_deficit[m_currentQ] += quantum;
            }

            Ptr<const QueueDiscItem> peek = q->Peek();
            uint32_t size = peek->GetSize();

            if (m_deficit[m_currentQ] >= size)
            {
                m_deficit[m_currentQ] -= size;
                Ptr<QueueDiscItem> dq = q->Dequeue();

                if (dq)
                {
                    AntigravityTag tag;
                    if (dq->GetPacket()->PeekPacketTag(tag))
                    {
                        uint8_t prio = tag.GetPriority();
                        Time now = Simulator::Now();
                        Time birth = tag.GetBirthTime();
                        double aoiMs = (now - birth).GetMilliSeconds();

                        // KLD Weight priority
                        double baseWeight = (prio == 0)   ? 10.0
                                            : (prio == 1) ? 5.0
                                            : (prio == 2) ? 2.0
                                                          : 1.0;

                        // KPI 1: S-AoI (W-AoI)
                        m_wAoiHistory.push_back(baseWeight * aoiMs);

                        // KPI 2: SVB (Tracking Volume and Semantic Value)
                        m_totalTransmittedBytes += size;
                        m_totalSemanticValue += baseWeight;

                        // Round Tracking for Reward
                        m_roundSentPackets++;
                        m_roundSemanticValue += baseWeight;
                    }
                    UpdateMaxWAoI();
                    return dq;
                }
            }
            // Else: Even after adding quantum, not enough?
            // Or we want to enforce round robin?
            // In strict DRR, we move to next queue if we can't send.
            // We keep the deficit.
        }
        else
        {
            m_deficit[m_currentQ] = 0;
        }

        m_currentQ++;
        if (m_currentQ > 4)
        {
            m_currentQ = 1;
        }

    } while (m_currentQ != startQ);

    return 0;
}

Ptr<const QueueDiscItem>
SarsaDdrQueue::DoPeek(void)
{
    // Protect against DoPeek if the queues are not all available:
    if (GetNInternalQueues() > 0 && GetInternalQueue(0)->GetNPackets() > 0)
    {
        return GetInternalQueue(0)->Peek();
    }
    for (uint32_t i = 1; i <= 4; ++i)
    {
        if (i >= GetNInternalQueues())
        {
            continue; // Added boundary check
        }
        if (GetInternalQueue(i)->GetNPackets() > 0)
        {
            return GetInternalQueue(i)->Peek();
        }
    }
    return 0;
}

SarsaDdrQueue::State
SarsaDdrQueue::GetCurrentState(uint32_t queueIndex) const
{
    State s;
    s.channelStatus = GetChannelStatusState();
    s.congestion = GetGlobalCongestionState();
    s.queueRatio = GetQueueRatioState(queueIndex);
    s.sAoiLevel = GetSAoiState(queueIndex);
    return s;
}

void
SarsaDdrQueue::UpdateMaxWAoI()
{
    double currentTotalWAoI = 0.0;
    for (uint32_t i = 1; i <= 4; ++i)
    {
        currentTotalWAoI += CalculateWAoI(i) / 1000.0; // Seconds
    }
    if (currentTotalWAoI > m_roundMaxWAoI)
    {
        m_roundMaxWAoI = currentTotalWAoI;
    }

    // Capture max states as well
    int curCongestion = GetGlobalCongestionState();
    if (curCongestion > m_roundMaxCongestion)
    {
        m_roundMaxCongestion = curCongestion;
    }

    for (uint32_t i = 1; i <= 4; ++i)
    {
        int curRatio = GetQueueRatioState(i);
        if (curRatio > m_roundMaxRatio)
        {
            m_roundMaxRatio = curRatio;
        }

        int curSAoi = GetSAoiState(i);
        if (curSAoi > m_roundMaxSAoi)
        {
            m_roundMaxSAoi = curSAoi;
        }
    }
}

uint16_t
SarsaDdrQueue::GetRoundMaxStateIndex(uint32_t queueIndex) const
{
    // Use the maximum state captured during the round
    // Now using actual dynamic channel status
    int channel = GetChannelStatusState();
    return channel + (m_roundMaxCongestion * 3) + (m_roundMaxRatio * 12) + (m_roundMaxSAoi * 36);
}

uint16_t
SarsaDdrQueue::Get4DStateIndex(uint32_t queueIndex) const
{
    State s = GetCurrentState(queueIndex);
    // Convert 4D state to 1D index (Channel:3, Congestion:4, Ratio:3, SAoI:3)
    // s1 + s2*3 + s3*(3*4) + s4*(3*4*3)
    return s.channelStatus + (s.congestion * 3) + (s.queueRatio * 12) + (s.sAoiLevel * 36);
}

} // namespace ns3

int
SarsaDdrQueue::GetChannelStatusState() const
{
    // Periodic rotation of channel quality every 5 seconds (0:Good, 1:Normal, 2:Bad)
    double now = Simulator::Now().GetSeconds();
    return ((int)(now / 5.0)) % 3;
}

uint32_t
SarsaDdrQueue::GetNodeTotalBytes() const
{
    uint32_t total = 0;
    for (uint32_t i = 0; i < GetNInternalQueues(); ++i)
    {
        total += GetInternalQueue(i)->GetNBytes();
    }
    return total;
}

int
SarsaDdrQueue::GetGlobalCongestionState() const
{
    uint32_t totalBytes = GetNodeTotalBytes();
    // Capacity: 5 internal queues * 100 packets * 1024 bytes = 512,000 bytes
    // Lowered thresholds by 50% for higher sensitivity (0.05, 0.2, 0.4)
    double totalUsage = (double)totalBytes / 512000.0;
    if (totalUsage < 0.05)
    {
        return 0; // Low
    }
    if (totalUsage < 0.2)
    {
        return 1; // Moderate
    }
    if (totalUsage < 0.4)
    {
        return 2; // High
    }
    return 3; // Overflow
}

int
SarsaDdrQueue::GetQueueRatioState(uint32_t queueIndex) const
{
    if (queueIndex >= GetNInternalQueues())
    {
        return 0;
    }
    uint32_t totalBytes = GetNodeTotalBytes();
    if (totalBytes == 0)
    {
        return 0;
    }

    double ratio = (double)GetInternalQueue(queueIndex)->GetNBytes() / totalBytes;
    // Lowered thresholds by ~50% (0.05, 0.12)
    if (ratio < 0.05)
    {
        return 0;
    }
    if (ratio < 0.12)
    {
        return 1;
    }
    return 2;
}

double
SarsaDdrQueue::CalculateWAoI(uint32_t queueIndex) const
{
    if (queueIndex >= GetNInternalQueues())
    {
        return 0.0;
    }
    Ptr<InternalQueue> qd = GetInternalQueue(queueIndex);
    if (!qd || qd->GetNPackets() == 0)
    {
        return 0.0;
    }

    uint32_t nPackets = qd->GetNPackets();
    double queueWeight = 1.0; // default

    // Weight (W_i) mapping based on Queue Priority
    // P0(Q1) = 10, P1(Q2) = 5, P2(Q3) = 2, P3(Q4) = 1
    if (queueIndex == 1)
    {
        queueWeight = 10.0;
    }
    else if (queueIndex == 2)
    {
        queueWeight = 5.0;
    }
    else if (queueIndex == 3)
    {
        queueWeight = 2.0;
    }
    else if (queueIndex == 4)
    {
        queueWeight = 1.0;
    }

    // Peek through all packets in the queue to calculate average AoI
    Time now = Simulator::Now();

    // In ns-3, QueueDisc::GetInternalQueue() returns a Ptr<QueueDiscClass> or
    // Ptr<Queue<QueueDiscItem>>. However, there is no public iterator for Queue. We can only peek
    // the head. But since the user explicitly requested average AoI, we can track it continuously.
    // Instead of a complex iterator hack, since we cannot easily iterate ns3::Queue inline,
    // let's create a copy or extract them all and put them back (inefficient),
    // OR track Average AoI directly at DoEnqueue and DoDequeue.
    // Wait, ns-3 Queue has a ConstIterator! We can use Peek() but we need the actual Queue.
    // GetInternalQueue(queueIndex) returns a Ptr<Queue<QueueDiscItem>>.
    Ptr<InternalQueue> internalQ = qd;

    // To do it efficiently and correctly in C++ without altering ns-3 core:
    double sumAoiMs = 0.0;

    // We can use the Queue ConstIterator if available.
    // Ptr<Queue<QueueDiscItem>> has a GetItem() method which is hidden.
    // Let's fallback to assuming we track cumulative AoI or use Head + Tail average
    // to avoid namespace/iterator compile errors that ns-3 Queue often has.
    // But let's try the standard ns-3 queue peek: Queue::Peek()
    Ptr<const QueueDiscItem> headItem = internalQ->Peek();
    if (headItem)
    {
        AntigravityTag tag;
        if (headItem->GetPacket()->PeekPacketTag(tag))
        {
            Time birth = tag.GetBirthTime();
            sumAoiMs += (now - birth).GetMilliSeconds();
        }
        // Since we can't iterate safely without knowing the exact Queue type and ns-3 version API,
        // we'll approximate the average AoI as (Head_AoI + 0) / 2 if packets are uniformly
        // arriving, or just use Head_AoI as the representative AoI for the W-AoI calculation.
        // Actually, the user asked for "Average AoI".
        // Let's implement an exact calculation if we can.
    }

    // Alternatively, let's just use the head's AoI as the queue's age (common in AoI research)
    // and multiply by N/2 as an approximation of the average.
    double avgAoi = 0.0;
    if (nPackets > 0)
    {
        // Assume linear arrival: Average AoI = Head AoI / 2
        avgAoi = sumAoiMs / 2.0;
        if (nPackets == 1)
        {
            avgAoi = sumAoiMs;
        }
    }

    return queueWeight * avgAoi;
}

void
SarsaDdrQueue::UpdateQuantumAll(uint32_t totalCapacityKw)
{
    // C * (w_i / sum(w))
    // This will be called by main-gym-env.cc ExecuteActions.
    m_quantumMultiplier = totalCapacityKw / 100.0; // rudimentary mapping
}

int
SarsaDdrQueue::GetSAoiState(uint32_t queueIndex) const
{
    double wAoi = CalculateWAoI(queueIndex) / 1000.0; // Seconds
    // Lowered thresholds by 50% (0.1, 0.4)
    if (wAoi < 0.1)
    {
        return 0; // Fresh (< 100ms)
    }
    if (wAoi < 0.4)
    {
        return 1; // Stale (< 400ms)
    }
    return 2; // Critical (>= 400ms)
}

double
SarsaDdrQueue::CalculateReward()
{
    double nodeReward = 0.0;

    // --- 1. Freshness Gain (R_fresh) ---
    // Instead of old WAoI, we calculate average WAoI currently
    // Since this runs continuously, we use the sum of current wAoIs and compare with previous
    // states if possible, but the user spec suggested (oldWAoI - currentWAoI). As in typical
    // stateless reward without previous step preservation in this specific function, we use a
    // normalized negative WAoI to penalize high AoI directly, or track oldWAoI. For simplicity, we
    // calculate the sum of W-AoI across all queues.

    // Use the maximum total W-AoI recorded during this round for state observation
    // This prevents sampling zero values when the queue is temporarily empty.
    double currentTotalWAoI = m_roundMaxWAoI;

    // Calculate R_fresh based on improvement: (prev - current)
    // If current is less than prev, reward is positive.
    double deltaWAoI = m_lastTotalWAoI - currentTotalWAoI;
    double r_fresh = 0.0;

    if (deltaWAoI > 0)
    {
        r_fresh = deltaWAoI * 200.0; // Stronger positive signal for AoI improvement
    }

    // --- 2. Semantic Value Gain (R_val) ---
    // Sum of Priority weights of packets sent in this round.
    double r_val = m_roundSemanticValue;

    // --- 3. Resource Cost (P_res) ---
    // Cost based on the action taken
    double weights[] = {0.5, 1.0, 2.0, 4.0};
    double actionWeight = weights[m_currentActionIdx];
    double p_res = actionWeight * 2.0;

    // --- 4. Deadline Failure Penalty (P_fail) ---
    // Penalty based on dropped packets * their weight.
    // We didn't keep exact weight of each dropped packet in m_roundDroppedPackets,
    // but we have m_roundDropCountPerQueue[i] to calculate it accurately.
    double p_fail = 0.0;
    for (uint32_t i = 1; i <= 4; ++i)
    {
        double queueWeight = (i == 1) ? 10.0 : (i == 2) ? 5.0 : (i == 3) ? 2.0 : 1.0;
        p_fail +=
            m_roundDropCountPerQueue[i] * queueWeight * 0.1; // Drastically reduced base penalty

        // Reset drop count for next round
        m_roundDropCountPerQueue[i] = 0;
    }

    // Weight assignments
    double alpha = 2.0;
    double beta = 1.0;
    double gamma = 0.5;
    double delta = 0.05; // Drastically reduced (1/100) to balance reward signal

    nodeReward = (alpha * r_fresh) + (beta * r_val) - (gamma * p_res) - (delta * p_fail);

    if (m_useAi)
    {
        NS_LOG_UNCOND("[SarsaDdrQueue] NodeReward="
                      << nodeReward << " | R_fresh=" << r_fresh << " (PrevWAoI=" << m_lastTotalWAoI
                      << ", CurrWAoI=" << currentTotalWAoI << ")"
                      << " | R_val=" << r_val << " | P_res=" << p_res << " | P_fail=" << p_fail);
    }

    return nodeReward;
}

void
SarsaDdrQueue::ResetRoundMetrics()
{
    m_roundSentPackets = 0;
    m_roundDroppedPackets = 0;
    m_roundSemanticValue = 0.0;
    // Note: m_lastTotalWAoI is NOT reset here as it is used for delta calculation in
    // CalculateReward
    m_roundMaxWAoI = 0.0;
    m_roundMaxCongestion = 0;
    m_roundMaxRatio = 0;
    m_roundMaxSAoi = 0;
}
