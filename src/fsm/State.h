#pragma once

#include "Types.h"

namespace fsm
{

struct World;
struct Monster;

// 상태 하나. 상태 객체는 상태마다 하나만 만들어 모든 몬스터가 같이 쓴다(flyweight).
// 그래서 멤버 변수를 두지 않고, 몬스터마다 다른 값은 Monster::ai 에 둔다.
class State
{
public:
    explicit State(StateId id) : id_(id) {}
    virtual ~State() = default;

    StateId Id() const
    {
        return id_;
    }

    // 이 상태로 들어오기 전에 묻는다. false 면 전이를 거부한다.
    virtual bool CanEnter(World& /*world*/, Monster& /*monster*/)
    {
        return true;
    }

    // 지금 이 상태를 떠날 수 있는지. false 면 어떤 전이(규칙·버튼·기절·연출)도 거부한다.
    // 사망(다시 스폰될 때까지)과 복귀(도착할 때까지)가 false 를 돌려준다.
    virtual bool CanLeave(World& /*world*/, Monster& /*monster*/)
    {
        return true;
    }

    virtual void Enter(World& /*world*/, Monster& /*monster*/) {}
    virtual void Exit(World& /*world*/, Monster& /*monster*/) {}

    // 생각할 때마다 가장 먼저 부른다.
    virtual UpdateResult Update(World& /*world*/, Monster& /*monster*/)
    {
        return UpdateResult::Continue;
    }

    // 규칙 테이블에 맞는 규칙이 없을 때 부른다. 시간 경과·도착처럼 상태 고유의 전이를 둔다.
    virtual void Fallback(World& /*world*/, Monster& /*monster*/) {}

private:
    StateId id_;
};

}  // namespace fsm
