/* scratch/my-fanet/my-packet-tag.h */
#ifndef MY_PACKET_TAG_H
#define MY_PACKET_TAG_H

#include "ns3/nstime.h"
#include "ns3/tag.h"

using namespace ns3;

class MyPacketTag : public Tag
{
  public:
    static TypeId GetTypeId(void)
    {
        static TypeId tid =
            TypeId("ns3::MyPacketTag").SetParent<Tag>().AddConstructor<MyPacketTag>();
        return tid;
    }

    virtual TypeId GetInstanceTypeId(void) const
    {
        return GetTypeId();
    }

    virtual uint32_t GetSerializedSize(void) const
    {
        return sizeof(uint8_t) + sizeof(uint64_t);
    }

    virtual void Serialize(TagBuffer i) const
    {
        i.WriteU8(m_trafficClass);
        i.WriteU64(m_creationTime.GetNanoSeconds());
    }

    virtual void Deserialize(TagBuffer i)
    {
        m_trafficClass = i.ReadU8();
        m_creationTime = NanoSeconds(i.ReadU64());
    }

    virtual void Print(std::ostream& os) const
    {
        os << "TC=" << (uint32_t)m_trafficClass;
    }

    void SetTrafficClass(uint8_t tc)
    {
        m_trafficClass = tc;
    }

    uint8_t GetTrafficClass(void) const
    {
        return m_trafficClass;
    }

    void SetCreationTime(Time t)
    {
        m_creationTime = t;
    }

    Time GetCreationTime(void) const
    {
        return m_creationTime;
    }

  private:
    uint8_t m_trafficClass;
    Time m_creationTime;
};
#endif