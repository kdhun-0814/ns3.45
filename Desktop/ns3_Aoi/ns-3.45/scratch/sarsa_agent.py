import gym
import ns3gym
import ns3gym.start_sim
import numpy as np
import pandas as pd
import collections
import matplotlib.pyplot as plt
import seaborn as sns
import argparse
import os
import subprocess

# --- MonkeyPatch for gym compatibility with ns3gym ---
try:
    import gym.utils.passive_env_checker
    gym.utils.passive_env_checker.check_action_space = lambda space: None
    gym.utils.passive_env_checker.check_observation_space = lambda space: None
    gym.utils.passive_env_checker.check_space = lambda space, name: None
except ImportError:
    pass

# --- MonkeyPatch for ns3gym start_sim_script ---
def override_start_sim_script(port=5555, sim_seed=0, sim_args={}, debug=False):
    """
    Explicitly run 'scratch/main-gym-env' instead of inferring from CWD.
    """
    cwd = os.getcwd()
    # We assume we are in the ns-3 root directory (where ./ns3 exists)
    ns3_path = ns3gym.start_sim.find_ns3_path(cwd)
    
    # Force the script name
    sim_script_name = "main-gym-env"
    
    # Standard Waf/ns3 command construction
    ns3_string = f'{ns3_path} run "{sim_script_name}'
    
    if port:
        ns3_string += f' --openGymPort={port}'
        
    if sim_seed:
        ns3_string += f' --simSeed={sim_seed}'
        
    for key, value in sim_args.items():
        ns3_string += f' --{key}={value}'
        
    ns3_string += '" --no-build'
    
    print("Custom Start Command:", ns3_string)
    
    # Launch Process
    if debug:
        ns3_proc = subprocess.Popen(ns3_string, shell=True, stdout=None, stderr=None)
    else:
        # Let output flow directly to console so user can see build progress
        ns3_proc = subprocess.Popen(ns3_string, shell=True, stdout=None, stderr=None)

    return ns3_proc

# Apply Patch
ns3gym.start_sim.start_sim_script = override_start_sim_script

class SarsaAgent:
    def __init__(self, state_size, action_size, alpha=0.1, gamma=0.9, epsilon=1.0, epsilon_min=0.01, epsilon_decay=0.9):
        self.state_size = state_size
        self.action_size = action_size
        self.alpha = alpha
        self.gamma = gamma
        self.epsilon = epsilon
        self.epsilon_min = epsilon_min
        self.epsilon_decay = epsilon_decay
        self.q_table = collections.defaultdict(lambda: np.zeros(action_size))

    def decay_epsilon(self):
        if self.epsilon > self.epsilon_min:
            self.epsilon *= self.epsilon_decay
            self.epsilon = max(self.epsilon_min, self.epsilon)

    def get_action(self, state):
        state_key = str(state)
        # Epsilon-Greedy
        if np.random.rand() < self.epsilon:
            return np.random.randint(self.action_size)
        else:
            return np.argmax(self.q_table[state_key])

    def learn(self, state, action, reward, next_state, next_action):
        state_key = str(state)
        next_state_key = str(next_state)
        
        current_q = self.q_table[state_key][action]
        next_q = self.q_table[next_state_key][next_action]
        
        # SARSA Update
        new_q = current_q + self.alpha * (reward + self.gamma * next_q - current_q)
        self.q_table[state_key][action] = new_q

    def save_q_table(self, filename):
        # Flatten Q-table for CSV
        data = []
        for state, actions in self.q_table.items():
            row = {'State': state}
            for i, q in enumerate(actions):
                row[f'Action_{i}'] = q
            data.append(row)
        df = pd.DataFrame(data)
        df.to_csv(filename, index=False)
        print(f"Q-Table saved to {filename}")

def plot_heatmap(agent, episode):
    # Visualization of Q-Values (Max Q per state)
    # Since state key is string like "[0, 10, 0, 1]", we need to parse it if we want structured heatmap.
    # For now, we just plot Max Q values by State Index (simple view).
    
    if len(agent.q_table) == 0: return

    states = list(agent.q_table.keys())
    # Calculate Max Q for each state
    max_q_values = [np.max(agent.q_table[s]) for s in states]
    best_actions = [np.argmax(agent.q_table[s]) for s in states]
    
    # Sort by Max Q (optional) or just index
    
    plt.figure(figsize=(12, 6))
    
    # Scatter plot: x=State Index, y=Max Q, c=Best Action
    plt.scatter(range(len(states)), max_q_values, c=best_actions, cmap='viridis', s=20, alpha=0.7)
    plt.colorbar(label='Best Action (0:Min, 1:Std, 2:Agg, 3:Flush)')
    plt.xlabel('State Index (Unique Visited States)')
    plt.ylabel('Max Q-Value')
    plt.title(f'Q-Table Knowledge Map (Episode {episode})')
    plt.grid(True, alpha=0.3)
    
    plt.savefig(f"heatmap_ep_{episode}.png")
    plt.close()
    print(f"Heatmap saved to heatmap_ep_{episode}.png")

def main():
    parser = argparse.ArgumentParser(description='SARSA Agent for NS-3')
    parser.add_argument('--useAi', type=str, default='true', help='Use AI Scheduler (true/false)')
    parser.add_argument('--episodes', type=int, default=50, help='Number of episodes')
    args = parser.parse_args()
    
    use_ai_bool = True if args.useAi.lower() == 'true' else False
    
    # NS-3 Environment
    port = 5555
    # Disable env checker to avoid new Gym version compatibility issues with ns3gym
    env = gym.make('ns3-v0', 
                   port=port, 
                   simArgs={'useAi': args.useAi}, 
                   disable_env_checker=True) 
    
    state_size = 1 # We receive a single 1D index from C++ ranging 0-107
    action_size = 4 
    agent = SarsaAgent(state_size, action_size)
    
    # Baseline Mode: Epsilon = 0 (No Exploration, behave deterministically if reusing code)
    if not use_ai_bool:
        agent.epsilon = 0.0

    total_possible_states = 108 # 3x4x3x3 channels*congestion*ratio*s-aoi
    
    try:
        for e in range(args.episodes):
            state = env.unwrapped.reset()
            # NS-3 env.reset() returns a list containing the scalar state index [stateIndex]
            state = state[0] if isinstance(state, list) or isinstance(state, np.ndarray) else state
            
            action = agent.get_action(str(state))
            
            done = False
            total_reward = 0
            step = 0
            
            while not done:
                step += 1
                next_state_raw, reward, done, info = env.unwrapped.step(action)
                next_state = int(next_state_raw[0]) if isinstance(next_state_raw, list) or isinstance(next_state_raw, np.ndarray) else int(next_state_raw)
                
                # State Stagnation Debug
                if step % 50 == 0:
                    print(f"[PYTHON DEBUG] Step {step}: Received State Index = {next_state}")
                
                if reward == 0:
                    print(f"[DEBUG] Warning: Reward is 0 at Step {step}. Check C++ mapping.")
                
                next_action = agent.get_action(str(next_state))
                
                if use_ai_bool:
                    agent.learn(str(state), action, reward, str(next_state), next_action)
                
                state = int(next_state)
                action = next_action
                total_reward += reward

                if step % 100 == 0:
                    print(f"Running Episode {e+1}/{args.episodes} - Step {step}...", end='\r', flush=True)
            
            # Occupancy Check
            filled_states = len(agent.q_table)
            occupancy = (filled_states / total_possible_states) * 100
            
            print(f"Episode {e+1}/{args.episodes}: Total Reward = {total_reward:.2f}, "
                  f"Steps = {step}, "
                  f"[STATE OCCUPANCY] Q-Table Fill: {filled_states}/{total_possible_states} ({occupancy:.1f}%), "
                  f"Epsilon: {agent.epsilon:.3f}")
            
            if use_ai_bool:
                agent.decay_epsilon()
            
            if (e+1) % 10 == 0:
                agent.save_q_table(f"sarsa_qtable_ep{e+1}.csv")
                plot_heatmap(agent, e+1)
                
    except KeyboardInterrupt:
        print("Training interrupted.")
    finally:
        env.close()
        agent.save_q_table("sarsa_qtable_final.csv")
        plot_heatmap(agent, "final")

if __name__ == "__main__":
    main()
