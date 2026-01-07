import gym
import numpy as np
import os
import subprocess
import time
import sys
import math

# ns3gym 모듈 임포트 (경로 설정)
try:
    from ns3gym import ns3env
except ImportError:
    # Adjust this path if your actual location differs
    sys.path.append(os.path.abspath(os.path.join(os.getcwd(), "contrib/opengym/model/ns3gym")))
    from ns3gym import ns3env

from gym import spaces

# -----------------------------------------------------------------------
# [IQL Agent Class] - SARSA Implementation
# -----------------------------------------------------------------------
class IQLAgent:
    def __init__(self, num_nodes=16, action_dim=5):
        self.num_nodes = num_nodes
        self.action_dim = action_dim # 0~4 (Modes: Fair, SlightHigh, Balanced, HeavyHigh, Emergency)
        
        # SARSA / Q-Learning Hyperparameters
        self.learning_rate = 0.1
        self.discount_factor = 0.95
        self.epsilon = 1.0
        self.epsilon_decay = 0.995
        self.epsilon_min = 0.01
        
        # Q-Table
        # Key: State Tuple (LowCongestion, HighCongestion)
        # Value: (16, 5) Numpy Array
        self.q_table = {}

    def get_state_key(self, observation, agent_idx):
        # Observation per agent: [LowLvl, HighLvl, ChanState, TxHigh, DropHigh, TxLow, DropLow, AoIHigh, AoILow]
        # Key: (LowLvl, HighLvl, ChanState)
        base_idx = agent_idx * 9
        low_lvl = int(observation[base_idx])
        high_lvl = int(observation[base_idx+1])
        chan_state = int(observation[base_idx+2])
        return (low_lvl, high_lvl, chan_state)

    def choose_action(self, observation):
        actions = []
        for i in range(self.num_nodes):
            state_key = self.get_state_key(observation, i)
            
            if state_key not in self.q_table:
                self.q_table[state_key] = np.zeros((self.num_nodes, self.action_dim)) # Shared table structure, per-node index
            
            # Epsilon-Greedy
            if np.random.rand() < self.epsilon:
                action = np.random.randint(self.action_dim)
            else:
                # Choose best action for THIS specific node 'i'
                # Note: self.q_table[state_key] returns a (16, 5) array.
                # We need the row for agent 'i'. 
                # Wait, do we want shared Q-table or independent?
                # "IQL" usually means independent Q-functions.
                # If we use state_key, do we share experience across nodes?
                # If key is (L, H) -> efficient to share since logic is same.
                # Let's assume SHARED POLICY for now (all nodes learn same behavior)
                # But store separate Q-values? No, if homogenous, share.
                # If Independent, Key needs to include AgentID.
                # Let's use ONE shared Q-table for all agents to speed up learning.
                action = np.argmax(self.q_table[state_key][0]) # Use row 0 for shared policy?
                # Actually, simpler: Key -> (Action_Dim) array.
                # Let's redefine q_table structure.
                pass
        
        # Redoing structure for Shared Policy (Faster Learning)
        # Key: (LowLvl, HighLvl) -> Value: [Q_a0, Q_a1, Q_a2, Q_a3, Q_a4]
        return np.array(actions)
   
    def choose_actions_vector(self, observation):
        # Optimized for Shared Policy
        actions = []
        for i in range(self.num_nodes):
            state_key = self.get_state_key(observation, i)
            
            if state_key not in self.q_table:
                self.q_table[state_key] = np.zeros(self.action_dim)
            
            if np.random.rand() < self.epsilon:
                action = np.random.randint(self.action_dim)
            else:
                action = np.argmax(self.q_table[state_key])
            actions.append(action)
        return np.array(actions)

    # SARSA Update
    def update(self, observation, action, reward, next_observation, next_action, done):
        # Update for each agent
        for i in range(self.num_nodes):
            state_key = self.get_state_key(observation, i)
            next_state_key = self.get_state_key(next_observation, i)
            
            if state_key not in self.q_table: self.q_table[state_key] = np.zeros(self.action_dim)
            if next_state_key not in self.q_table: self.q_table[next_state_key] = np.zeros(self.action_dim)
            
            curr_a = action[i]
            next_a = next_action[i]
            
            # Q(s, a)
            current_q = self.q_table[state_key][curr_a]
            
            # Q(s', a') - SARSA
            next_q = self.q_table[next_state_key][next_a]
            
            # Individual Reward for agent i?
            # 'reward' argument here is usually scalar global reward.
            # We should calculate 'reward[i]' inside step or pass vector.
            # For simplicity, let's assume 'reward' passed is a VECTOR of rewards.
            # If scalar, we broadcast.
            r = reward[i] if isinstance(reward, (list, np.ndarray)) else reward
            
            target = r + (self.discount_factor * next_q * (1 - int(done)))
            
            self.q_table[state_key][curr_a] += self.learning_rate * (target - current_q)

    def decay_epsilon(self):
        if self.epsilon > self.epsilon_min:
            self.epsilon *= self.epsilon_decay

    def calculate_rewards(self, observation):
        # Spec Reward: alpha * PDR(High) - beta * AoI(High) + gamma * log(1 + Tx(Low))
        rewards = []
        alpha = 10.0
        beta = 2.0
        gamma = 1.0
        
        for i in range(self.num_nodes):
            base_idx = i * 9
            # Indices: 0:LowLvl, 1:HighLvl, 2:Chan, 3:TxHigh, 4:DropHigh, 5:TxLow, 6:DropLow, 7:AoIHigh, 8:AoILow
            
            tx_high = observation[base_idx+3]
            drop_high = observation[base_idx+4]
            tx_low = observation[base_idx+5]
            # drop_low = observation[base_idx+6]
            aoi_high = observation[base_idx+7]
            # aoi_low = observation[base_idx+8]

            # 1. Reliability (PDR High)
            total_high = tx_high + drop_high
            pdr_high = tx_high / (total_high + 1e-6)
            
            # 2. Timeliness (AoI High)
            waoi = aoi_high 

            # 3. Fairness (Log Throughput Low)
            f_utility = math.log(1 + tx_low)
            
            r = (alpha * pdr_high) - (beta * waoi) + (gamma * f_utility)
            rewards.append(r)
            
        return np.array(rewards)

# -----------------------------------------------------------------------
# [Main Execution Loop]
# -----------------------------------------------------------------------
if __name__ == "__main__":
    MAX_EPISODES = 50
    STEPS_PER_EPISODE = 1000 # [Fixed] Increased duration to 100s for statistical significance
    NS3_SCRIPT = "scratch/my-fanet/main-ai-sim"
    PORT = 5555
    
    agent = IQLAgent(num_nodes=16, action_dim=5)
    
    # Q-Table Load (Optional)
    q_table_path = "q_table_sarsa.npy"
    if os.path.exists(q_table_path):
        try:
            agent.q_table = np.load(q_table_path, allow_pickle=True).item()
            print("[GymAgent] Loaded Q-Table.")
        except: pass

    stats_file = "agent_stats_sarsa.csv"
    with open(stats_file, 'w') as f:
        f.write("Episode,Steps,AvgReward,Epsilon\n")

    print("[GymAgent] Starting SARSA-NUM Auto-Training...")

    try:
        for episode in range(1, MAX_EPISODES + 1):
            seed = episode 
            print(f"\n[Episode {episode}/{MAX_EPISODES}] Initializing with Seed {seed}...")

            # 1. Cleanup & Launch NS-3
            subprocess.run(["fuser", "-k", "-n", "tcp", str(PORT)], capture_output=True)
            time.sleep(1)
            
            # Calculate Sim Duration based on Python steps
            sim_duration = STEPS_PER_EPISODE * 0.1 
            
            ns3_cmd = [
                "./ns3", "run", 
                f"{NS3_SCRIPT} --RngRun={seed} --simTime={sim_duration}" 
            ]
            print(f"[System] Launching: {' '.join(ns3_cmd)}")
            sim_proc = subprocess.Popen(ns3_cmd, shell=False)

            # 2. Connect
            try:
                env = ns3env.Ns3Env(port=PORT, stepTime=0.1, startSim=False)
                
                obs = env.reset() # Initial Observation
                
                total_reward_sum = 0
                step_count = 0
                done = False
                
                # SARSA: Need (S, A, R, S', A')
                # 1. Choose initial Action A from S
                action = agent.choose_actions_vector(obs)
                
                while not done and step_count < STEPS_PER_EPISODE:
                    step_count += 1
                    
                    # 2. Take Action A, observe R, S'
                    next_obs, _, done, info = env.step(action)
                    
                    # 3. Calculate Reward (Python side)
                    rewards = agent.calculate_rewards(obs) # Reward based on RESULT of action? 
                    # Actually env.step returns state AFTER action.
                    # Usually Reward is observed *with* next_state. 
                    # And 'deltas' in C++ are from 'last interval', which corresponds to the action we just took.
                    # So 'rewards' computed from 'next_obs' is correct.
                    rewards = agent.calculate_rewards(next_obs)
                    
                    # 4. Choose Next Action A' from S'
                    next_action = agent.choose_actions_vector(next_obs)
                    
                    # 5. Update: Q(S,A) using R and Q(S',A')
                    agent.update(obs, action, rewards, next_obs, next_action, done)
                    
                    # 6. Move forward
                    obs = next_obs
                    action = next_action
                    
                    max_r = np.max(rewards)
                    total_reward_sum += np.mean(rewards)
                    
                    if step_count % 50 == 0:
                        print(f"  Step {step_count}: AvgR={np.mean(rewards):.2f} | Epsi={agent.epsilon:.2f}")

                print(f"[Episode {episode}] Done. Avg Reward: {total_reward_sum/step_count:.2f}")
                print(f"[Episode {episode}] Done. Avg Reward: {total_reward_sum/step_count:.2f}")
                
                # Wait for NS-3 to write the report file
                print("[System] Waiting for NS-3 to write report...")
                time.sleep(2.0)

                agent.decay_epsilon()
                
                # Save Stats
                with open(stats_file, 'a') as f:
                    f.write(f"{episode},{step_count},{total_reward_sum/step_count:.2f},{agent.epsilon:.3f}\n")
                
                if episode % 10 == 0:
                    np.save(q_table_path, agent.q_table)

            except Exception as e:
                print(f"[Error] Episode {episode}: {e}")
            
            finally:
                if 'env' in locals() and env: env.close()
                if sim_proc.poll() is None:
                    sim_proc.terminate()
                    sim_proc.wait()

    except KeyboardInterrupt:
        if sim_proc.poll() is None: sim_proc.kill()
