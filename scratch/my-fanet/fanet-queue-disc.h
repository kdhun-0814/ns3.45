/* scratch/my-fanet/fanet-queue-disc.h */
#ifndef FANET_QUEUE_DISC_H
#define FANET_QUEUE_DISC_H

#include "ns3/packet.h"
#include "ns3/queue-disc.h"

namespace ns3
{

class FanetQueueDisc : public QueueDisc
{
  public:
    static TypeId GetTypeId(void);
    FanetQueueDisc();
    virtual ~FanetQueueDisc();

  protected:
    // 패킷 분류 및 Enqueue (여기에 제어 패킷 보호 로직 들어감)
    virtual bool DoEnqueue(Ptr<QueueDiscItem> item);

    // 패킷 스케줄링 및 Dequeue (SP + DRR)
    virtual Ptr<QueueDiscItem> DoDequeue(void);

    virtual Ptr<const QueueDiscItem> DoPeek(void);
    virtual bool CheckConfig(void);
    virtual void InitializeParams(void);

  private:
    uint32_t m_maxPackets; // 큐당 용량

    // DRR 변수
    uint32_t m_quantum[9];
    uint32_t m_deficit[9];
    uint8_t m_drrPointer;
};

} // namespace ns3

#endif