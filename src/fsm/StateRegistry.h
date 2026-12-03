#pragma once

#include <array>
#include <memory>

#include "State.h"
#include "Types.h"

namespace fsm
{

// 상태 객체와 조건 함수를 한곳에 모은다. 상태·조건을 늘릴 때는 여기에 등록만 하면 된다.
class StateRegistry
{
public:
    using ConditionFunc = bool (*)(World&, Monster&);

    static StateRegistry& Instance();

    State& Get(StateId id) const;
    bool Check(World& world, Condition condition, Monster& monster) const;

    void Register(Condition condition, ConditionFunc func);

private:
    StateRegistry();
    void Add(std::unique_ptr<State> state);

    std::array<std::unique_ptr<State>, static_cast<size_t>(StateId::Count)> states_;
    std::array<ConditionFunc, static_cast<size_t>(Condition::Count)> conditions_{};
};

}  // namespace fsm
