#ifndef FANET_GYM_ENV_H
#define FANET_GYM_ENV_H

#include "ns3/core-module.h"
#include "ns3/network-module.h"

// OpenGym Check: Since we are not sure if installed, we might safeguard it.
// However, assuming user will install it or has it.
// If compiling fails, user must install ns3-gym (contrib/opengym).
#include "rl-drr-queue-disc.h"

#include "ns3/opengym-module.h"

namespace ns3
{

/**
 * \brief FANET Gym Environment for RL-DRR
 *
 * Interacts with Python Agent via OpenGym.
 * - Observation: [GroupCongestion, ChannelStatus]
 * - Action: [QuantumRatio]
 * - Reward: Calculated based on PDR, AoI, Throughput.
 */
class FanetGymEnv : public OpenGymEnv
{
  public:
    static TypeId GetTypeId(void);
    FanetGymEnv();
    virtual ~FanetGymEnv();

    // Inherited from OpenGymEnv
    virtual Ptr<OpenGymSpace> GetObservationSpace();
    virtual Ptr<OpenGymSpace> GetActionSpace();
    virtual Ptr<OpenGymDataContainer> GetObservation();
    virtual float GetReward();
    virtual bool GetGameOver();
    virtual std::string GetExtraInfo();
    virtual bool ExecuteActions(Ptr<OpenGymDataContainer> action);

    void SetQueueDisc(Ptr<RlDrrQueueDisc> queueDisc);

  private:
    Ptr<RlDrrQueueDisc> m_queueDisc;
    float m_lastReward;
};

} // namespace ns3

#endif /* FANET_GYM_ENV_H */
