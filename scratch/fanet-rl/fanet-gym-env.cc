#include "fanet-gym-env.h"

#include "ns3/double.h"
#include "ns3/log.h"

namespace ns3
{

NS_LOG_COMPONENT_DEFINE("FanetGymEnv");
NS_OBJECT_ENSURE_REGISTERED(FanetGymEnv);

TypeId
FanetGymEnv::GetTypeId(void)
{
    static TypeId tid =
        TypeId("ns3::FanetGymEnv").SetParent<OpenGymEnv>().AddConstructor<FanetGymEnv>();
    return tid;
}

FanetGymEnv::FanetGymEnv()
{
    SetOpenGymInterface(OpenGymInterface::Get());
}

FanetGymEnv::~FanetGymEnv()
{
}

void
FanetGymEnv::SetQueueDisc(Ptr<RlDrrQueueDisc> queueDisc)
{
    m_queueDisc = queueDisc;
}

Ptr<OpenGymSpace>
FanetGymEnv::GetObservationSpace()
{
    // Observation: discrete state? Or box?
    // User defined state as Discrete(6): [Congestion(0,1,2)][Channel(0,1)]
    // Or Vector of size 2.
    // Let's use Box(2) with integers since ns3gym supports Box better typically, or Discrete.

    // State 0: Congestion Level (0-2)
    // State 1: Channel Status (0-1)
    std::vector<uint32_t> shape = {2};
    std::string dtype = TypeNameGet<uint32_t>();

    // Using BoxSpace as general container
    Ptr<OpenGymBoxSpace> space = CreateObject<OpenGymBoxSpace>(0.0, 3.0, shape, dtype);
    return space;
}

Ptr<OpenGymSpace>
FanetGymEnv::GetActionSpace()
{
    // Action: Discrete (3) - {FavorLow, Neutral, FavorHigh}
    uint32_t actionSize = 3;
    return CreateObject<OpenGymDiscreteSpace>(actionSize);
}

Ptr<OpenGymDataContainer>
FanetGymEnv::GetObservation()
{
    std::vector<uint32_t> shape = {2};
    Ptr<OpenGymBoxContainer<uint32_t>> box = CreateObject<OpenGymBoxContainer<uint32_t>>(shape);

    if (m_queueDisc)
    {
        // Get State from QueueDisc
        // Note: We need to expose a method in RlDrrQueueDisc to get state details
        // Assume RlDrrQueueDisc has GetCongestionState() and GetChannelState()
        // Or simply GetStateID() and we decode it.

        // Let's implement RlDrrQueueDisc::GetCongestionLevel() in Refactor
        int congestion = m_queueDisc->GetCongestionLevel();
        int channel = 0; // Mock channel support for now

        box->AddValue(congestion);
        box->AddValue(channel);
    }
    else
    {
        box->AddValue(0);
        box->AddValue(0);
    }

    return box;
}

float
FanetGymEnv::GetReward()
{
    if (!m_queueDisc)
    {
        return 0.0;
    }

    // Mathematical Formula:
    // Rt = alpha * PDR(Qhigh) − beta/T * sum(W_k * Age_k) + gamma * log(1 + Thru_low)

    // Alpha, Beta, Gamma defined here or in QueueDisc? Let's assume passed from Agent config or
    // fixed.
    double alpha = 1.0;
    double beta = 0.5;
    double gamma = 0.5;

    // PDR(High)
    double pdrHigh = m_queueDisc->GetPdrHigh(); // Need these Getters

    // Age Cost (Timeliness)
    double ageCost = m_queueDisc->GetAvgAoiHigh(); // Simplified sum/T

    // Throughput(Low)
    double thruLow = m_queueDisc->GetThroughputLow();

    double reward = (alpha * pdrHigh) - (beta * ageCost) + (gamma * std::log(1.0 + thruLow));

    m_lastReward = (float)reward;
    return m_lastReward;
}

bool
FanetGymEnv::GetGameOver()
{
    // Simulation ends by time, not game over condition usually
    return false;
}

std::string
FanetGymEnv::GetExtraInfo()
{
    std::string info = "StepReward: " + std::to_string(m_lastReward);
    return info;
}

bool
FanetGymEnv::ExecuteActions(Ptr<OpenGymDataContainer> action)
{
    if (!m_queueDisc)
    {
        return false;
    }

    // Action is Discrete(3) -> 0, 1, 2
    Ptr<OpenGymDiscreteContainer> discreteAction = DynamicCast<OpenGymDiscreteContainer>(action);
    uint32_t a = discreteAction->GetValue();

    m_queueDisc->ApplyAction(a);
    return true;
}

} // namespace ns3
