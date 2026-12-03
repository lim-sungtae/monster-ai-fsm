#pragma once

#include <string_view>

#include "Types.h"
#include "World.h"

// 몬스터 AI 구동과 상태 전이, 그리고 상태·조건이 함께 쓰는 도우미
namespace fsm::ai
{

// ---- 구동
// 한 틱: 플레이어 이동 → 몬스터마다 이동 → 생각
void Tick(World& world, int dtMs);
// 생각 한 번: 현재 상태 Update → 규칙 테이블 → 상태 Fallback
void Think(World& world, Monster& monster);
// 규칙 테이블을 위에서부터 검사해 처음 바뀐 규칙에서 멈춘다.
bool ApplyRules(World& world, Monster& monster);
// Exit → 상태 기록 → Enter. 같은 상태로는 바꾸지 않는다(false).
bool ChangeState(World& world, Monster& monster, StateId to, std::string_view reason);

// ---- 바깥에서 상태를 바꾸는 입구
void Spawn(World& world, Monster& monster);
void Disable(World& world, Monster& monster, DisableReason reason, int durationMs);
void PlayCutscene(World& world, Monster& monster, int durationMs);
void Kill(World& world, Monster& monster);
// 피해를 주고 대상을 잡게 한다. 죽었거나 복귀 중이면 무시한다.
void Damage(World& world, Monster& monster, int amount);
// 화면 버튼 한 개 = 이 함수 한 번(기절은 stats.stunTimeMs, 연출은 2초)
void ForceState(World& world, Monster& monster, StateId state);
// 월드에서 뺀다
void RemoveMonster(World& world, int id);

// ---- 대상
Player* Target(World& world, Monster& monster);
// 시야 안의 플레이어를 대상으로 잡는다.
bool LookForPlayer(World& world, Monster& monster);
// 대상을 잊는다.
void ForgetTarget(World& world, Monster& monster);

// ---- 공격 위치
// 대상 쪽으로 공격 거리 안까지 다가간 지점
Vec2 AttackSpot(World& world, Monster& monster, const Player& target);

// ---- 이동
void MoveTo(World& world, Monster& monster, Vec2 dest);
void Stop(Monster& monster);
void StepMovement(Monster& monster, int dtMs);
bool IsAttacking(const World& world, const Monster& monster);
// 죽어서 맵에서 사라진 동안 false
bool IsVisible(const Monster& monster);
Vec2 ClampToWorld(Vec2 pos, float margin);

// ---- 플레이어
void TeleportPlayer(World& world, Vec2 pos);
void WalkPlayerTo(World& world, Vec2 dest);
// 키 입력: dir 방향으로 이번 틱만큼 걷는다(걷기 목적지는 취소)
void NudgePlayer(World& world, Vec2 dir, int dtMs);
void StepPlayer(World& world, int dtMs);
void SetSafeZone(World& world, bool inSafeZone);

}  // namespace fsm::ai
