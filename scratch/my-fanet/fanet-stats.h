#ifndef FANET_STATS_H
#define FANET_STATS_H

#include "ns3/log.h"
#include "ns3/nstime.h"

#include <iomanip>
#include <iostream>
#include <map>
#include <vector>

namespace ns3
{

class FanetStats
{
  public:
    static FanetStats& Get()
    {
        static FanetStats instance;
        return instance;
    }

    // Reset stats
    void Reset()
    {
        m_txCountType.clear();
        m_rxCountType.clear();
        m_delaySumType.clear();

        m_txCountPrio.clear();
        m_rxCountPrio.clear();
        m_delaySumPrio.clear();
    }

    // Application calls this when sending a packet
    void IncTx(uint8_t dataType, uint8_t priority)
    {
        m_txCountType[dataType]++;
        m_txCountPrio[priority]++;
    }

    // Sink calls this when receiving a packet
    void IncRx(uint8_t dataType, uint8_t priority, Time delay)
    {
        m_rxCountType[dataType]++;
        m_delaySumType[dataType] += delay.GetSeconds();

        m_rxCountPrio[priority]++;
        m_delaySumPrio[priority] += delay.GetSeconds();
    }

    void PrintReport(std::ostream& os)
    {
        os << "\n=== FANET Simulation Statistics ===\n";

        // Per Data Type Stats
        os << "\n[Statistics by Data Type (0:Scalar, 1:Voice, 2:Image)]\n";
        os << std::left << std::setw(10) << "Type" << std::setw(10) << "Tx" << std::setw(10) << "Rx"
           << std::setw(10) << "PDR(%)" << std::setw(15) << "AvgDelay(s)" << "\n";

        // Assuming known types 0, 1, 2
        for (uint8_t t = 0; t <= 2; ++t)
        {
            uint32_t tx = m_txCountType[t];
            uint32_t rx = m_rxCountType[t];
            double pdr = (tx > 0) ? (double)rx / tx * 100.0 : 0.0;
            double avgDelay = (rx > 0) ? m_delaySumType[t] / rx : 0.0;

            os << std::left << std::setw(10) << (int)t << std::setw(10) << tx << std::setw(10) << rx
               << std::setw(10) << std::fixed << std::setprecision(2) << pdr << std::setw(15)
               << std::fixed << std::setprecision(4) << avgDelay << "\n";
        }

        // Per Priority Stats
        os << "\n[Statistics by Priority (1-8)]\n";
        os << std::left << std::setw(10) << "Priority" << std::setw(10) << "Tx" << std::setw(10)
           << "Rx" << std::setw(10) << "PDR(%)" << std::setw(15) << "AvgDelay(s)" << "\n";

        for (uint8_t p = 1; p <= 8; ++p)
        {
            uint32_t tx = m_txCountPrio[p];
            uint32_t rx = m_rxCountPrio[p];
            double pdr = (tx > 0) ? (double)rx / tx * 100.0 : 0.0;
            double avgDelay = (rx > 0) ? m_delaySumPrio[p] / rx : 0.0;

            os << std::left << std::setw(10) << (int)p << std::setw(10) << tx << std::setw(10) << rx
               << std::setw(10) << std::fixed << std::setprecision(2) << pdr << std::setw(15)
               << std::fixed << std::setprecision(4) << avgDelay << "\n";
        }
        os << "===================================\n";
    }

  private:
    FanetStats()
    {
    } // Constructor private for Singleton

    // Data structures
    std::map<uint8_t, uint32_t> m_txCountType;
    std::map<uint8_t, uint32_t> m_rxCountType;
    std::map<uint8_t, double> m_delaySumType;

    std::map<uint8_t, uint32_t> m_txCountPrio;
    std::map<uint8_t, uint32_t> m_rxCountPrio;
    std::map<uint8_t, double> m_delaySumPrio;
};

} // namespace ns3

#endif // FANET_STATS_H
