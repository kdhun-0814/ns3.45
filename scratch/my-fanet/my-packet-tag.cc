/* scratch/my-fanet/my-packet-tag.cc */
#include "my-packet-tag.h"

#include "ns3/log.h"
#include "ns3/simulator.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("MyPacketTag");

TypeId
MyPacketTag::GetTypeId(void)
{
    static TypeId tid = TypeId("ns3::MyPacketTag").SetParent<Tag>().AddConstructor<MyPacketTag>();
    return tid;
}

TypeId
MyPacketTag::GetInstanceTypeId(void) const
{
    return GetTypeId();
}

MyPacketTag::MyPacketTag()
    : m_trafficClass(0),
      m_dataType(0),
      m_creationTime(Seconds(0)),
      m_deadline(Seconds(0)),
      m_sensorValue(0.0),
      m_eventProb(0.0),
      m_hasROI(false)
{
}

uint32_t
MyPacketTag::GetSerializedSize(void) const
{
    return 1 + 1 + 8 + 8 + 8 + 8 +
           1; // 1(TC) + 1(Type) + 8(Time) + 8(Time) + 8(Double) + 8(Double) + 1(Bool)
}

void
MyPacketTag::Serialize(TagBuffer i) const
{
    i.WriteU8(m_trafficClass);
    i.WriteU8(m_dataType);
    i.WriteDouble(m_creationTime.GetSeconds());
    i.WriteDouble(m_deadline.GetSeconds());
    i.WriteDouble(m_sensorValue);
    i.WriteDouble(m_eventProb);
    i.WriteU8(m_hasROI ? 1 : 0);
}

void
MyPacketTag::Deserialize(TagBuffer i)
{
    m_trafficClass = i.ReadU8();
    m_dataType = i.ReadU8();
    m_creationTime = Seconds(i.ReadDouble());
    m_deadline = Seconds(i.ReadDouble());
    m_sensorValue = i.ReadDouble();
    m_eventProb = i.ReadDouble();
    m_hasROI = (i.ReadU8() == 1);
}

void
MyPacketTag::Print(std::ostream& os) const
{
    os << "TC=" << (int)m_trafficClass << " Type=" << (int)m_dataType << " Val=" << m_sensorValue;
}

void
MyPacketTag::SetTrafficClass(uint8_t tc)
{
    m_trafficClass = tc;
}

void
MyPacketTag::SetDataType(uint8_t type)
{
    m_dataType = type;
}

void
MyPacketTag::SetCreationTime(Time t)
{
    m_creationTime = t;
}

void
MyPacketTag::SetDeadline(Time t)
{
    m_deadline = t;
}

void
MyPacketTag::SetSensorValue(double val)
{
    m_sensorValue = val;
}

void
MyPacketTag::SetEventProb(double prob)
{
    m_eventProb = prob;
}

void
MyPacketTag::SetHasROI(bool roi)
{
    m_hasROI = roi;
}

uint8_t
MyPacketTag::GetTrafficClass(void) const
{
    return m_trafficClass;
}

uint8_t
MyPacketTag::GetDataType(void) const
{
    return m_dataType;
}

Time
MyPacketTag::GetCreationTime(void) const
{
    return m_creationTime;
}

Time
MyPacketTag::GetDeadline(void) const
{
    return m_deadline;
}

double
MyPacketTag::GetSensorValue(void) const
{
    return m_sensorValue;
}

double
MyPacketTag::GetEventProb(void) const
{
    return m_eventProb;
}

bool
MyPacketTag::GetHasROI(void) const
{
    return m_hasROI;
}

} // namespace ns3
