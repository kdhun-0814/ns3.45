/* scratch/my-fanet/my-packet-tag.h */
#ifndef MY_PACKET_TAG_H
#define MY_PACKET_TAG_H

#include "ns3/nstime.h"
#include "ns3/object.h"
#include "ns3/packet.h"
#include "ns3/tag.h"

namespace ns3
{

class MyPacketTag : public Tag
{
  public:
    static TypeId GetTypeId(void);
    virtual TypeId GetInstanceTypeId(void) const;
    virtual uint32_t GetSerializedSize(void) const;
    virtual void Serialize(TagBuffer i) const;
    virtual void Deserialize(TagBuffer i);
    virtual void Print(std::ostream& os) const;

    MyPacketTag();

    // Setters
    void SetTrafficClass(uint8_t tc);
    void SetDataType(uint8_t type);
    void SetCreationTime(Time t);
    void SetDeadline(Time t);
    void SetSensorValue(double val);
    void SetEventProb(double prob);
    void SetHasROI(bool roi);

    // Getters
    uint8_t GetTrafficClass(void) const;
    uint8_t GetDataType(void) const;
    Time GetCreationTime(void) const;
    Time GetDeadline(void) const;
    double GetSensorValue(void) const;
    double GetEventProb(void) const;
    bool GetHasROI(void) const;

  private:
    uint8_t m_trafficClass; // 0-7
    uint8_t m_dataType;     // 0:Scalar, 1:Voice, 2:Image
    Time m_creationTime;
    Time m_deadline;
    double m_sensorValue;
    double m_eventProb;
    bool m_hasROI;
};

} // namespace ns3

#endif
