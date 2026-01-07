#!/usr/bin/env python3
"""
Analysis script for FANET simulation results
Compares AI-enabled vs baseline (non-AI) performance over time
"""

import pandas as pd
import matplotlib.pyplot as plt
import numpy as np
from pathlib import Path

def analyze_agent_stats(csv_path='agent_stats.csv'):
    """Analyze AI agent training progress over time"""
    print("=" * 60)
    print("AI AGENT TRAINING ANALYSIS")
    print("=" * 60)
    
    df = pd.read_csv(csv_path)
    
    # Filter out failed episodes (Steps == 1 and TotalReward == 0)
    valid_episodes = df[(df['Steps'] > 1) | (df['TotalReward'] > 0)]
    failed_episodes = df[(df['Steps'] == 1) & (df['TotalReward'] == 0)]
    
    print(f"\nTotal Episodes: {len(df)}")
    print(f"Valid Episodes: {len(valid_episodes)}")
    print(f"Failed Episodes: {len(failed_episodes)} ({len(failed_episodes)/len(df)*100:.1f}%)")
    
    if len(valid_episodes) > 0:
        print(f"\n--- Valid Episodes Statistics ---")
        print(f"Average Steps: {valid_episodes['Steps'].mean():.2f}")
        print(f"Average Total Reward: {valid_episodes['TotalReward'].mean():.2f}")
        print(f"Max Total Reward: {valid_episodes['TotalReward'].max():.2f} (Episode {valid_episodes['TotalReward'].idxmax() + 1})")
        print(f"Min Total Reward: {valid_episodes['TotalReward'].min():.2f} (Episode {valid_episodes['TotalReward'].idxmin() + 1})")
        
        # Calculate average reward per step
        valid_episodes['AvgRewardPerStep'] = valid_episodes['TotalReward'] / valid_episodes['Steps']
        print(f"Average Reward per Step: {valid_episodes['AvgRewardPerStep'].mean():.2f}")
        
        # Time series analysis (first 28 valid episodes from first run)
        first_run = valid_episodes.iloc[:28]
        if len(first_run) > 0:
            print(f"\n--- First Run (Episodes 1-28) ---")
            print(f"Average Total Reward: {first_run['TotalReward'].mean():.2f}")
            print(f"Trend: {'Improving' if first_run['TotalReward'].iloc[-5:].mean() > first_run['TotalReward'].iloc[:5].mean() else 'Declining'}")
    
    return df, valid_episodes

def create_baseline_config():
    """Create instructions for running baseline (non-AI) simulation"""
    print("\n" + "=" * 60)
    print("BASELINE (NON-AI) SIMULATION SETUP")
    print("=" * 60)
    
    instructions = """
To compare AI performance with a baseline, you need to:

1. Create a baseline version of main-ai-sim.cc that doesn't use AI:
   - Comment out OpenGym initialization
   - Use fixed scheduling policy (e.g., strict priority or round-robin)
   - Keep all other parameters identical

2. Run baseline simulation:
   ./ns3 run scratch/my-fanet/main-baseline-sim

3. Compare results:
   - PDR (Packet Delivery Ratio)
   - Average Delay
   - Throughput
   - Fairness across priority classes

Would you like me to create a baseline simulation file?
"""
    print(instructions)
    return instructions

def plot_training_progress(valid_episodes):
    """Plot AI training progress over time"""
    if len(valid_episodes) == 0:
        print("\nNo valid episodes to plot.")
        return
    
    fig, axes = plt.subplots(2, 2, figsize=(14, 10))
    
    # Plot 1: Total Reward over Episodes
    axes[0, 0].plot(valid_episodes.index, valid_episodes['TotalReward'], marker='o', linestyle='-', alpha=0.7)
    axes[0, 0].set_xlabel('Episode')
    axes[0, 0].set_ylabel('Total Reward')
    axes[0, 0].set_title('Total Reward per Episode')
    axes[0, 0].grid(True, alpha=0.3)
    
    # Plot 2: Steps per Episode
    axes[0, 1].plot(valid_episodes.index, valid_episodes['Steps'], marker='s', linestyle='-', alpha=0.7, color='orange')
    axes[0, 1].set_xlabel('Episode')
    axes[0, 1].set_ylabel('Steps')
    axes[0, 1].set_title('Steps per Episode')
    axes[0, 1].grid(True, alpha=0.3)
    
    # Plot 3: Epsilon Decay
    axes[1, 0].plot(valid_episodes.index, valid_episodes['Epsilon'], marker='^', linestyle='-', alpha=0.7, color='green')
    axes[1, 0].set_xlabel('Episode')
    axes[1, 0].set_ylabel('Epsilon (Exploration Rate)')
    axes[1, 0].set_title('Epsilon Decay over Episodes')
    axes[1, 0].grid(True, alpha=0.3)
    
    # Plot 4: Average Reward per Step
    valid_episodes['AvgRewardPerStep'] = valid_episodes['TotalReward'] / valid_episodes['Steps']
    axes[1, 1].plot(valid_episodes.index, valid_episodes['AvgRewardPerStep'], marker='d', linestyle='-', alpha=0.7, color='red')
    axes[1, 1].set_xlabel('Episode')
    axes[1, 1].set_ylabel('Avg Reward per Step')
    axes[1, 1].set_title('Average Reward per Step')
    axes[1, 1].grid(True, alpha=0.3)
    
    plt.tight_layout()
    plt.savefig('ai_training_progress.png', dpi=300, bbox_inches='tight')
    print(f"\n✓ Training progress plot saved to: ai_training_progress.png")
    
    return fig

if __name__ == "__main__":
    # Analyze agent stats
    df, valid_episodes = analyze_agent_stats()
    
    # Plot training progress
    if len(valid_episodes) > 0:
        plot_training_progress(valid_episodes)
    
    # Show baseline setup instructions
    create_baseline_config()
    
    print("\n" + "=" * 60)
    print("NEXT STEPS")
    print("=" * 60)
    print("1. Review the training progress plot (ai_training_progress.png)")
    print("2. Create baseline simulation for comparison")
    print("3. Run multiple episodes to get stable AI performance")
    print("4. Compare AI vs baseline PDR, delay, and throughput")
    print("=" * 60)
