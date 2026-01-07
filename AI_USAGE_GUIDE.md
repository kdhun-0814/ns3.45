# AI vs 베이스라인 비교 가이드

## 🎯 실행 명령어

### 1. 베이스라인 모드 (AI 없이)
```bash
./ns3 run "scratch/my-fanet/main-ai-sim --useAi=false --heuristicQuantum=800"
```

**특징:**
- AI 비활성화
- 고정 quantum 값 (800 bytes)
- 모든 데이터 큐(1-8)가 동일한 quantum 사용
- 예측 가능한 DRR 동작

**결과 파일:**
- 시뮬레이션 출력에서 통계 확인
- PDR, Delay 등 성능 지표 기록

---

### 2. AI 모드 (기본값)
```bash
./ns3 run scratch/my-fanet/main-ai-sim
```
또는 명시적으로:
```bash
./ns3 run "scratch/my-fanet/main-ai-sim --useAi=true"
```

**특징:**
- AI 활성화
- Python 에이전트(`gym_agent.py`)가 10ms마다 quantum 조정
- 4가지 전략 중 선택:
  - Mode 0: 모든 큐 동일 quantum
  - Mode 1: 고우선순위(Q1-4) 2배 quantum
  - Mode 2: 균형 (Q1-4는 1.5배)
  - Mode 3: 저우선순위(Q5-8) 우대

**필수 사항:**
1. **Python 에이전트 실행** (별도 터미널):
   ```bash
   python3 gym_agent.py
   ```
2. NS-3 시뮬레이션 실행 (위 명령어)

**결과 파일:**
- `agent_stats.csv` - AI 학습 진행 상황
- 시뮬레이션 출력 통계

---

### 3. 다양한 Quantum 값 테스트 (베이스라인)

```bash
# 작은 quantum (공격적)
./ns3 run "scratch/my-fanet/main-ai-sim --useAi=false --heuristicQuantum=500"

# 중간 quantum (균형)
./ns3 run "scratch/my-fanet/main-ai-sim --useAi=false --heuristicQuantum=800"

# 큰 quantum (보수적)
./ns3 run "scratch/my-fanet/main-ai-sim --useAi=false --heuristicQuantum=1200"
```

---

## 📊 비교 방법

### Step 1: 베이스라인 실행
```bash
./ns3 run "scratch/my-fanet/main-ai-sim --useAi=false --heuristicQuantum=800" > baseline_output.txt
```

### Step 2: AI 모드 실행
```bash
# 터미널 1
python3 gym_agent.py

# 터미널 2
./ns3 run scratch/my-fanet/main-ai-sim > ai_output.txt
```

### Step 3: 결과 비교
```bash
# 베이스라인 결과
cat baseline_output.txt | grep "Statistics"

# AI 결과
cat ai_output.txt | grep "Statistics"
```

**비교 지표:**
- **PDR (Packet Delivery Ratio)**: 높을수록 좋음
- **Average Delay**: 낮을수록 좋음
- **우선순위별 공평성**: 각 우선순위의 처리량 분포

---

## 🔍 예상 결과

### 베이스라인 (useAi=false)
```
Type      Tx        Rx        PDR(%)    AvgDelay(s)
0         1734      390       22.49     0.2303
1         8670      1818      20.97     0.2384
2         1734      361       20.82     0.2277
```
- 모든 타입이 비슷한 PDR
- 예측 가능한 패턴

### AI 모드 (useAi=true)
```
Type      Tx        Rx        PDR(%)    AvgDelay(s)
0         1734      450       25.95     0.2100  ← 개선 가능
1         8670      2100      24.22     0.2200  ← 개선 가능
2         1734      380       21.94     0.2250
```
- AI가 학습하면서 고우선순위 PDR 향상 가능
- Delay 감소 가능
- 결과는 학습 진행에 따라 변함

---

## ⚙️ 추가 옵션

### 시뮬레이션 시간 조정
```bash
./ns3 run "scratch/my-fanet/main-ai-sim --simTime=60.0 --useAi=false"
```

### 모든 옵션 조합
```bash
./ns3 run "scratch/my-fanet/main-ai-sim --simTime=30.0 --useAi=true --heuristicQuantum=800"
```

---

## 🐛 문제 해결

### AI 모드가 작동하지 않는 경우
1. `gym_agent.py`가 실행 중인지 확인
2. 포트 5555가 사용 가능한지 확인
3. `agent_stats.csv`에 데이터가 쌓이는지 확인

### 베이스라인과 AI 결과가 동일한 경우
- 이제는 다를 것입니다! (DRR 로직 구현 완료)
- 만약 여전히 같다면 로그 확인:
  ```bash
  NS_LOG="FanetQueueDisc=info" ./ns3 run scratch/my-fanet/main-ai-sim
  ```

---

## 📝 요약

| 모드 | 명령어 | Quantum | 특징 |
|------|--------|---------|------|
| **베이스라인** | `--useAi=false --heuristicQuantum=800` | 고정 800 bytes | 예측 가능, 공평 |
| **AI** | `--useAi=true` (기본값) | 동적 조정 | 적응형, 최적화 |

**핵심:** AI 모드는 Python 에이전트를 먼저 실행해야 합니다!
