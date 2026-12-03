#include "Conditions.h"

#include "Ai.h"
#include "StateRegistry.h"
#include "World.h"

namespace fsm::conditions
{

void RegisterAll(StateRegistry& registry)
{
    registry.Register(Condition::SeesPlayer, SeesPlayer);
    registry.Register(Condition::HasTarget, HasTarget);
    registry.Register(Condition::NoTarget, NoTarget);
    registry.Register(Condition::LostTarget, LostTarget);
    registry.Register(Condition::InAttackRange, InAttackRange);
    registry.Register(Condition::OutOfAttackRange, OutOfAttackRange);
    registry.Register(Condition::BeyondLeash, BeyondLeash);
    registry.Register(Condition::Arrived, Arrived);
}

bool SeesPlayer(World& world, Monster& monster)
{
    if (const Player* target = ai::Target(world, monster))
    {
        return Within(target->pos, monster.pos, monster.stats.viewRange);
    }
    return ai::LookForPlayer(world, monster);
}

bool HasTarget(World& world, Monster& monster)
{
    return ai::Target(world, monster) != nullptr;
}

bool NoTarget(World& world, Monster& monster)
{
    return ai::Target(world, monster) == nullptr;
}

bool LostTarget(World& world, Monster& monster)
{
    // 시야보다 조금 더(1.2 배) 멀어져야 놓친다. 경계에서 잡았다 놓쳤다를 되풀이하지 않게 한다.
    const Player* target = ai::Target(world, monster);
    if (target == nullptr)
    {
        return true;
    }
    return !Within(target->pos, monster.pos, monster.stats.viewRange * 1.2f);
}

bool InAttackRange(World& world, Monster& monster)
{
    const Player* target = ai::Target(world, monster);
    if (target == nullptr)
    {
        return false;
    }
    return Within(target->pos, monster.pos, monster.stats.attackRange + target->radius);
}

bool OutOfAttackRange(World& world, Monster& monster)
{
    return !InAttackRange(world, monster);
}

bool BeyondLeash(World& /*world*/, Monster& monster)
{
    return !Within(monster.ai.leashAnchor, monster.pos, monster.stats.leashRange);
}

bool Arrived(World& /*world*/, Monster& monster)
{
    return !monster.moving;
}

}  // namespace fsm::conditions
