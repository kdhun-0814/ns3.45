#ifndef FANET_QUEUE_DISC_H
#define FANET_QUEUE_DISC_H

#include "ns3/nstime.h"
#include "ns3/queue-disc.h"
#include "ns3/random-variable-stream.h"

#include <map>
#include <tuple>
#include <vector>

namespace ns3
{

class SarsaDdrQueue : public QueueDisc
{
  public:
    static TypeId GetTypeId(void);
    SarsaDdrQueue();
    virtual ~SarsaDdrQueue();

    // State Variables (108 States: 3x4x3x3)
    struct State
    {
        int channelStatus; // 0: Good, 1: Normal, 2: Bad
        int congestion;    // 0: ~33%, 1: ~66%, 2: ~100%, 3: Overflow
        int queueRatio;    // 0: Under, 1: Normal, 2: Over
        int sAoiLevel;     // 0: Fresh, 1: Stale, 2: Critical

        bool operator<(const State& other) const
        {
            return std::tie(channelStatus, congestion, queueRatio, sAoiLevel) <
                   std::tie(other.channelStatus,
                            other.congestion,
                            other.queueRatio,
                            other.sAoiLevel);
        }
    };

    // Action Applicator
    void UpdateQuantumAll(uint32_t totalCapacityKw);

    uint32_t m_currentQ;

    // Helpers for 4D State Extraction
    int GetChannelStatusState() const;
    int GetGlobalCongestionState() const;
    int GetQueueRatioState(uint32_t queueIndex) const;
    int GetSAoiState(uint32_t queueIndex) const;
    uint16_t Get4DStateIndex(uint32_t queueIndex) const;
    State GetCurrentState(uint32_t queueIndex) const;

    // Reward Calculation
    uint32_t m_roundDropCountPerQueue[5];
    double CalculateReward();
    void ResetRoundMetrics();

    // Helper for Total bytes across all internal queues
    uint32_t GetNodeTotalBytes() const;
    double CalculateWAoI(uint32_t queueIndex) const;
    void UpdateMaxWAoI();
    uint16_t GetRoundMaxStateIndex(uint32_t queueIndex) const;

  protected:
    virtual bool DoEnqueue(Ptr<QueueDiscItem> item);
    virtual Ptr<QueueDiscItem> DoDequeue(void);
    virtual Ptr<const QueueDiscItem> DoPeek(void);
    virtual bool CheckConfig(void);
    virtual void InitializeParams(void);

  private:
    // SARSA Hyperparameters
    double m_alpha;
    double m_gamma;
    double m_epsilon;

    // Simulation Control
    double m_quantumMultiplier;
    Time m_deadlineTolerance;
    bool m_useAi;
    uint8_t m_currentActionIdx;

    // Action and Rewards
    double m_lastReward;

    // DRR Helper
    std::vector<uint32_t> m_deficit;
    uint32_t m_droppedPackets;
    uint32_t m_deadlineMissed;

    // KPI Tracking
    std::vector<double> m_wAoiHistory;
    uint32_t m_totalTransmittedBytes;
    double m_totalSemanticValue;

    // Round Tracking for Reward
    uint32_t m_roundSentPackets;
    uint32_t m_roundDroppedPackets;
    double m_roundSemanticValue;
    double m_lastTotalWAoI;
    double m_roundMaxWAoI;
    int m_roundMaxCongestion;
    int m_roundMaxRatio;
    int m_roundMaxSAoi;
};

} // namespace ns3

#endif // FANET_QUEUE_DISC_H
