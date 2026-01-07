/* scratch/my-fanet/fanet-queue-disc.h */
#ifndef FANET_QUEUE_DISC_H
#define FANET_QUEUE_DISC_H

// [1] Standard Libraries (MUST be first)
#include <cstdint>
#include <memory>
#include <new>
#include <string>
#include <vector>

// [2] NS-3 Modules
#include "ns3/nstime.h"
#include "ns3/object-factory.h"
#include "ns3/opengym-module.h"
#include "ns3/packet.h"
#include "ns3/queue-disc.h"
#include "ns3/simulator.h"

namespace ns3
{
class FanetGymManager; // Forward Declaration

class FanetQueueDisc : public QueueDisc
{
  public:
    static TypeId GetTypeId(void);
    FanetQueueDisc();
    virtual ~FanetQueueDisc();

  protected:
    virtual void DoDispose(void) override;
    virtual bool DoEnqueue(Ptr<QueueDiscItem> item) override;
    virtual Ptr<QueueDiscItem> DoDequeue(void) override;
    virtual Ptr<const QueueDiscItem> DoPeek(void) override;
    virtual bool CheckConfig(void) override;
    virtual void InitializeParams(void) override;

  public:
    // Neural Network Interface
    std::vector<float> GetStateVector();
    float GetLastReward();
    void SetMode(uint32_t mode);
    void SetGroupQuantum(uint32_t highQuantum, uint32_t lowQuantum);

    // OpenGym Interface (called by FanetGymManager)
    Ptr<OpenGymSpace> GetObservationSpace();
    Ptr<OpenGymSpace> GetActionSpace();
    Ptr<OpenGymDataContainer> GetObservation();
    float GetReward();
    bool GetGameOver();
    std::string GetExtraInfo();
    bool ExecuteActions(Ptr<OpenGymDataContainer> action);

  private:
    void ScheduleNextNotify();
    uint32_t GetQueueSizeBytes(uint8_t index);
    uint32_t GetGroupByteOccupancy(bool highGroup);

  private:
    // Queue Configuration
    static const uint32_t NUM_QUEUES = 9;    // 0=Control, 1-8=Data
    static const uint32_t CONTROL_QUEUE = 0; // Strict Priority queue

    // Parameters
    uint32_t m_maxQueueSize; // Packets per queue
    Time m_notifyInterval;   // AI update interval (10ms)
    Time m_maxAoI;           // Maximum Age of Information threshold

    // DRR State (for Queue 1-8)
    std::vector<uint32_t> m_deficit; // Deficit counter per queue
    std::vector<uint32_t> m_quantum; // Quantum per queue (AI-controlled)
    uint32_t m_currentQueue;         // Current queue in DRR round

    // Control Flags
    bool m_useAi;           // AI mode flag (true=AI, false=baseline)
    uint32_t m_baseQuantum; // Baseline quantum value (800 bytes)

    // State
    uint32_t m_currentMode; // AI action (quantum allocation strategy)
    EventId m_notifyEvent;
    Time m_lastDropTime; // Last packet drop timestamp

    // Delta tracking for observations
    uint32_t m_lastEnqueuedPackets; // For throughput delta
    uint32_t m_lastDroppedPackets;  // For drop delta

    // Group-wise Stats (Cumulative)
    uint32_t m_txHigh;   // Q5-8 Dequeued
    uint32_t m_txLow;    // Q1-4 Dequeued
    uint32_t m_dropHigh; // Q5-8 Dropped
    uint32_t m_dropLow;  // Q1-4 Dropped

    // Group-wise Stats (Last Interval Snapshot for Delta)
    uint32_t m_lastTxHigh;
    uint32_t m_lastTxLow;
    uint32_t m_lastDropHigh;
    uint32_t m_lastDropLow;

    // Lazy registration flag
    bool m_isRegistered; // Track if this queue is registered with manager
};

// =================================================================
// FanetGymManager: Singleton to bridge NS-3 and OpenGym
// =================================================================
class FanetGymManager : public OpenGymEnv
{
  public:
    static TypeId GetTypeId(void);
    static Ptr<FanetGymManager> GetInstance();

    void RegisterDisc(FanetQueueDisc* disc);
    void UnregisterDisc(FanetQueueDisc* disc);

    // Constructor must be public for CreateObject / AddConstructor
    FanetGymManager();
    virtual ~FanetGymManager();

    // OpenGym Interface (must be public for callback access)
    virtual Ptr<OpenGymSpace> GetObservationSpace();
    virtual Ptr<OpenGymSpace> GetActionSpace();
    virtual Ptr<OpenGymDataContainer> GetObservation();
    virtual float GetReward();
    virtual bool GetGameOver();
    virtual std::string GetExtraInfo();
    virtual bool ExecuteActions(Ptr<OpenGymDataContainer> action);

  private:
    virtual void DoDispose();

    void Notify();
    void ScheduleNextNotify();

  private:
    static Ptr<FanetGymManager> m_instance;
    std::vector<FanetQueueDisc*> m_discs; // Registered queue discs
    EventId m_notifyEvent;
    Time m_interval;
};

} // namespace ns3

#endif // FANET_QUEUE_DISC_H
