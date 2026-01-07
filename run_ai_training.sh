#!/bin/bash

# SARSA-DRR AI Training Script
# Runs NS-3 simulation and Python agent simultaneously

echo "=== Starting SARSA-DRR AI Training ==="
echo ""

# Kill any existing processes on port 5555
echo "[1/3] Cleaning up port 5555..."
fuser -k 5555/tcp 2>/dev/null || true
sleep 1

# Start NS-3 in background
echo "[2/3] Starting NS-3 simulation..."
./ns3 run scratch/my-fanet/main-ai-sim > ns3_output.log 2>&1 &
NS3_PID=$!
echo "NS-3 PID: $NS3_PID"

# Wait for NS-3 to initialize (adjust if needed)
echo "Waiting for NS-3 to initialize..."
sleep 2

# Start Python agent
echo "[3/3] Starting Python agent..."
python3 gym_agent.py

# Wait for NS-3 to finish
echo ""
echo "Waiting for NS-3 to complete..."
wait $NS3_PID

echo ""
echo "=== Training Complete ==="
echo "NS-3 output saved to: ns3_output.log"
echo "Agent stats saved to: agent_stats.csv"
