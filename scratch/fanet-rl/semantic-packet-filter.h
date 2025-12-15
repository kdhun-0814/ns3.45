#ifndef SEMANTIC_PACKET_FILTER_H
#define SEMANTIC_PACKET_FILTER_H

#include "ns3/ipv4-header.h"
#include "ns3/nstime.h"
#include "ns3/packet.h"

#include <vector>

namespace ns3
{

/**
 * \brief Semantic Packet Filter & Classifier
 *
 * Functions:
 * 1. Classifier: Maps IP ToS (DSCP) to Priority Queue Index (0-7).
 * 2. Filter: Checks if Packet Deadline is exceeded.
 *
 * Priority Mapping (Tos -> Queue 0..7):
 * - Scalar (Normal/Urgent): Maps to High Priority (6, 7)
 * - Voice: Maps to Medium Priority (4, 5)
 * - Video: Maps to Low Priority (0-3)
 *
 * Deadlines:
 * - Configured per Priority Level.
 */
class SemanticPacketFilter
{
  public:
    SemanticPacketFilter();
    virtual ~SemanticPacketFilter();

    // Returns Queue Index (0-7).
    // Returns -1 if packet should be dropped (Deadline Exceeded).
    int Classify(Ptr<Packet> p);

    // Configuration
    void SetDeadline(uint8_t priority, Time deadline);
    Time GetDeadline(uint8_t priority) const;

  private:
    uint8_t TosToPriority(uint8_t tos);

    std::vector<Time> m_deadlines; // Index 0-7
};

} // namespace ns3

#endif /* SEMANTIC_PACKET_FILTER_H */
