#!/usr/bin/env python3
# -*- coding: utf-8 -*-

import gym
import ns3gym
from ns3gym import ns3env
import numpy as np
import random

__author__ = "Antigravity"
__copyright__ = "Copyright 2025"

# SARSA Agent
class SarsaAgent:
    def __init__(self, state_size, action_size, alpha=0.1, gamma=0.9, epsilon=0.1):
        self.q_table = np.zeros((state_size, action_size))
        self.alpha = alpha
        self.gamma = gamma
        self.epsilon = epsilon
        self.action_size = action_size

    def get_action(self, state):
        # Flatten state if it's a list/array
        s_idx = self._state_to_index(state)
        
        if random.uniform(0, 1) < self.epsilon:
            return random.randint(0, self.action_size - 1)
        else:
            return np.argmax(self.q_table[s_idx])

    def update(self, state, action, reward, next_state, next_action):
        s_idx = self._state_to_index(state)
        ns_idx = self._state_to_index(next_state)
        
        q_current = self.q_table[s_idx][action]
        q_next = self.q_table[ns_idx][next_action]
        
        # SARSA Update Rule
        # Q(S,A) <- Q(S,A) + alpha * [R + gamma * Q(S',A') - Q(S,A)]
        self.q_table[s_idx][action] = q_current + self.alpha * (reward + self.gamma * q_next - q_current)

    def _state_to_index(self, state):
        # State is [Congestion(0-2), Channel(0-1)]
        # Map to 0..5
        # Index = Congestion * 2 + Channel
        # Assuming state comes as list or array
        cong = int(state[0])
        chan = int(state[1])
        return cong * 2 + chan

def main():
    env = ns3env.Ns3Env(port=0, startSim=True, simSeed=0, simArgs={"--routing": "AODV"}, debug=False)
    env.reset()

    # State: Box(2) -> [Congestion, Channel]
    # Action: Discrete(3)
    state_size = 6 # 3 * 2
    action_size = 3
    
    agent = SarsaAgent(state_size, action_size)
    
    # Initial State
    state = env.observation_space.sample() # or env.reset() returns obs? ns3gym reset returns None usually or obs?
    # ns3gym reset logic varies, let's wait for first obs.
    obs = env.reset()
    if obs is None: obs = [0, 0] # Fallback
    
    action = agent.get_action(obs)
    
    step_count = 0
    total_reward = 0
    
    try:
        while True:
            step_count += 1
            
            # Step
            next_obs, reward, done, info = env.step(action)
            
            # Next Action (SARSA needs next action before update)
            next_action = agent.get_action(next_obs)
            
            # Update
            agent.update(obs, action, reward, next_obs, next_action)
            
            total_reward += reward
            print(f"Step {step_count}: State {obs} -> Action {action} -> Reward {reward:.4f} -> NextState {next_obs}")
            
            obs = next_obs
            action = next_action
            
            if done:
                break
                
    except KeyboardInterrupt:
        print("Stopped by user")
    finally:
        print("Closing Environment")
        env.close()

if __name__ == "__main__":
    main()
