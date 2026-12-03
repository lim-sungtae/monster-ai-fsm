#include "States.h"

#include <string>

#include "Ai.h"
#include "World.h"

namespace fsm
{

namespace
{

int64_t TimeInState(const World& world, const Monster& monster)
{
    return world.nowMs - monster.ai.stateSinceMs;
}

// 대상 반대 방향으로 시야 거리만큼(월드 안으로 자름)
Vec2 FleeSpot(const Monster& monster, const Player& target)
{
    const Vec2 dir = Normalize(monster.pos - target.pos);
    return ai::ClampToWorld(monster.pos + dir * monster.stats.viewRange, monster.stats.radius);
}

}  // namespace

// ---------------------------------------------------------------- Idle
void IdleState::Enter(World& /*world*/, Monster& monster)
{
    monster.ai.idleWaitMs = monster.random.Range(monster.stats.idleMinMs, monster.stats.idleMaxMs);
}

void IdleState::Exit(World& /*world*/, Monster& monster)
{
    // 전투 중이 아닐 때 떠나는 자리가 다음 전투의 목줄 기준점이 된다.
    if (!monster.engaged)
    {
        monster.ai.leashAnchor = monster.pos;
    }
}

void IdleState::Fallback(World& world, Monster& monster)
{
    if (TimeInState(world, monster) > monster.ai.idleWaitMs)
    {
        ai::ChangeState(world, monster, StateId::Patrol, "대기 끝");
    }
}

// ---------------------------------------------------------------- Patrol
void PatrolState::Enter(World& world, Monster& monster)
{
    // 집 둘레 정사각형에서 정수 좌표를 뽑고, 배회 반경 밖이면 원 위로 당긴다.
    const int range = static_cast<int>(monster.stats.wanderRange);
    const int offsetX = monster.random.Range(-range, range);
    const int offsetY = monster.random.Range(-range, range);
    Vec2 offset{static_cast<float>(offsetX), static_cast<float>(offsetY)};
    const float length = Length(offset);
    if (length > monster.stats.wanderRange)
    {
        offset = offset * (monster.stats.wanderRange / length);
    }

    monster.walking = true;
    ai::MoveTo(world, monster, monster.home + offset);
}

void PatrolState::Exit(World& /*world*/, Monster& monster)
{
    monster.ai.leashAnchor = monster.pos;
}

void PatrolState::Fallback(World& world, Monster& monster)
{
    if (!monster.moving)
    {
        ai::ChangeState(world, monster, StateId::Idle, "배회 도착");
    }
}

// ---------------------------------------------------------------- Chase
void ChaseState::Enter(World& world, Monster& monster)
{
    Player* target = ai::Target(world, monster);
    if (target == nullptr)
    {
        return;
    }
    if (target->inSafeZone)
    {
        ai::ChangeState(world, monster, StateId::Return, "대상이 안전지대");
        return;
    }

    monster.engaged = true;
    monster.walking = false;
    ai::MoveTo(world, monster, ai::AttackSpot(world, monster, *target));
    monster.ai.lastSeenTargetPos = target->pos;
}

void ChaseState::Exit(World& /*world*/, Monster& monster)
{
    monster.ai.lastSeenTargetPos = monster.pos;
}

UpdateResult ChaseState::Update(World& world, Monster& monster)
{
    Player* target = ai::Target(world, monster);
    if (target == nullptr)
    {
        return UpdateResult::Continue;
    }
    if (target->inSafeZone)
    {
        ai::ChangeState(world, monster, StateId::Return, "대상이 안전지대");
        return UpdateResult::Changed;
    }

    // 대상이 조금 움직였을 때는 경로를 다시 잡지 않는다.
    const float repathDistance = monster.stats.chaseGap + target->radius;
    if (Length(monster.ai.lastSeenTargetPos - target->pos) >= repathDistance)
    {
        ai::MoveTo(world, monster, ai::AttackSpot(world, monster, *target));
        monster.ai.lastSeenTargetPos = target->pos;
    }
    return UpdateResult::Continue;
}

// ---------------------------------------------------------------- Attack
void AttackState::Enter(World& /*world*/, Monster& monster)
{
    ai::Stop(monster);
    monster.engaged = true;
}

UpdateResult AttackState::Update(World& world, Monster& monster)
{
    // 공격 동작 중에는 상태를 바꾸지 않는다.
    if (ai::IsAttacking(world, monster))
    {
        return UpdateResult::Busy;
    }

    Player* target = ai::Target(world, monster);
    if (target == nullptr)
    {
        return UpdateResult::Continue;
    }
    if (target->inSafeZone)
    {
        ai::ChangeState(world, monster, StateId::Return, "대상이 안전지대");
        return UpdateResult::Changed;
    }

    // 공격 거리에 들어오자마자 공격 상태가 되므로, 대상이 움직이면 공격 사이사이 다시 다가간다.
    const Vec2 spot =
        ai::ClampToWorld(ai::AttackSpot(world, monster, *target), monster.stats.radius);
    if (Length(spot - monster.pos) > 4.0f &&
        (!monster.moving || Length(monster.moveDest - spot) > 4.0f))
    {
        monster.walking = false;
        ai::MoveTo(world, monster, spot);
    }

    if (world.nowMs - monster.attackStartMs < monster.stats.attackCooldownMs)
    {
        return UpdateResult::Continue;
    }

    monster.attackStartMs = world.nowMs;
    ++monster.attackCount;
    world.Log(monster, "공격 #" + std::to_string(monster.attackCount));
    return UpdateResult::Busy;
}

// ---------------------------------------------------------------- Flee
bool FleeState::CanEnter(World& world, Monster& monster)
{
    // 도망칠 대상이 없거나 도망칠 곳이 없으면(벽에 붙음) 들어오지 않는다.
    const Player* target = ai::Target(world, monster);
    if (target == nullptr)
    {
        return false;
    }
    return Length(FleeSpot(monster, *target) - monster.pos) >= 5.0f;
}

void FleeState::Enter(World& world, Monster& monster)
{
    monster.engaged = true;
    monster.walking = false;
    ai::MoveTo(world, monster, FleeSpot(monster, *ai::Target(world, monster)));
}

void FleeState::Exit(World& world, Monster& monster)
{
    ai::ForgetTarget(world, monster);
    ai::Stop(monster);
}

UpdateResult FleeState::Update(World& world, Monster& monster)
{
    // 다 도망쳤는데 대상이 아직 시야 안이면 한 번 더 도망친다.
    const Player* target = ai::Target(world, monster);
    if (target != nullptr && !monster.moving &&
        Within(target->pos, monster.pos, monster.stats.viewRange))
    {
        ai::MoveTo(world, monster, FleeSpot(monster, *target));
    }
    return UpdateResult::Continue;
}

void FleeState::Fallback(World& world, Monster& monster)
{
    // 도주를 끝까지 마치면 체력을 채운다(기절·사망으로 중간에 끊기면 채우지 않는다).
    if (TimeInState(world, monster) > monster.stats.fleeTimeMs)
    {
        monster.hp = monster.stats.maxHp;
        world.Log(monster, "도주 완료: HP 가득");
        ai::ChangeState(world, monster, StateId::Idle, "도주 끝");
    }
}

// ---------------------------------------------------------------- Return
bool ReturnState::CanLeave(World& /*world*/, Monster& monster)
{
    // 도착할 때까지는 다른 상태로 바뀌지 않는다(복귀 중 끼어들기 금지).
    return !monster.moving;
}

void ReturnState::Enter(World& world, Monster& monster)
{
    ai::ForgetTarget(world, monster);
    monster.walking = false;
    ai::MoveTo(world, monster, monster.ai.leashAnchor);
}

void ReturnState::Fallback(World& world, Monster& monster)
{
    // 복귀를 끝까지 마쳤을 때만 체력을 채운다(쫓다 놓친 몬스터를 다시 잡을 때 공정하게).
    // 복귀 중에는 피해를 받지 않으므로(ai::Damage) 도착 전까지 체력은 그대로다.
    if (!monster.moving)
    {
        monster.hp = monster.stats.maxHp;
        world.Log(monster, "복귀 완료: HP 가득");
        ai::ChangeState(world, monster, StateId::Idle, "복귀 도착");
    }
}

// ---------------------------------------------------------------- Disabled
void DisabledState::Enter(World& /*world*/, Monster& monster)
{
    ai::Stop(monster);
}

void DisabledState::Exit(World& /*world*/, Monster& monster)
{
    monster.ai.disableReason = DisableReason::None;
}

void DisabledState::Fallback(World& world, Monster& monster)
{
    switch (monster.ai.disableReason)
    {
    case DisableReason::Stun:
        if (world.nowMs >= monster.ai.stunEndMs)
        {
            ai::ChangeState(world, monster, StateId::Idle, "기절 끝");
        }
        break;
    case DisableReason::Spawn:
        if (TimeInState(world, monster) >= monster.stats.spawnTimeMs)
        {
            const StateId next = monster.stats.startsAsleep ? StateId::Sleep : StateId::Idle;
            ai::ChangeState(world, monster, next, "스폰 연출 끝");
        }
        break;
    default:
        ai::ChangeState(world, monster, StateId::Idle, "이유 없음");
        break;
    }
}

// ---------------------------------------------------------------- Cutscene
void CutsceneState::Exit(World& world, Monster& monster)
{
    monster.ai.cutsceneEndMs = world.nowMs;
}

void CutsceneState::Fallback(World& world, Monster& monster)
{
    if (world.nowMs >= monster.ai.cutsceneEndMs)
    {
        ai::ChangeState(world, monster, StateId::Idle, "연출 끝");
    }
}

// ---------------------------------------------------------------- Sleep
void SleepState::Enter(World& /*world*/, Monster& monster)
{
    ai::Stop(monster);
}

// ---------------------------------------------------------------- Wake
void WakeState::Fallback(World& world, Monster& monster)
{
    if (TimeInState(world, monster) > monster.stats.wakeTimeMs)
    {
        ai::ChangeState(world, monster, StateId::Idle, "깨어남 끝");
    }
}

// ---------------------------------------------------------------- Recover
void RecoverState::Enter(World& world, Monster& monster)
{
    // 최대 체력의 일정 비율만큼 채운다(최대치를 넘지 않음). 대상은 그대로 둔다.
    ai::Stop(monster);
    const int before = monster.hp;
    const int amount =
        static_cast<int>(static_cast<float>(monster.stats.maxHp) * monster.stats.recoverRatio);
    monster.hp = std::min(monster.stats.maxHp, monster.hp + amount);
    world.Log(monster, "회복: HP " + std::to_string(before) + " → " + std::to_string(monster.hp));
}

UpdateResult RecoverState::Update(World& world, Monster& monster)
{
    // 회복은 Enter 에서 끝났다. 대상이 있으면 하던 전투로(추격부터), 없으면 대기로 간다.
    const StateId next = ai::Target(world, monster) != nullptr ? StateId::Chase : StateId::Idle;
    ai::ChangeState(world, monster, next, "회복 끝");
    return UpdateResult::Changed;
}

// ---------------------------------------------------------------- Dead
bool DeadState::CanLeave(World& /*world*/, Monster& /*monster*/)
{
    // 죽은 몬스터는 다시 스폰(ai::Spawn)될 때까지 어떤 상태로도 바뀌지 않는다.
    return false;
}

void DeadState::Enter(World& world, Monster& monster)
{
    monster.hp = 0;
    monster.attackStartMs = -1000000;
    monster.ai.corpseGone = false;
    ai::Stop(monster);
    ai::ForgetTarget(world, monster);
}

void DeadState::Fallback(World& world, Monster& monster)
{
    // 잠시 제자리에 남았다가(화면에서는 깜박임) 사라지고, 정해진 시간이 지나면 처음 자리에서 다시 스폰한다.
    const int64_t time = TimeInState(world, monster);
    if (!monster.ai.corpseGone && time >= monster.stats.corpseTimeMs)
    {
        monster.ai.corpseGone = true;
        world.Log(monster, "맵에서 사라짐");
    }
    if (time >= monster.stats.respawnTimeMs)
    {
        world.Log(monster, "다시 스폰");
        ai::Spawn(world, monster);
    }
}

}  // namespace fsm
