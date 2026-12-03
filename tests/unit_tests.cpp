// 작은 단위 테스트. 외부 테스트 프레임워크 없이 CHECK 매크로만 쓴다.

#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "fsm/Ai.h"

namespace
{

using namespace fsm;

int g_failures = 0;

#define CHECK(expr)                                                               \
    do                                                                            \
    {                                                                             \
        if (!(expr))                                                              \
        {                                                                         \
            std::printf("  CHECK 실패: %s (%s:%d)\n", #expr, __FILE__, __LINE__); \
            ++g_failures;                                                         \
        }                                                                         \
    } while (false)

// 스폰 연출을 건너뛰고 대기 상태로 둔 몬스터 하나가 있는 월드
World MakeWorld(Vec2 monsterHome, Vec2 playerPos)
{
    World world;
    world.player.pos = playerPos;
    Monster& monster = world.AddMonster(monsterHome);
    monster.hp = monster.stats.maxHp;
    monster.ai.state = StateId::Idle;
    monster.ai.leashAnchor = monsterHome;
    return world;
}

void RuleTableKeepsOrder()
{
    RuleTable table;
    std::string error;
    CHECK(table.Load("chase beyond_leash return\nchase in_attack_range attack # 주석\n\n", error));
    const std::vector<Rule>& rules = table.For(StateId::Chase);
    CHECK(rules.size() == 2);
    CHECK(rules[0].condition == Condition::BeyondLeash && rules[0].next == StateId::Return);
    CHECK(rules[1].condition == Condition::InAttackRange && rules[1].next == StateId::Attack);
    CHECK(table.For(StateId::Idle).empty());
}

void RuleTableRejectsBadLine()
{
    RuleTable table;
    std::string error;
    CHECK(!table.Load("idle sees_player chase\nidle teleports chase\n", error));
    CHECK(error.find("2째 줄") != std::string::npos);
    CHECK(!table.Load("idle sees_player\n", error));
}

void ChangeToSameStateDoesNothing()
{
    World world = MakeWorld(Vec2{100.0f, 100.0f}, Vec2{600.0f, 400.0f});
    Monster& monster = world.monsters.front();
    world.nowMs = 500;
    CHECK(!ai::ChangeState(world, monster, StateId::Idle, "test"));
    CHECK(monster.ai.stateSinceMs == 0);  // 다시 들어오지 않았으므로 시각이 그대로
}

void FleeNeedsTarget()
{
    World world = MakeWorld(Vec2{300.0f, 240.0f}, Vec2{340.0f, 240.0f});
    Monster& monster = world.monsters.front();
    CHECK(!ai::ChangeState(world, monster, StateId::Flee, "test"));
    monster.hasTarget = true;
    CHECK(ai::ChangeState(world, monster, StateId::Flee, "test"));
    CHECK(monster.ai.state == StateId::Flee);
    CHECK(monster.moving && monster.moveDest.x < monster.pos.x);  // 대상 반대(왼쪽)로
}

void SeesPlayerStartsChase()
{
    World world = MakeWorld(Vec2{300.0f, 240.0f}, Vec2{400.0f, 240.0f});  // 거리 100 < 시야 150
    Monster& monster = world.monsters.front();
    ai::Think(world, monster);
    CHECK(monster.ai.state == StateId::Chase);
    CHECK(monster.hasTarget);
}

void ThinkRespectsInterval()
{
    World world = MakeWorld(Vec2{300.0f, 240.0f}, Vec2{600.0f, 440.0f});
    Monster& monster = world.monsters.front();
    world.nowMs = 0;
    ai::Think(world, monster);
    const int64_t first = monster.ai.lastThinkMs;
    world.nowMs = kThinkIntervalMs - 1;
    ai::Think(world, monster);
    CHECK(monster.ai.lastThinkMs == first);
    world.nowMs = kThinkIntervalMs;
    ai::Think(world, monster);
    CHECK(monster.ai.lastThinkMs == kThinkIntervalMs);
}

void SpawnIsNotOverriddenByStun()
{
    World world = MakeWorld(Vec2{300.0f, 240.0f}, Vec2{600.0f, 440.0f});
    Monster& monster = world.monsters.front();
    ai::Spawn(world, monster);
    ai::Disable(world, monster, DisableReason::Stun, 5000);
    CHECK(monster.ai.state == StateId::Disabled);
    CHECK(monster.ai.disableReason == DisableReason::Spawn);
}

// 생각을 dtMs 마다 untilMs 까지 돌린다.
void RunUntil(World& world, Monster& monster, int64_t untilMs, int dtMs = 50)
{
    while (world.nowMs < untilMs)
    {
        world.nowMs += dtMs;
        ai::Think(world, monster);
    }
}

void DeadBlocksEverythingButSpawn()
{
    World world = MakeWorld(Vec2{300.0f, 240.0f}, Vec2{600.0f, 440.0f});
    Monster& monster = world.monsters.front();
    ai::Kill(world, monster);
    CHECK(monster.ai.state == StateId::Dead);
    CHECK(monster.hp == 0);

    CHECK(!ai::ChangeState(world, monster, StateId::Idle, "test"));
    ai::ForceState(world, monster, StateId::Recover);
    ai::Disable(world, monster, DisableReason::Stun, 5000);
    ai::PlayCutscene(world, monster, 2000);
    ai::Damage(world, monster, 100);
    CHECK(monster.ai.state == StateId::Dead);
    CHECK(monster.hp == 0);
}

void DeadDisappearsThenRespawnsAtHome()
{
    const Vec2 home{300.0f, 240.0f};
    World world = MakeWorld(home, Vec2{600.0f, 440.0f});
    Monster& monster = world.monsters.front();
    monster.pos = Vec2{350.0f, 260.0f};  // 집이 아닌 곳에서 죽는다
    ai::Kill(world, monster);

    RunUntil(world, monster, monster.stats.corpseTimeMs - 100);
    CHECK(ai::IsVisible(monster));  // 사라지기 전(깜박이는 동안)
    RunUntil(world, monster, monster.stats.corpseTimeMs + 100);
    CHECK(!ai::IsVisible(monster));
    CHECK(monster.ai.state == StateId::Dead);

    RunUntil(world, monster, monster.stats.respawnTimeMs + 100);
    CHECK(monster.ai.state == StateId::Disabled);
    CHECK(monster.ai.disableReason == DisableReason::Spawn);
    CHECK(ai::IsVisible(monster));
    CHECK(monster.hp == monster.stats.maxHp);
    CHECK(Length(monster.pos - home) < 0.5f);
}

void StunButtonLastsFiveSeconds()
{
    World world = MakeWorld(Vec2{300.0f, 240.0f}, Vec2{600.0f, 440.0f});
    Monster& monster = world.monsters.front();
    ai::ForceState(world, monster, StateId::Disabled);
    CHECK(monster.ai.state == StateId::Disabled);
    RunUntil(world, monster, 4900);
    CHECK(monster.ai.state == StateId::Disabled);
    RunUntil(world, monster, 5100);
    CHECK(monster.ai.state == StateId::Idle);
}

void FleeRefillsHpWhenDone()
{
    World world = MakeWorld(Vec2{300.0f, 240.0f}, Vec2{340.0f, 240.0f});
    Monster& monster = world.monsters.front();
    monster.hp = 300;
    monster.hasTarget = true;
    CHECK(ai::ChangeState(world, monster, StateId::Flee, "test"));
    RunUntil(world, monster, monster.stats.fleeTimeMs - 100);
    CHECK(monster.hp == 300);  // 도주 중에는 그대로
    RunUntil(world, monster, monster.stats.fleeTimeMs + 200);
    CHECK(monster.ai.state != StateId::Flee);
    CHECK(monster.hp == monster.stats.maxHp);
}

void ReturnIsLockedUntilArrival()
{
    const Vec2 anchor{100.0f, 240.0f};
    World world = MakeWorld(anchor, Vec2{600.0f, 440.0f});
    Monster& monster = world.monsters.front();
    monster.pos = Vec2{400.0f, 240.0f};  // 기준점에서 300 떨어짐(달리기 150/초 → 2초)
    monster.hp = 500;
    monster.hasTarget = true;
    monster.engaged = true;  // 쫓다가 돌아가는 중(대기를 떠날 때 기준점을 옮기지 않음)
    CHECK(ai::ChangeState(world, monster, StateId::Return, "test"));
    CHECK(!monster.hasTarget);

    // 복귀 중에는 어떤 상태로도 바뀌지 않고, 피해·대상도 받지 않는다.
    CHECK(!ai::ChangeState(world, monster, StateId::Idle, "test"));
    ai::ForceState(world, monster, StateId::Dead);
    ai::ForceState(world, monster, StateId::Disabled);
    ai::ForceState(world, monster, StateId::Cutscene);
    ai::Damage(world, monster, 200);
    CHECK(monster.ai.state == StateId::Return);
    CHECK(monster.hp == 500);
    CHECK(!monster.hasTarget);

    // 도착하면 체력을 채우고 대기로 간다.
    while (world.nowMs < 3000)
    {
        world.nowMs += 50;
        ai::StepMovement(monster, 50);
        ai::Think(world, monster);
    }
    CHECK(monster.ai.state == StateId::Idle);
    CHECK(monster.hp == monster.stats.maxHp);
    CHECK(Length(monster.pos - anchor) < 0.5f);
}

void RecoverAddsHpAndKeepsTarget()
{
    // 전투 중 회복: 25% 더하고, 대상을 유지한 채 추격으로 돌아간다.
    World world = MakeWorld(Vec2{300.0f, 240.0f}, Vec2{340.0f, 240.0f});
    Monster& monster = world.monsters.front();
    monster.hasTarget = true;
    monster.engaged = true;
    monster.ai.state = StateId::Attack;
    monster.hp = 400;

    ai::ForceState(world, monster, StateId::Recover);
    CHECK(monster.ai.state == StateId::Recover);
    CHECK(monster.hp == 650);
    CHECK(monster.hasTarget);

    ai::Think(world, monster);
    CHECK(monster.ai.state == StateId::Chase);
    CHECK(monster.hasTarget);

    // 최대치를 넘지 않는다.
    monster.hp = 900;
    monster.ai.state = StateId::Attack;
    ai::ForceState(world, monster, StateId::Recover);
    CHECK(monster.hp == monster.stats.maxHp);
}

void RecoverWithoutTargetGoesIdle()
{
    World world = MakeWorld(Vec2{300.0f, 240.0f}, Vec2{600.0f, 440.0f});
    Monster& monster = world.monsters.front();
    monster.hp = 100;
    ai::ForceState(world, monster, StateId::Recover);
    CHECK(monster.hp == 350);
    ai::Think(world, monster);
    CHECK(monster.ai.state == StateId::Idle);
}

}  // namespace

int main()
{
    const std::vector<std::pair<const char*, std::function<void()>>> tests = {
        {"RuleTableKeepsOrder", RuleTableKeepsOrder},
        {"RuleTableRejectsBadLine", RuleTableRejectsBadLine},
        {"ChangeToSameStateDoesNothing", ChangeToSameStateDoesNothing},
        {"FleeNeedsTarget", FleeNeedsTarget},
        {"SeesPlayerStartsChase", SeesPlayerStartsChase},
        {"ThinkRespectsInterval", ThinkRespectsInterval},
        {"SpawnIsNotOverriddenByStun", SpawnIsNotOverriddenByStun},
        {"DeadBlocksEverythingButSpawn", DeadBlocksEverythingButSpawn},
        {"DeadDisappearsThenRespawnsAtHome", DeadDisappearsThenRespawnsAtHome},
        {"StunButtonLastsFiveSeconds", StunButtonLastsFiveSeconds},
        {"FleeRefillsHpWhenDone", FleeRefillsHpWhenDone},
        {"ReturnIsLockedUntilArrival", ReturnIsLockedUntilArrival},
        {"RecoverAddsHpAndKeepsTarget", RecoverAddsHpAndKeepsTarget},
        {"RecoverWithoutTargetGoesIdle", RecoverWithoutTargetGoesIdle},
    };

    for (const auto& [name, test] : tests)
    {
        const int before = g_failures;
        test();
        std::printf("%s %s\n", g_failures == before ? "PASS" : "FAIL", name);
    }
    std::printf("%s (%zu tests)\n", g_failures == 0 ? "ALL PASS" : "FAILED", tests.size());
    return g_failures == 0 ? 0 : 1;
}
