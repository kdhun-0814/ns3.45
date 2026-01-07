# SARSA-DRR 실행 가이드

## ⚠️ 중요: 실행 순서

OpenGym은 **Python이 서버, NS-3가 클라이언트**입니다.
반드시 아래 순서대로 실행하세요!

### Step 1: Python 먼저 실행 (터미널 1)

```bash
cd ~/ns-3.45
source venv/bin/activate
python3 gym_agent.py
```

**예상 출력:**
```
Waiting for simulation script to connect on port: tcp://localhost:5555
```

**이 상태에서 멈춰있어야 정상입니다!** (종료되면 안 됨)

### Step 2: NS-3 실행 (터미널 2, 빠르게!)

**새 터미널을 열고:**
```bash
cd ~/ns-3.45
source venv/bin/activate
./ns3 run scratch/my-fanet/main-ai-sim
```

**예상 출력:**
```
Setting up OpenGym Interface...
Simulation start
```

그 후 Python 터미널에서 "Connected!" 메시지가 나타나야 합니다.

---

## 🐛 문제 해결

### 포트 사용 중 오류
```bash
pkill -9 -f "gym_agent"
pkill -9 -f "main-ai-sim"
fuser -k 5555/tcp
```

### 연결 안 됨
- Python을 **먼저** 실행했는지 확인
- Python이 "Waiting..." 상태에서 **멈춰있는지** 확인
- NS-3를 **30초 이내**에 실행했는지 확인

---

## 📊 성공 시 출력

**Python:**
```
[Episode 1/50] Connected!
Step 1: R=0.10 AvgQ=...
Step 2: R=5.00 AvgQ=...
```

**NS-3:**
```
Simulation start
(진행...)
Simulation stop
```
