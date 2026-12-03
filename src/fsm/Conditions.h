#pragma once

namespace fsm
{

struct World;
struct Monster;
class StateRegistry;

// 규칙 테이블이 쓰는 조건 함수들. 이름은 Types.h 의 Condition 과 같다.
namespace conditions
{

void RegisterAll(StateRegistry& registry);

bool SeesPlayer(World& world, Monster& monster);
bool HasTarget(World& world, Monster& monster);
bool NoTarget(World& world, Monster& monster);
bool LostTarget(World& world, Monster& monster);
bool InAttackRange(World& world, Monster& monster);
bool OutOfAttackRange(World& world, Monster& monster);
bool BeyondLeash(World& world, Monster& monster);
bool Arrived(World& world, Monster& monster);

}  // namespace conditions

}  // namespace fsm
