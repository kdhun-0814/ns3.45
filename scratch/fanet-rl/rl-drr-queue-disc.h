#ifndef RL_DRR_QUEUE_DISC_H
#define RL_DRR_QUEUE_DISC_H

#include "ns3/object-factory.h"
#include "ns3/queue-disc.h"

#include <vector>

namespace ns3
{

class RlDrrQueueDisc : public QueueDisc
{
  public:
    static TypeId GetTypeId(void);
    RlDrrQueueDisc();
    virtual ~RlDrrQueueDisc();

    // Gym Interface methods
    uint32_t GetCongestionLevel();
    void ApplyAction(uint32_t action);
    double GetPdrHigh();
    double GetAvgAoiHigh();
    double GetThroughputLow();
    void ResetStats();

  protected:
    virtual bool DoEnqueue(Ptr<QueueDiscItem> item);
    virtual Ptr<QueueDiscItem> DoDequeue(void);
    virtual Ptr<const QueueDiscItem> DoPeek(void);
    virtual bool CheckConfig(void);
    virtual void InitializeParams(void);

  private:
    void UpdateQuantum(uint32_t action);

    uint32_t m_quantum[3]; // Simplified to 3 queues: High, Medium, Low
    int32_t m_deficit[3];  // Deficit counter
    uint32_t m_currentQueue;

    // Stats
    uint32_t m_highPriorityEnqueued;
    uint32_t m_highPriorityDequeued; // Approx for PDR
    double m_totalDelayHigh;
    uint32_t m_dequeuedCountHigh;
    uint32_t m_totalBytesLow;

    uint32_t m_baseQuantum;
};

} // namespace ns3

#endif
