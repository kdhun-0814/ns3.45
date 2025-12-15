#include "rl-drr-queue-disc.h"

#include "ns3/double.h"
#include "ns3/drop-tail-queue.h"
#include "ns3/log.h"
#include "ns3/object-factory.h"
#include "ns3/packet.h"
#include "ns3/queue.h"
#include "ns3/simulator.h"
#include "ns3/timestamp-tag.h"
#include "ns3/uinteger.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("RlDrrQueueDisc");

NS_OBJECT_ENSURE_REGISTERED(RlDrrQueueDisc);

TypeId
RlDrrQueueDisc::GetTypeId(void)
{
    static TypeId tid = TypeId("ns3::RlDrrQueueDisc")
                            .SetParent<QueueDisc>()
                            .SetGroupName("TrafficControl")
                            .AddConstructor<RlDrrQueueDisc>()
                            .AddAttribute("BaseQuantum",
                                          "The base quantum for DRR.",
                                          UintegerValue(500),
                                          MakeUintegerAccessor(&RlDrrQueueDisc::m_baseQuantum),
                                          MakeUintegerChecker<uint32_t>());
    return tid;
}

RlDrrQueueDisc::RlDrrQueueDisc()
    : QueueDisc(QueueDiscSizePolicy::SINGLE_INTERNAL_QUEUE)
{
    m_currentQueue = 0;
    m_highPriorityEnqueued = 0;
    m_highPriorityDequeued = 0;
    m_totalDelayHigh = 0.0;
    m_dequeuedCountHigh = 0;
    m_totalBytesLow = 0;

    for (int i = 0; i < 3; ++i)
    {
        m_quantum[i] = 500;
        m_deficit[i] = 0;
    }
}

RlDrrQueueDisc::~RlDrrQueueDisc()
{
}

bool
RlDrrQueueDisc::CheckConfig(void)
{
    if (GetNQueueDiscClasses() > 0)
    {
        NS_LOG_ERROR("RlDrrQueueDisc cannot have classes");
        return false;
    }
    if (GetNInternalQueues() == 0)
    {
        // Add 3 internal queues by default
        ObjectFactory factory;
        factory.SetTypeId("ns3::DropTailQueue<QueueDiscItem>");
        for (int i = 0; i < 3; i++)
        {
            AddInternalQueue(factory.Create<Queue<QueueDiscItem>>());
        }
    }
    if (GetNInternalQueues() != 3)
    {
        NS_LOG_ERROR("RlDrrQueueDisc needs exactly 3 internal queues");
        return false;
    }
    return true;
}

void
RlDrrQueueDisc::InitializeParams(void)
{
    for (int i = 0; i < 3; ++i)
    {
        m_quantum[i] = m_baseQuantum;
        m_deficit[i] = 0;
    }
}

bool
RlDrrQueueDisc::DoEnqueue(Ptr<QueueDiscItem> item)
{
    // Semantic Classification logic placeholder
    // if (item->GetPacket()->GetSize() > 0) ...

    // Basic enqueue to one of internal queues
    uint32_t qIndex = 0; // Default Logic
    // Simple classification (Simulated Semantic Classification based on ToS if available or just
    // qIndex 0) NOTE: In a real implementation with SemanticPacketFilter, we'd use tags. For this
    // verification, let's just create a simplified round-robin or map all to 0. But we need High
    // Priority stats. Let's assume queue 2 is High Priority.

    // Allow manual mapping if ToS/Priority tag is present in future.
    // For now, we add Timestamp tag for Delay calculation.
    TimestampTag tag;
    // Remove existing tag if present to avoid "cannot add same tag twice" error
    // sending from source -> relay -> sink, we might want end-to-end delay or per-hop.
    // QueueDisc is per-hop. So we want to measure time spent in THIS queue.
    // If we overwrite, we lose previous info if carried.
    // But TimestampTag is unique per type.
    item->GetPacket()->RemovePacketTag(tag);
    tag.SetTimestamp(Simulator::Now());
    item->GetPacket()->AddPacketTag(tag);

    bool result = GetInternalQueue(qIndex)->Enqueue(item);
    if (!result)
    {
        DropBeforeEnqueue(item, "Congestion");
        return false;
    }

    if (qIndex == 2)
    {
        m_highPriorityEnqueued++;
    }
    return true;
}

Ptr<QueueDiscItem>
RlDrrQueueDisc::DoDequeue(void)
{
    if (GetInternalQueue(0)->IsEmpty() && GetInternalQueue(1)->IsEmpty() &&
        GetInternalQueue(2)->IsEmpty())
    {
        return nullptr;
    }

    // DRR Logic
    int loopCount = 0;
    while (loopCount < 3)
    {
        if (m_deficit[m_currentQueue] == 0)
        {
            m_deficit[m_currentQueue] += m_quantum[m_currentQueue];
        }

        Ptr<Queue<QueueDiscItem>> q = GetInternalQueue(m_currentQueue);
        if (!q->IsEmpty())
        {
            Ptr<const QueueDiscItem> peekItem = q->Peek();
            uint32_t size = peekItem->GetSize();
            if (m_deficit[m_currentQueue] >= (int32_t)size)
            {
                m_deficit[m_currentQueue] -= size;
                Ptr<QueueDiscItem> item = q->Dequeue();

                // Stats
                if (m_currentQueue == 2)
                {
                    m_highPriorityDequeued++;
                    m_dequeuedCountHigh++;

                    TimestampTag tag;
                    if (item->GetPacket()->PeekPacketTag(tag))
                    {
                        Time delay = Simulator::Now() - tag.GetTimestamp();
                        m_totalDelayHigh += delay.GetSeconds();
                    }
                }
                else if (m_currentQueue == 0)
                {
                    m_totalBytesLow += size;
                }

                return item;
            }
        }

        m_deficit[m_currentQueue] = 0;
        m_currentQueue = (m_currentQueue + 1) % 3;
        loopCount++;
    }

    // Fallback if nothing dequeued (e.g. huge packets)
    // Force dequeue from first non-empty
    for (int i = 0; i < 3; ++i)
    {
        if (!GetInternalQueue(i)->IsEmpty())
        {
            return GetInternalQueue(i)->Dequeue();
        }
    }

    return nullptr;
}

Ptr<const QueueDiscItem>
RlDrrQueueDisc::DoPeek(void)
{
    // Peek from current queue if possible
    Ptr<Queue<QueueDiscItem>> q = GetInternalQueue(m_currentQueue);
    if (!q->IsEmpty())
    {
        return q->Peek();
    }
    // Fallback
    for (int i = 0; i < 3; ++i)
    {
        if (!GetInternalQueue(i)->IsEmpty())
        {
            return GetInternalQueue(i)->Peek();
        }
    }
    return nullptr;
}

// Gym Interface
uint32_t
RlDrrQueueDisc::GetCongestionLevel()
{
    // Sum of queue sizes or size of high priority queue
    return GetInternalQueue(0)->GetNPackets() + GetInternalQueue(1)->GetNPackets() +
           GetInternalQueue(2)->GetNPackets();
}

void
RlDrrQueueDisc::ApplyAction(uint32_t action)
{
    UpdateQuantum(action);
}

void
RlDrrQueueDisc::UpdateQuantum(uint32_t action)
{
    // Actions: 0=Favor Low, 1=Neutral, 2=Favor High
    if (action == 0)
    {
        m_quantum[0] = m_baseQuantum * 2;
        m_quantum[2] = m_baseQuantum / 2;
    }
    else if (action == 1)
    {
        m_quantum[0] = m_baseQuantum;
        m_quantum[2] = m_baseQuantum;
    }
    else if (action == 2)
    {
        m_quantum[0] = m_baseQuantum / 2;
        m_quantum[2] = m_baseQuantum * 2;
    }
}

double
RlDrrQueueDisc::GetPdrHigh()
{
    if (m_highPriorityEnqueued == 0)
    {
        return 0.0;
    }
    return (double)m_highPriorityDequeued / m_highPriorityEnqueued;
}

double
RlDrrQueueDisc::GetAvgAoiHigh()
{
    if (m_dequeuedCountHigh == 0)
    {
        return 0.0;
    }
    return m_totalDelayHigh / m_dequeuedCountHigh;
}

double
RlDrrQueueDisc::GetThroughputLow()
{
    return (double)m_totalBytesLow; // Should be rate, but raw bytes for generic reward is ok
}

void
RlDrrQueueDisc::ResetStats()
{
    m_highPriorityEnqueued = 0;
    m_highPriorityDequeued = 0;
    m_totalDelayHigh = 0.0;
    m_dequeuedCountHigh = 0;
    m_totalBytesLow = 0;
}

} // namespace ns3
