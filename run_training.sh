#!/bin/bash

echo "=== SARSA-DRR AI Training ==="
echo ""

# Cleanup
pkill -f "main-ai-sim" 2>/dev/null || true
pkill -f "gym_agent.py" 2>/dev/null || true
sleep 1

# Start both simultaneously
echo "Starting NS-3 and Python..."
./ns3 run scratch/my-fanet/main-ai-sim &
NS3_PID=$!

sleep 0.5

python3 gym_agent.py &
PYTHON_PID=$!

echo "NS-3 PID: $NS3_PID"
echo "Python PID: $PYTHON_PID"
echo ""
echo "Waiting for completion..."

# Wait for Python to finish
wait $PYTHON_PID

# Cleanup NS-3
kill $NS3_PID 2>/dev/null || true

echo ""
echo "=== Training Complete ==="
echo "Check: fanet_report.txt, agent_stats.csv"
