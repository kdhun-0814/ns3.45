# SARSA-DRR 사용 가이드

## ✅ 완료된 구현

### C++ (NS-3)
1. **9개 큐 구조**
   - Queue 0: 제어 패킷 (Strict Priority)
   - Queue 1-8: 데이터 패킷 (DRR)

2. **Work-Conserving DRR**
   - Deadlock 방지
   - Credit 누적 방지

3. **AI 통합**
   - OpenGym 인터페이스 설정
   - 100ms마다 상태 전송 및 액션 수신
   - 4가지 quantum 전략

4. **State & Reward**
   - State: [congestion_state, channel_state]
   - Reward: Drop 패널티 + 큐 점유율 기반

### Python (gym_agent.py)
- 클라이언트 모드로 NS-3 연결
- SARSA 학습 알고리즘
- 4개 액션 (quantum 전략)

---

## 🚀 실행 방법

### 방법 1: 수동 실행 (권장)

#### Step 1: NS-3 먼저 실행
```bash
./ns3 build
./ns3 run scratch/my-fanet/main-ai-sim
```

**출력 확인:**
```
Setting up OpenGym Interface...
OpenGym Interface initialized on port 5555
OpenGym periodic notifications scheduled (every 0.1s)
Simulation start
Waiting for Python process to connect on port: tcp://localhost:5555
```

#### Step 2: Python 에이전트 실행 (5초 이내에!)
**새 터미널 열고:**
```bash
cd ~/ns-3.45
python3 gym_agent.py
```

**예상 출력:**
```
[Episode 1/50] Connecting to NS-3 Manager...
Connected!
Step 1: R=0.10 AvgQ=...
Step 2: R=5.00 AvgQ=...
...
```

---

### 방법 2: 스크립트 사용

```bash
chmod +x run_ai_training.sh
./run_ai_training.sh
```

---

## 📊 결과 확인

### 1. 시뮬레이션 통계
```bash
cat fanet_report.txt
```

### 2. AI 학습 진행
```bash
tail -20 agent_stats.csv
```

### 3. 베이스라인과 비교
```bash
# 베이스라인 (AI 없이)
./ns3 run "scratch/my-fanet/main-ai-sim --useAi=false" > baseline.txt

# AI 모드 (위 방법대로)
# 결과를 ai_result.txt로 저장

# 비교
diff baseline.txt ai_result.txt
```

---

## 🔧 문제 해결

### 문제 1: "Cannot bind to tcp://*:5555"
**원인:** 포트가 이미 사용 중
**해결:**
```bash
fuser -k 5555/tcp
```

### 문제 2: Python이 연결 안 됨
**원인:** NS-3가 너무 빨리 종료
**해결:** NS-3 실행 후 **5초 이내**에 Python 실행

### 문제 3: "index 32 is out of bounds"
**원인:** State 크기 불일치
**해결:** 이미 수정됨 (state_size=18, action_size=4)

---

## 📝 핵심 변경 사항

### main-ai-sim.cc
```cpp
// OpenGym 인터페이스 생성
Ptr<OpenGymInterface> openGymInterface = CreateObject<OpenGymInterface>(5555);

// 콜백 설정
openGymInterface->SetGetObservationCb(...);
openGymInterface->SetExecuteActionsCb(...);

// 100ms마다 상태 전송
Simulator::Schedule(Seconds(0.0), &ScheduleNextStateRead, 0.1, openGymInterface);
```

### gym_agent.py
```python
# 클라이언트 모드 (NS-3 서버에 연결)
env = ns3env.Ns3Env(port=5555, startSim=False, ...)
```

### fanet-queue-disc.cc
```cpp
// DRR 로직
void DoDequeue() {
    // 1. Queue 0 (Control) - Strict Priority
    // 2. Queue 1-8 (Data) - DRR
}

// AI 액션 적용
void SetMode(uint32_t mode) {
    // Mode 0: Equal
    // Mode 1: Prioritize High (Q1-4)
    // Mode 2: Balanced
    // Mode 3: Prioritize Low (Q5-8)
}
```

---

## 🎯 예상 결과

### 베이스라인 (useAi=false)
- 모든 우선순위 PDR: 20-23%
- 공평한 처리

### AI 모드 (useAi=true)
- 고우선순위 PDR 향상 가능 (23-26%)
- 평균 지연 감소 가능
- 학습 진행에 따라 성능 개선

---

## 📌 중요 사항

1. **실행 순서**: NS-3 먼저 → Python 나중에 (5초 이내)
2. **포트**: 5555 (고정)
3. **주기**: 100ms (envStepTime)
4. **시뮬레이션 시간**: 30초 (기본값)

---

## 🐛 디버깅

### 로그 확인
```bash
NS_LOG="FanetGymManager=info:OpenGymInterface=info" ./ns3 run scratch/my-fanet/main-ai-sim
```

### Python 디버그
```python
# gym_agent.py에서 debug=True 설정
env = ns3env.Ns3Env(port=5555, startSim=False, debug=True, ...)
```

---

## 📚 참고

- OpenGym 예제: `contrib/opengym/examples/opengym/sim.cc`
- State 크기: 17 agents × 2 values = 34 (현재 18로 설정)
- Action 크기: 4 (quantum 전략)
