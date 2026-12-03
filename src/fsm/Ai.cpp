#include "Ai.h"

#include <string>

#include "State.h"
#include "StateRegistry.h"

namespace fsm::ai
{

namespace
{

std::string Name(StateId id)
{
    return std::string(ToString(id));
}

std::string PosText(Vec2 pos)
{
    return "(" + std::to_string(static_cast<int>(pos.x)) + ", " +
           std::to_string(static_cast<int>(pos.y)) + ")";
}

// 지금 상태를 떠날 수 있는지(기절·연출처럼 값을 먼저 바꾸는 입구에서 미리 확인)
bool CanLeaveNow(World& world, Monster& monster)
{
    return StateRegistry::Instance().Get(monster.ai.state).CanLeave(world, monster);
}

}  // namespace

// ================================================================ 구동

void Tick(World& world, int dtMs)
{
    // 플레이어가 먼저 움직이고, 몬스터는 그 위치를 보고 판단한다.
    StepPlayer(world, dtMs);
    for (Monster& monster : world.monsters)
    {
        StepMovement(monster, dtMs);
        if (world.autoThink)
        {
            Think(world, monster);
        }
    }
}

void Think(World& world, Monster& monster)
{
    if (world.nowMs - monster.ai.lastThinkMs < kThinkIntervalMs)
    {
        return;
    }
    monster.ai.lastThinkMs = world.nowMs;

    // ① 현재 상태의 Update. 상태가 바뀌었거나 동작 중이면 이번 생각은 여기서 끝.
    const StateId before = monster.ai.state;
    const UpdateResult result = StateRegistry::Instance().Get(before).Update(world, monster);
    if (result != UpdateResult::Continue || monster.ai.state != before)
    {
        return;
    }

    // ② 규칙 테이블
    if (ApplyRules(world, monster))
    {
        return;
    }

    // ③ 상태 고유의 전이(시간 경과·도착 등)
    StateRegistry::Instance().Get(monster.ai.state).Fallback(world, monster);
}

bool ApplyRules(World& world, Monster& monster)
{
    const StateRegistry& registry = StateRegistry::Instance();
    for (const Rule& rule : world.rules.For(monster.ai.state))
    {
        if (!registry.Check(world, rule.condition, monster))
        {
            continue;
        }
        if (ChangeState(
                world, monster, rule.next, "규칙: " + std::string(ToString(rule.condition))))
        {
            return true;
        }
    }
    return false;
}

bool ChangeState(World& world, Monster& monster, StateId to, std::string_view reason)
{
    const StateRegistry& registry = StateRegistry::Instance();
    const std::string why = " <" + std::string(reason) + ">";
    const StateId from = monster.ai.state;

    if (from == to)
    {
        world.Log(monster, "이미 " + Name(to) + " 상태" + why);
        return false;
    }

    // 사망·복귀처럼 끝날 때까지 떠날 수 없는 상태가 있다.
    if (!registry.Get(from).CanLeave(world, monster))
    {
        world.Log(monster, Name(from) + " → " + Name(to) + " 거부(" + Name(from) + " 중)" + why);
        return false;
    }

    State& next = registry.Get(to);
    if (!next.CanEnter(world, monster))
    {
        world.Log(monster, Name(from) + " → " + Name(to) + " 거부(CanEnter)" + why);
        return false;
    }

    world.Log(monster, Name(from) + " → " + Name(to) + why);
    registry.Get(from).Exit(world, monster);
    monster.ai.prevState = from;
    monster.ai.state = to;
    monster.ai.stateSinceMs = world.nowMs;
    next.Enter(world, monster);
    return true;
}

// ================================================================ 바깥 입구

void Spawn(World& world, Monster& monster)
{
    // 처음 만들 때와 같은 값으로 되돌리고, 스폰 연출(Disabled) 상태에서 시작한다.
    ForgetTarget(world, monster);
    monster.ai = AiData{};
    monster.ai.leashAnchor = monster.home;
    monster.ai.state = StateId::Disabled;
    monster.ai.prevState = StateId::Disabled;
    monster.ai.disableReason = DisableReason::Spawn;
    monster.ai.stateSinceMs = world.nowMs;
    monster.pos = monster.home;
    monster.hp = monster.stats.maxHp;
    monster.attackStartMs = -1000000;
    monster.attackCount = 0;
    Stop(monster);
    world.Log(monster, "스폰 " + PosText(monster.home) + " → disabled <spawn>");
    StateRegistry::Instance().Get(StateId::Disabled).Enter(world, monster);
}

void Disable(World& world, Monster& monster, DisableReason reason, int durationMs)
{
    if (!CanLeaveNow(world, monster))
    {
        world.Log(monster,
                  "disabled(" + std::string(ToString(reason)) +
                      ") 무시: " + Name(monster.ai.state) + " 중");
        return;
    }
    // 더 강한 이유(스폰 연출 등)가 걸려 있으면 덮어쓰지 않는다.
    if (monster.ai.state == StateId::Disabled && monster.ai.disableReason > reason)
    {
        world.Log(monster,
                  "disabled(" + std::string(ToString(reason)) +
                      ") 무시: " + std::string(ToString(monster.ai.disableReason)) + " 진행 중");
        return;
    }

    monster.ai.disableReason = reason;
    monster.ai.stunEndMs = world.nowMs + durationMs;
    monster.attackStartMs = -1000000;
    Stop(monster);
    if (monster.ai.state == StateId::Disabled)
    {
        world.Log(monster, "disabled 연장 <" + std::string(ToString(reason)) + ">");
        return;
    }
    ChangeState(world, monster, StateId::Disabled, std::string(ToString(reason)));
}

void PlayCutscene(World& world, Monster& monster, int durationMs)
{
    if (!CanLeaveNow(world, monster))
    {
        world.Log(monster, "연출 무시: " + Name(monster.ai.state) + " 중");
        return;
    }
    monster.ai.cutsceneEndMs = world.nowMs + durationMs;
    Stop(monster);
    ChangeState(world, monster, StateId::Cutscene, "연출 " + std::to_string(durationMs) + "ms");
}

void Kill(World& world, Monster& monster)
{
    ChangeState(world, monster, StateId::Dead, "사망");
}

void Damage(World& world, Monster& monster, int amount)
{
    if (!monster.IsAlive())
    {
        world.Log(monster, "피해 무시: 이미 죽음");
        return;
    }
    // 복귀 중에는 무적이고 대상도 잡지 않는다(끌고 다니며 때리는 것을 막는다).
    if (monster.ai.state == StateId::Return)
    {
        world.Log(monster, "피해 무시: 복귀 중");
        return;
    }
    monster.hp = std::max(0, monster.hp - amount);
    monster.hasTarget = true;
    world.Log(monster,
              "피해 " + std::to_string(amount) + " → HP " + std::to_string(monster.hp) + "/" +
                  std::to_string(monster.stats.maxHp) + ", 대상 잡음");
    if (monster.hp == 0)
    {
        Kill(world, monster);
    }
}

void ForceState(World& world, Monster& monster, StateId state)
{
    switch (state)
    {
    case StateId::Disabled:
        Disable(world, monster, DisableReason::Stun, monster.stats.stunTimeMs);
        break;
    case StateId::Cutscene:
        PlayCutscene(world, monster, 2000);
        break;
    default:
        ChangeState(world, monster, state, "버튼");
        break;
    }
}

void RemoveMonster(World& world, int id)
{
    if (Monster* monster = world.FindMonster(id))
    {
        world.Log(*monster, "제거");
        world.EraseMonster(id);
    }
}

// ================================================================ 대상

Player* Target(World& world, Monster& monster)
{
    return monster.hasTarget ? &world.player : nullptr;
}

bool LookForPlayer(World& world, Monster& monster)
{
    if (world.player.inSafeZone || !Within(world.player.pos, monster.pos, monster.stats.viewRange))
    {
        return false;
    }
    monster.hasTarget = true;
    world.Log(monster, "플레이어 발견");
    return true;
}

void ForgetTarget(World& /*world*/, Monster& monster)
{
    monster.hasTarget = false;
    monster.engaged = false;
}

// ================================================================ 공격 위치

Vec2 AttackSpot(World& /*world*/, Monster& monster, const Player& target)
{
    const float distance = monster.stats.attackRange - monster.stats.chaseGap + target.radius;
    const Vec2 dir = Normalize(target.pos - monster.pos);
    if (dir.x == 0.0f && dir.y == 0.0f)
    {
        return monster.pos;
    }
    return target.pos - dir * distance;
}

// ================================================================ 이동

void MoveTo(World& /*world*/, Monster& monster, Vec2 dest)
{
    dest = ClampToWorld(dest, monster.stats.radius);
    if (Length(dest - monster.pos) < 0.5f)
    {
        monster.moving = false;
        return;
    }
    monster.moveDest = dest;
    monster.moving = true;
}

void Stop(Monster& monster)
{
    monster.moving = false;
}

void StepMovement(Monster& monster, int dtMs)
{
    if (!monster.moving)
    {
        return;
    }
    const float speed = monster.walking ? monster.stats.walkSpeed : monster.stats.runSpeed;
    const float step = speed * static_cast<float>(dtMs) / 1000.0f;
    const Vec2 diff = monster.moveDest - monster.pos;
    const float distance = Length(diff);
    if (distance <= step)
    {
        monster.pos = monster.moveDest;
        monster.moving = false;
        return;
    }
    monster.pos = monster.pos + diff * (step / distance);
}

bool IsVisible(const Monster& monster)
{
    return !(monster.ai.state == StateId::Dead && monster.ai.corpseGone);
}

bool IsAttacking(const World& world, const Monster& monster)
{
    return world.nowMs - monster.attackStartMs < monster.stats.attackWindupMs;
}

Vec2 ClampToWorld(Vec2 pos, float margin)
{
    return Vec2{std::clamp(pos.x, margin, World::kWidth - margin),
                std::clamp(pos.y, margin, World::kHeight - margin)};
}

// ================================================================ 플레이어

void TeleportPlayer(World& world, Vec2 pos)
{
    world.player.pos = ClampToWorld(pos, world.player.radius);
    world.player.moving = false;
    world.Log("플레이어 순간이동 " + PosText(world.player.pos));
}

void WalkPlayerTo(World& world, Vec2 dest)
{
    Player& player = world.player;
    player.moveDest = ClampToWorld(dest, player.radius);
    player.moving = Length(player.moveDest - player.pos) >= 0.5f;
    if (player.moving)
    {
        world.Log("플레이어 걸어감 → " + PosText(player.moveDest));
    }
}

void NudgePlayer(World& world, Vec2 dir, int dtMs)
{
    Player& player = world.player;
    const Vec2 unit = Normalize(dir);
    if (unit.x == 0.0f && unit.y == 0.0f)
    {
        return;
    }
    player.moving = false;
    const float step = player.speed * static_cast<float>(dtMs) / 1000.0f;
    player.pos = ClampToWorld(player.pos + unit * step, player.radius);
}

void StepPlayer(World& world, int dtMs)
{
    Player& player = world.player;
    if (!player.moving)
    {
        return;
    }
    const float step = player.speed * static_cast<float>(dtMs) / 1000.0f;
    const Vec2 diff = player.moveDest - player.pos;
    const float distance = Length(diff);
    if (distance <= step)
    {
        player.pos = player.moveDest;
        player.moving = false;
        world.Log("플레이어 도착 " + PosText(player.pos));
        return;
    }
    player.pos = player.pos + diff * (step / distance);
}

void SetSafeZone(World& world, bool inSafeZone)
{
    world.player.inSafeZone = inSafeZone;
    world.Log(inSafeZone ? "플레이어 안전지대 들어감" : "플레이어 안전지대 나옴");
}

}  // namespace fsm::ai
