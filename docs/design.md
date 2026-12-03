# 설계

몬스터 AI를 **상태 기계(FSM)** 로 만들 때 자주 부딪히는 문제를 어떻게 풀었는지 정리한다.

- 몬스터 수만큼 상태 객체를 만들지 않으려면?
- 전이 조건을 코드에 흩어 두지 않으려면?
- 시간·난수가 얽힌 AI를 어떻게 테스트할까?

## 1. 구조

```mermaid
classDiagram
    direction LR

    class State {
        <<abstract>>
        +Id() StateId
        +CanEnter(world, monster) bool
        +CanLeave(world, monster) bool
        +Enter(world, monster)
        +Exit(world, monster)
        +Update(world, monster) UpdateResult
        +Fallback(world, monster)
    }
    State <|-- IdleState
    State <|-- PatrolState
    State <|-- ChaseState
    State <|-- AttackState
    State <|-- FleeState
    State <|-- ReturnState
    State <|-- DisabledState
    State <|-- CutsceneState
    State <|-- SleepState
    State <|-- WakeState
    State <|-- RecoverState
    State <|-- DeadState

    class StateRegistry {
        <<singleton>>
        +Get(StateId) State&
        +Check(world, Condition, monster) bool
        +Register(Condition, ConditionFunc)
    }
    StateRegistry "1" o-- "12" State : 상태마다 1개(공유)

    class RuleTable {
        +Load(text, error) bool
        +For(StateId) vector~Rule~
    }
    class Rule {
        +Condition condition
        +StateId next
    }
    RuleTable *-- Rule

    class Monster {
        +int id
        +MonsterStats stats
        +AiData ai
        +Vec2 pos
        +Random random
    }
    class AiData {
        +StateId state
        +int64 stateSinceMs
        +Vec2 leashAnchor
        +DisableReason disableReason
    }
    Monster *-- AiData

    class World {
        +RuleTable rules
        +vector~Monster~ monsters
        +Player player
        +int64 nowMs
    }
    World *-- RuleTable
    World *-- Monster
    World *-- Player

    class ai {
        <<namespace>>
        +Tick(world, dtMs)
        +Think(world, monster)
        +ChangeState(world, monster, to, reason) bool
    }
    ai ..> StateRegistry
    ai ..> RuleTable
    State ..> ai : 상태 안에서 ChangeState
```

| 파일 | 하는 일 |
| --- | --- |
| `Types.h` | 상태·조건·결과 enum, 이름 변환 |
| `State.h`, `States.*` | 상태 기반 클래스와 상태 12개 |
| `StateRegistry.*` | 상태 객체와 조건 함수 등록소 |
| `Conditions.*` | 규칙 테이블이 쓰는 조건 함수 |
| `RuleTable.*` | 글자로 된 전이 규칙 읽기 |
| `Ai.*` | 생각 루프, 상태 전이, 이동 |
| `World.h` | 월드·몬스터·플레이어 데이터 |

## 2. 상태 객체는 하나만, 데이터는 몬스터마다

상태 객체는 상태마다 하나만 만들어 모든 몬스터가 같이 쓴다(flyweight). 그래서 `State` 에는 멤버 변수가 없고, 몬스터마다 다른 값(지금 상태, 들어온 시각, 대기 시간, 목줄 기준점 …)은 모두 `Monster::ai`(`AiData`)에 둔다.

몬스터가 수천 마리여도 상태 객체는 12개뿐이다. 상태 코드는 "이 몬스터의 데이터를 받아 처리하는 함수 묶음"이 된다.

## 3. 한 번의 생각: Update → 규칙 → Fallback

```mermaid
sequenceDiagram
    autonumber
    participant Tick as ai::Tick
    participant Think as ai::Think
    participant S as 현재 State
    participant R as RuleTable / 조건 함수
    participant C as ai::ChangeState
    participant N as 다음 State

    Tick->>Tick: 플레이어 이동, 몬스터 이동
    Tick->>Think: 몬스터마다
    alt 마지막 생각 뒤 100ms 안 지남
        Think-->>Tick: 건너뜀
    end
    Think->>S: Update()
    alt Busy(공격 동작 중) 또는 상태가 바뀜
        Think-->>Tick: 이번 생각 끝
    end
    loop 지금 상태의 규칙(적힌 순서)
        Think->>R: 조건 검사
        alt 참
            Think->>C: ChangeState(next)
            C->>S: CanLeave()
            C->>N: CanEnter()
            alt 허락
                C->>S: Exit()
                C->>C: state = next, stateSinceMs = now
                C->>N: Enter()
                Think-->>Tick: 끝
            end
        end
    end
    Think->>S: Fallback() (시간 경과·도착 같은 상태 고유 전이)
```

세 단계로 나눈 이유는 다음과 같다.

- **Update:** 그 상태만의 일을 한다(추격 경로 갱신, 공격). 공격 동작 중이면 `Busy` 를 돌려서 이번에는 상태를 바꾸지 않는다.
- **규칙 테이블:** 여러 상태에 공통인 "상황 판단"을 맡는다(보이면 추격, 멀어지면 복귀). 데이터라서 코드를 고치지 않고 몬스터 성격을 바꿀 수 있다.
- **Fallback:** 규칙에 맞는 것이 없을 때만 도는 상태 고유의 전이다(대기 시간 끝 → 배회, 도착 → 대기).

`Update` 안에서 상태를 바꾸면(예: 대상이 안전지대 → 복귀) 그 생각은 바로 끝난다. 그래서 한 번의 생각에서 전이는 최대 한 번이다.

## 4. 규칙 테이블

```text
# 상태     조건                  다음 상태
chase      beyond_leash          return
chase      no_target             return
chase      lost_target           return
chase      in_attack_range       attack
```

- 같은 상태의 규칙은 **적힌 순서대로** 검사한다. 위에 둔 규칙이 우선이다. 위 예에서는 목줄 검사를 먼저 두어, 너무 멀리 끌려갔으면 공격 거리 안이어도 돌아간다.
- 조건이 참이어도 지금 상태의 `CanLeave` 나 다음 상태의 `CanEnter` 가 거부하면 다음 규칙으로 넘어간다.
- 틀린 줄은 "몇째 줄: 이유"로 알려 준다(`RuleTable::Load`).
- 기본 규칙 전체는 `RuleTable::DefaultText()` 에 있다.

```mermaid
stateDiagram-v2
    [*] --> Disabled : 스폰
    Disabled --> Idle : 스폰 연출 끝 / 기절 끝
    Disabled --> Sleep : 스폰 연출 끝(startsAsleep)
    Idle --> Patrol : 대기 끝
    Patrol --> Idle : 도착
    Idle --> Chase : sees_player / has_target
    Patrol --> Chase : sees_player / has_target
    Chase --> Attack : in_attack_range
    Attack --> Chase : out_of_attack_range
    Chase --> Return : beyond_leash / no_target / lost_target / 안전지대
    Attack --> Return : beyond_leash / no_target / 안전지대
    Return --> Idle : 도착(HP 채움). 그 전에는 떠날 수 없음
    Sleep --> Wake : has_target
    Wake --> Idle : 깨어남 끝
    Flee --> Idle : 도주 끝(HP 채움)
    Cutscene --> Idle : 연출 끝
    Recover --> Chase : 대상 있음(HP +25%)
    Recover --> Idle : 대상 없음
    Attack --> Dead : HP 0
    Dead --> Disabled : 5초 뒤 처음 자리에서 다시 스폰
```

Flee·Cutscene·Recover·Disabled(기절 5초)는 바깥에서(데모의 버튼, 게임에서는 스킬·이벤트) 들어온다.

**떠날 수 없는 상태(`CanLeave`):** 상태마다 "지금 떠날 수 있는가"를 묻고, false 면 규칙·버튼·기절·연출 어떤 전이도 거부한다.

- **복귀(Return):** 목줄 기준점에 도착할 때까지 떠날 수 없다. 복귀 중에는 피해를 받지 않고(HP 그대로) 대상도 잡지 않는다. 도착했을 때만 HP를 채운다. 끌고 다니며 때리거나 복귀를 끊어 HP를 채우는 것을 막는다.
- **도주(Flee):** 도주 시간을 끝까지 마치면 HP를 채운다.
- **사망(Dead):** 다시 스폰될 때까지 떠날 수 없다(피해도 무시). 2초(`corpseTimeMs`) 동안 제자리에 남았다가(데모에서는 깜박임) 맵에서 사라지고, 5초(`respawnTimeMs`) 뒤 `Fallback` 에서 처음 자리로 다시 스폰한다(`Spawn` 은 전이 규칙을 거치지 않는 유일한 입구).

## 5. 테스트

시간과 난수를 모두 고정해서 테스트한다.

- **시간:** 테스트가 `world.nowMs` 를 50ms씩 직접 올린다(실제 시계를 쓰지 않음).
- **난수:** 몬스터마다 씨앗이 정해진 xorshift 난수를 둔다. 몬스터가 늘거나 줄어도 다른 몬스터의 대기 시간·배회 경로는 바뀌지 않는다.

그래서 실행할 때마다 같은 전이 로그가 나온다.

| 테스트 | 내용 |
| --- | --- |
| `unit_tests` | 규칙 순서·잘못된 줄, 같은 상태로 전이 무시, 도주 조건, 생각 간격, 스폰 연출 우선, 사망 중 전환 거부, 사라짐·처음 자리 재스폰, 기절 5초, 도주 끝 HP 채움, 복귀 중 잠금·무적·도착 시 HP 채움, 회복 25% 더하기·대상 유지 (14개) |
| `scenario_test` | 54초 시나리오(스폰 → 추격·공격 → 놓침·복귀 → 도주 → 기절 → 안전지대 → 연출 → 잠·깨어남 → 사망·재스폰 → 전투 중 회복 → 걸어서 멀어짐·복귀 중 피해·버튼 무시·다가옴 → 두 마리 동시 공격)에서 32곳의 상태·보임 여부 확인. `--log` 로 전이 로그 저장 |

## 6. 일부러 뺀 것과 다음 단계

- **길찾기:** 직선 이동만 한다. 장애물·네비게이션 메시가 없다.
- **대상:** 플레이어 하나뿐이다. 어그로 목록(여러 대상 중 고르기)이 없다.
- **스킬:** 공격은 쿨다운 하나만 있다. 스킬 목록·사거리별 공격이 없다.
- **보스 패턴:** "HP 50% 이하면 소환" 같은 조건-행동 스크립트를 규칙 테이블 옆에 같은 방식으로 붙일 수 있다.
