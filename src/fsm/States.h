#pragma once

#include "State.h"

namespace fsm
{

class IdleState final : public State
{
public:
    IdleState() : State(StateId::Idle) {}
    void Enter(World& world, Monster& monster) override;
    void Exit(World& world, Monster& monster) override;
    void Fallback(World& world, Monster& monster) override;
};

class PatrolState final : public State
{
public:
    PatrolState() : State(StateId::Patrol) {}
    void Enter(World& world, Monster& monster) override;
    void Exit(World& world, Monster& monster) override;
    void Fallback(World& world, Monster& monster) override;
};

class ChaseState final : public State
{
public:
    ChaseState() : State(StateId::Chase) {}
    void Enter(World& world, Monster& monster) override;
    void Exit(World& world, Monster& monster) override;
    UpdateResult Update(World& world, Monster& monster) override;
};

class AttackState final : public State
{
public:
    AttackState() : State(StateId::Attack) {}
    void Enter(World& world, Monster& monster) override;
    UpdateResult Update(World& world, Monster& monster) override;
};

class FleeState final : public State
{
public:
    FleeState() : State(StateId::Flee) {}
    bool CanEnter(World& world, Monster& monster) override;
    void Enter(World& world, Monster& monster) override;
    void Exit(World& world, Monster& monster) override;
    UpdateResult Update(World& world, Monster& monster) override;
    void Fallback(World& world, Monster& monster) override;
};

class ReturnState final : public State
{
public:
    ReturnState() : State(StateId::Return) {}
    bool CanLeave(World& world, Monster& monster) override;
    void Enter(World& world, Monster& monster) override;
    void Fallback(World& world, Monster& monster) override;
};

class DisabledState final : public State
{
public:
    DisabledState() : State(StateId::Disabled) {}
    void Enter(World& world, Monster& monster) override;
    void Exit(World& world, Monster& monster) override;
    void Fallback(World& world, Monster& monster) override;
};

class CutsceneState final : public State
{
public:
    CutsceneState() : State(StateId::Cutscene) {}
    void Exit(World& world, Monster& monster) override;
    void Fallback(World& world, Monster& monster) override;
};

class SleepState final : public State
{
public:
    SleepState() : State(StateId::Sleep) {}
    void Enter(World& world, Monster& monster) override;
};

class WakeState final : public State
{
public:
    WakeState() : State(StateId::Wake) {}
    void Fallback(World& world, Monster& monster) override;
};

class RecoverState final : public State
{
public:
    RecoverState() : State(StateId::Recover) {}
    void Enter(World& world, Monster& monster) override;
    UpdateResult Update(World& world, Monster& monster) override;
};

class DeadState final : public State
{
public:
    DeadState() : State(StateId::Dead) {}
    bool CanLeave(World& world, Monster& monster) override;
    void Enter(World& world, Monster& monster) override;
    void Fallback(World& world, Monster& monster) override;
};

}  // namespace fsm
