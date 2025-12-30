/* scratch/my-fanet/fanet-queue-disc.cc */
#include "fanet-queue-disc.h"

#include "my-packet-tag.h" // 태그 확인용

#include "ns3/drop-tail-queue.h"
#include "ns3/log.h"
#include "ns3/object-factory.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("FanetQueueDisc");
NS_OBJECT_ENSURE_REGISTERED(FanetQueueDisc);

TypeId
FanetQueueDisc::GetTypeId(void)
{
    static TypeId tid = TypeId("ns3::FanetQueueDisc")
                            .SetParent<QueueDisc>()
                            .SetGroupName("TrafficControl")
                            .AddConstructor<FanetQueueDisc>()
                            .AddAttribute("MaxPackets",
                                          "Max packets per band",
                                          UintegerValue(100),
                                          MakeUintegerAccessor(&FanetQueueDisc::m_maxPackets),
                                          MakeUintegerChecker<uint32_t>());
    return tid;
}

FanetQueueDisc::FanetQueueDisc()
    : QueueDisc(QueueDiscSizePolicy::MULTIPLE_QUEUES)
{
}

FanetQueueDisc::~FanetQueueDisc()
{
}

void
FanetQueueDisc::InitializeParams(void)
{
    // 9개의 큐 생성 (Band 0 ~ 8)
    if (GetNInternalQueues() == 0)
    {
        for (uint8_t i = 0; i < 9; ++i)
        {
            ObjectFactory factory;
            factory.SetTypeId("ns3::DropTailQueue<QueueDiscItem>");
            factory.Set("MaxSize", QueueSizeValue(QueueSize(QueueSizeUnit::PACKETS, m_maxPackets)));
            AddInternalQueue(factory.Create<InternalQueue>());
        }
    }

    // DRR 초기화
    m_drrPointer = 1;
    m_quantum[0] = 0; // 0번은 Strict Priority라 안 씀

    // 가중치 설정 (긴급 데이터는 더 많이 보낼 수 있게)
    for (int i = 1; i <= 8; ++i)
    {
        m_deficit[i] = 0;
        m_quantum[i] = 1000 + (8 - i) * 200;
    }
}

bool
FanetQueueDisc::CheckConfig(void)
{
    // CheckConfig is called BEFORE InitializeParams()
    // Queues will be created in InitializeParams, so just return true here
    return true;
}

// =================================================================
// [핵심 1] 입장 로직: 제어 패킷 VIP 대우 + 데이터 분류
// =================================================================
bool
FanetQueueDisc::DoEnqueue(Ptr<QueueDiscItem> item)
{
    Ptr<Packet> p = item->GetPacket();
    MyPacketTag tag;
    bool isDataPacket = p->PeekPacketTag(tag);

    // 1. 제어 패킷(ARP, AODV 등) -> Band 0 (무조건 입장)
    // 태그가 없으면 시스템이 만든 패킷으로 간주합니다.
    if (!isDataPacket)
    {
        // 0번 큐에 넣음.
        // *나중에 AI 넣을 때도 이 부분은 건드리지 마세요. (VIP 보호)*
        bool result = GetInternalQueue(0)->Enqueue(item);
        if (!result)
        {
            NS_LOG_WARN("Control Queue Full! Dropping critical packet.");
            DropBeforeEnqueue(item, "Control queue full");
        }
        return result;
    }

    // 2. 데이터 패킷 -> Band 1 ~ 8 (우선순위 매핑)
    // *나중에 여기에 AI 로직(If AI says Drop -> return false)을 추가하면 됩니다.*

    uint8_t priority = tag.GetTrafficClass(); // 0~7
    uint32_t bandIndex = (priority % 8) + 1;  // 1~8번 큐로 변환

    bool result = GetInternalQueue(bandIndex)->Enqueue(item);
    if (!result)
    {
        DropBeforeEnqueue(item, "Data queue full"); // 꽉 차서 버려짐
    }
    return result;
}

// =================================================================
// [핵심 2] 퇴장 로직: 제어 패킷 최우선 처리 (SP + DRR)
// =================================================================
Ptr<QueueDiscItem>
FanetQueueDisc::DoDequeue(void)
{
    // 1. Strict Priority: Band 0 (제어 패킷)
    // 0번 큐에 뭐가 있으면 무조건 그것부터 내보냅니다.
    if (GetInternalQueue(0)->GetNPackets() > 0)
    {
        return GetInternalQueue(0)->Dequeue();
    }

    // 2. DRR: Band 1 ~ 8 (데이터 패킷)
    // 0번이 비었을 때만 작동합니다.
    for (int i = 0; i < 8; ++i)
    {
        Ptr<InternalQueue> currentQueue = GetInternalQueue(m_drrPointer);

        if (currentQueue->GetNPackets() == 0)
        {
            m_deficit[m_drrPointer] = 0;
            m_drrPointer = (m_drrPointer % 8) + 1;
            if (m_drrPointer == 0)
            {
                m_drrPointer = 1;
            }
            continue;
        }

        if (m_deficit[m_drrPointer] == 0)
        {
            m_deficit[m_drrPointer] += m_quantum[m_drrPointer];
        }

        Ptr<const QueueDiscItem> item = currentQueue->Peek();
        uint32_t packetSize = item->GetSize();

        if (m_deficit[m_drrPointer] >= packetSize)
        {
            m_deficit[m_drrPointer] -= packetSize;
            return currentQueue->Dequeue();
        }
        else
        {
            m_drrPointer = (m_drrPointer % 8) + 1;
            if (m_drrPointer == 0)
            {
                m_drrPointer = 1;
            }
        }
    }

    return 0;
}

Ptr<const QueueDiscItem>
FanetQueueDisc::DoPeek(void)
{
    for (uint32_t i = 0; i < 9; ++i)
    {
        if (GetInternalQueue(i)->GetNPackets() > 0)
        {
            return GetInternalQueue(i)->Peek();
        }
    }
    return 0;
}

} // namespace ns3