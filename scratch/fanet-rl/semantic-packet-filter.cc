#include "semantic-packet-filter.h"

#include "ns3/ipv4-header.h"
#include "ns3/log.h"
#include "ns3/simulator.h"
#include "ns3/timestamp-tag.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("SemanticPacketFilter");

SemanticPacketFilter::SemanticPacketFilter()
{
    // Default Deadlines (example values)
    // 0-3 (Video/Background): 500ms
    // 4-5 (Voice): 100ms
    // 6-7 (Scalar/Urgent): 50ms - 200ms
    m_deadlines.resize(8, Seconds(0.5)); // Default 500ms

    m_deadlines[7] = MilliSeconds(50);
    m_deadlines[6] = MilliSeconds(100);
    m_deadlines[5] = MilliSeconds(100);
    m_deadlines[4] = MilliSeconds(150);
    m_deadlines[3] = MilliSeconds(200);
    // ...
}

SemanticPacketFilter::~SemanticPacketFilter()
{
}

void
SemanticPacketFilter::SetDeadline(uint8_t priority, Time deadline)
{
    if (priority < 8)
    {
        m_deadlines[priority] = deadline;
    }
}

Time
SemanticPacketFilter::GetDeadline(uint8_t priority) const
{
    if (priority < 8)
    {
        return m_deadlines[priority];
    }
    return Seconds(0);
}

uint8_t
SemanticPacketFilter::TosToPriority(uint8_t tos)
{
    // Simple Mapping based on 3 MSB (Precedence)
    // ToS structure: PPP DTR ECN
    // We use top 3 bits as priority 0-7
    return (tos >> 5) & 0x07;
}

int
SemanticPacketFilter::Classify(Ptr<Packet> p)
{
    // 1. Peek IPv4 Header to get ToS
    Ipv4Header ipHeader;
    // Note: Peeking header might be tricky if it's not the first header or LLC/Snap is present.
    // Assuming QueueDisc sees IP packet.
    // Actually, usually QueueDisc receives L3 packet with L2 header added or removed?
    // In ns-3, TrafficControlLayer receives packets from L3 (RouteOutput) before L2. So IP header
    // is there. BUT, usually we PeekHeader.

    if (p->PeekHeader(ipHeader))
    {
        uint8_t tos = ipHeader.GetTos();
        uint8_t prio = TosToPriority(tos);

        // 2. Check Deadline
        // We need TimestampTag to calculate Age.
        // If not present, assume fresh.
        TimestampTag tag;
        if (p->PeekPacketTag(tag))
        {
            Time birth = tag.GetTimestamp();
            Time now = Simulator::Now();
            Time age = now - birth;

            if (age > m_deadlines[prio])
            {
                NS_LOG_INFO("Drop Priority " << (int)prio << " Age " << age.GetSeconds() << " > "
                                             << m_deadlines[prio].GetSeconds());
                return -1; // Drop
            }
        }

        return prio;
    }

    // Non-IP packet or fail to Parse? Default to 0.
    return 0;
}

} // namespace ns3
