#pragma once

#include <cstdint>
#include <string_view>

namespace fsm
{

// 몬스터 AI 상태. 규칙 테이블과 로그에서는 ToString() 의 소문자 이름을 쓴다.
enum class StateId : int
{
    Idle,      // 제자리 대기
    Patrol,    // 집 주변 배회
    Chase,     // 대상 추격
    Attack,    // 대상 공격
    Flee,      // 대상 반대쪽으로 도주
    Return,    // 집(목줄 기준점)으로 복귀
    Disabled,  // 행동 불가(기절, 스폰 연출)
    Cutscene,  // 연출 재생
    Sleep,     // 잠
    Wake,      // 깨어나는 연출
    Recover,   // 체력 일부 회복
    Dead,      // 사망
    Count,
};

// 규칙 테이블이 쓰는 조건. StateRegistry 에 함수로 등록된다.
enum class Condition : int
{
    SeesPlayer,        // 시야 안에 플레이어가 있다(없던 대상을 새로 잡음)
    HasTarget,         // 대상이 있다(맞았거나 이미 잡음)
    NoTarget,          // 대상이 없다
    LostTarget,        // 대상이 시야의 1.2 배보다 멀다
    InAttackRange,     // 대상이 공격 거리 안이다
    OutOfAttackRange,  // 대상이 공격 거리 밖이다
    BeyondLeash,       // 목줄 기준점에서 목줄 길이보다 멀어졌다
    Arrived,           // 이동이 끝났다
    Count,
};

// 상태 Update() 의 결과
enum class UpdateResult : int
{
    Continue,  // 이어서 규칙 테이블을 검사한다
    Busy,      // 동작 중(공격 등). 이번 생각에서는 상태를 바꾸지 않는다
    Changed,   // 이미 다른 상태로 바꿨다
};

// Disabled 상태에 들어간 이유. 값이 큰 이유가 작은 이유를 덮어쓴다.
enum class DisableReason : int
{
    None,
    Stun,
    Spawn,
};

// 몬스터는 이 간격(ms)마다 한 번 생각한다(상태 갱신·규칙 검사).
constexpr int64_t kThinkIntervalMs = 100;

std::string_view ToString(StateId id);
std::string_view ToString(Condition condition);
std::string_view ToString(DisableReason reason);

bool TryParse(std::string_view text, StateId& out);
bool TryParse(std::string_view text, Condition& out);

}  // namespace fsm
