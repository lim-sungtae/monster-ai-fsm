#include "StateRegistry.h"

#include <stdexcept>
#include <string>

#include "Conditions.h"
#include "States.h"

namespace fsm
{

StateRegistry& StateRegistry::Instance()
{
    static StateRegistry instance;
    return instance;
}

StateRegistry::StateRegistry()
{
    Add(std::make_unique<IdleState>());
    Add(std::make_unique<PatrolState>());
    Add(std::make_unique<ChaseState>());
    Add(std::make_unique<AttackState>());
    Add(std::make_unique<FleeState>());
    Add(std::make_unique<ReturnState>());
    Add(std::make_unique<DisabledState>());
    Add(std::make_unique<CutsceneState>());
    Add(std::make_unique<SleepState>());
    Add(std::make_unique<WakeState>());
    Add(std::make_unique<RecoverState>());
    Add(std::make_unique<DeadState>());

    conditions::RegisterAll(*this);

    // 빠진 상태·조건이 있으면 시작할 때 바로 알린다.
    for (size_t i = 0; i < states_.size(); ++i)
    {
        if (states_[i] == nullptr)
        {
            throw std::logic_error("상태가 등록되지 않음: " +
                                   std::string(ToString(static_cast<StateId>(i))));
        }
    }
    for (size_t i = 0; i < conditions_.size(); ++i)
    {
        if (conditions_[i] == nullptr)
        {
            throw std::logic_error("조건이 등록되지 않음: " +
                                   std::string(ToString(static_cast<Condition>(i))));
        }
    }
}

void StateRegistry::Add(std::unique_ptr<State> state)
{
    const auto index = static_cast<size_t>(state->Id());
    states_[index] = std::move(state);
}

State& StateRegistry::Get(StateId id) const
{
    return *states_[static_cast<size_t>(id)];
}

bool StateRegistry::Check(World& world, Condition condition, Monster& monster) const
{
    return conditions_[static_cast<size_t>(condition)](world, monster);
}

void StateRegistry::Register(Condition condition, ConditionFunc func)
{
    conditions_[static_cast<size_t>(condition)] = func;
}

}  // namespace fsm
