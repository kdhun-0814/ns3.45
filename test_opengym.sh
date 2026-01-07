#!/bin/bash

echo "=== Testing OpenGym Example ==="

# Kill existing processes
pkill -9 -f "gym_agent" 2>/dev/null
pkill -9 -f "sim.cc" 2>/dev/null
fuser -k 5555/tcp 2>/dev/null
sleep 2

# Run example
cd contrib/opengym/examples/opengym
echo "Running OpenGym example..."
python3 test.py --start=1 --iterations=1
