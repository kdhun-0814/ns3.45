# NS-3 FANET AI Scheduler Implementation Summary

This document summarizes the SARSA-based AI scheduler implementation for FANET (Flying Ad-hoc Network) environment, designed to optimize Packet Delivery Ratio (PDR) and QoS differentiation.

## 1. Packet Generation & Priority Assignment (Source Node)
**Application Layer**
*   **Generation:** `FanetSenderApp` generates traffic at specified intervals (e.g., Scalar: 5s, Voice: 2s, Image: 8s).
*   **Classification:** Data types (`Scalar`, `Voice`, `Image`) are assigned a **Priority** level (1-8).
    *   **Scalar:** Small size (128B), High Priority.
    *   **Voice:** Medium size (512B), Medium Priority.
    *   **Image:** Large size (1400B), Low Priority.
*   **Tagging:** Priority information is embedded in the packet header using `SocketPriorityTag` for cross-layer communication.

## 2. Queuing & AI-based Scheduling (Traffic Control Layer)
**Traffic Control Layer (`FanetQueueDisc`)**
*   **Enqueue:** Packets enter one of 8 queues (Q1~Q8) based on their priority.
*   **Observation:** The RL Agent (SARSA) observes the queue state (Queue Length, Drop Rate, Channel Congestion, AoI) every 10ms (0.01s).
*   **Action:** The AI Agent determines the **Quantum (Transmission Allowance)** for each priority group based on the observation.
    *   *Example: "Congestion Detected -> Increase Quantum for P1 (High Priority), Decrease for P8 (Low Priority)."*
*   **Dequeue:** The DRR (Deficit Round Robin) scheduler dequeues packets based on the assigned Quantum, enforcing the AI's decision.

## 3. Route Discovery & Transmission Prep (Network & MAC Layer)
**Network & MAC Layer**
*   **Routing (AODV):** `AodvRoutingProtocol` checks for a route to the sink node. If unknown, it broadcasts **RREQ (Route Request)** packets.
*   **Channel Access:**
    *   **RTS/CTS Disabled:** To reduce overhead and improve PDR in high-traffic scenarios, RTS/CTS is disabled (Threshold set to 2346B).
    *   **802.11n Standard:** Utilizes `WIFI_STANDARD_80211n` with `HtMcs0` (BPSK) for robust transmission and standard compliance.

## 4. Wireless Transmission (Physical Layer)
**Physical Layer**
*   **Signal Propagation:** 
    *   `LogDistancePropagationLossModel`: Signal strength decays with distance.
    *   `NakagamiPropagationLossModel`: Simulates fading and multipath effects for realistic FANET environments.
*   **Interference & Collisions:** Packets may collide or be corrupted due to interference from other nodes.
*   **Reliability:** TxPower set to **30dBm (1W)** and `NistErrorRateModel` used to improve signal reliability.

## 5. Reception & Reporting (Sink Node)
**Sink Node**
*   **Reception:** Successfully decoded packets are passed up to the Application layer.
*   **Acknowledgement:** MAC layer sends ACK to the sender.
*   **Reporting:** `FanetStats` records metrics (PDR, Delay, Throughput, AoI) for each packet and updates `fanet_report.txt`.

---
## Goal: AI-Driven PDR Optimization
The Heuristic DRR often fails during congestion (Step 3 bottlenecks) causing queue overflows. The **AI Agent** preemptively manages congestion at Step 2 by selectively processing high-priority traffic and throttling low-priority traffic, maximizing total PDR and ensuring QoS for critical data.
