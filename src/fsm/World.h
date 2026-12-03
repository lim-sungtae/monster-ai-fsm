#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

#include "RuleTable.h"
#include "Types.h"

namespace fsm
{

struct Vec2
{
    float x = 0.0f;
    float y = 0.0f;
};

inline Vec2 operator+(Vec2 a, Vec2 b)
{
    return Vec2{a.x + b.x, a.y + b.y};
}

inline Vec2 operator-(Vec2 a, Vec2 b)
{
    return Vec2{a.x - b.x, a.y - b.y};
}

inline Vec2 operator*(Vec2 v, float scale)
{
    return Vec2{v.x * scale, v.y * scale};
}

inline float Length(Vec2 v)
{
    return std::sqrt(v.x * v.x + v.y * v.y);
}

inline Vec2 Normalize(Vec2 v)
{
    const float length = Length(v);
    if (length <= 0.0001f)
    {
        return Vec2{};
    }
    return Vec2{v.x / length, v.y / length};
}

inline bool Within(Vec2 a, Vec2 b, float range)
{
    return Length(a - b) <= range;
}

// 몬스터 능력치(보통은 기획 데이터에서 읽는다)
struct MonsterStats
{
    float viewRange = 150.0f;   // 시야
    float attackRange = 40.0f;  // 공격 거리(대상 반지름 제외)
    float leashRange = 260.0f;  // 목줄 기준점에서 이보다 멀어지면 돌아간다
    float chaseGap = 8.0f;      // 공격 거리보다 이만큼 안쪽까지 다가간다
    float walkSpeed = 60.0f;    // 초당 픽셀
    float runSpeed = 150.0f;    // 초당 픽셀
    float radius = 16.0f;       // 몸 반지름
    float wanderRange = 90.0f;  // 배회 반경(집 기준)
    int idleMinMs = 1500;       // 대기 시간 범위
    int idleMaxMs = 3000;
    int spawnTimeMs = 1000;       // 스폰 연출 동안 Disabled
    int wakeTimeMs = 1500;        // 깨어나는 연출 시간
    int fleeTimeMs = 3000;        // 도주 시간
    int stunTimeMs = 5000;        // 기절 시간
    int corpseTimeMs = 2000;      // 죽은 뒤 제자리에 남아 깜박이는 시간
    int respawnTimeMs = 5000;     // 죽은 뒤 다시 스폰할 때까지(시체가 사라진 뒤에도 기다림)
    int attackCooldownMs = 1200;  // 공격 간격
    int attackWindupMs = 500;     // 공격 동작 시간(이 동안 상태를 바꾸지 않는다)
    int maxHp = 1000;
    float recoverRatio = 0.25f;  // Recover 상태에서 더하는 체력(최대 체력 대비, 최대치를 넘지 않음)
    bool startsAsleep = false;   // 스폰 연출 뒤 Sleep 으로 시작
};

struct Player
{
    Vec2 pos;
    float radius = 10.0f;
    float speed = 120.0f;  // 몬스터 달리기(150)보다 느려서 목줄 끝까지 쫓긴다
    Vec2 moveDest;
    bool moving = false;
    bool inSafeZone = false;
};

// 몬스터별 AI 데이터. 상태 객체는 모든 몬스터가 같이 쓰므로, 몬스터마다 다른 값은 모두 여기 둔다.
struct AiData
{
    StateId state = StateId::Idle;
    StateId prevState = StateId::Idle;
    DisableReason disableReason = DisableReason::None;
    int64_t stateSinceMs = 0;
    int64_t lastThinkMs = -kThinkIntervalMs;
    int idleWaitMs = 0;
    Vec2 leashAnchor;        // 목줄 기준점이자 복귀 위치
    Vec2 lastSeenTargetPos;  // 추격 경로를 마지막으로 잡을 때 본 대상 위치
    int64_t cutsceneEndMs = 0;
    int64_t stunEndMs = 0;
    bool corpseGone = false;  // 죽은 뒤 맵에서 사라졌는지
};

// 결과를 늘 같게 만들기 위한 작은 난수(xorshift32)
class Random
{
public:
    explicit Random(uint32_t seed) : state_(seed != 0 ? seed : 1u) {}

    uint32_t Next()
    {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }

    // [minValue, maxValue]
    int Range(int minValue, int maxValue)
    {
        const auto span = static_cast<uint32_t>(maxValue - minValue + 1);
        return minValue + static_cast<int>(Next() % span);
    }

private:
    uint32_t state_;
};

struct Monster
{
    int id = 0;  // 로그·화면에서 #id 로 보인다
    MonsterStats stats;
    AiData ai;
    Vec2 pos;
    Vec2 home;  // 스폰 위치, 배회 중심
    Vec2 moveDest;
    bool moving = false;
    bool walking = false;
    int hp = 0;
    bool hasTarget = false;  // 대상은 플레이어 하나뿐
    bool engaged = false;    // 전투 중(대기 상태를 떠날 때 목줄 기준점을 옮기지 않는다)
    int64_t attackStartMs = -1000000;
    int attackCount = 0;
    // 몬스터마다 따로 둔다. 다른 몬스터가 늘거나 줄어도 이 몬스터의 대기·배회는 그대로다.
    Random random{1u};

    bool IsAlive() const
    {
        return hp > 0;
    }
};

// 몬스터 여러 마리와 플레이어 한 명이 있는 2D 월드
struct World
{
    static constexpr float kWidth = 640.0f;
    static constexpr float kHeight = 480.0f;

    RuleTable rules = RuleTable::CreateDefault();
    std::vector<Monster> monsters;
    Player player;
    int64_t nowMs = 0;
    bool autoThink = true;  // 끄면 상태가 버튼으로만 바뀐다
    int nextMonsterId = 1;
    std::function<void(const std::string&)> log;

    // 몬스터를 만들어 목록 끝에 넣는다(스폰은 부르는 쪽에서). 돌려준 참조는 다음 추가 전까지만 쓴다.
    Monster& AddMonster(Vec2 home)
    {
        Monster monster;
        monster.id = nextMonsterId++;
        monster.home = home;
        monster.pos = home;
        monster.random = Random(12345u + static_cast<uint32_t>(monster.id - 1) * 7919u);
        monsters.push_back(monster);
        return monsters.back();
    }

    Monster* FindMonster(int id)
    {
        for (Monster& monster : monsters)
        {
            if (monster.id == id)
            {
                return &monster;
            }
        }
        return nullptr;
    }

    void EraseMonster(int id)
    {
        std::erase_if(monsters, [id](const Monster& monster) { return monster.id == id; });
    }

    void Log(const std::string& text) const
    {
        Write(text);
    }

    void Log(const Monster& monster, const std::string& text) const
    {
        Write("#" + std::to_string(monster.id) + " " + text);
    }

private:
    void Write(const std::string& text) const
    {
        if (!log)
        {
            return;
        }
        char prefix[32];
        std::snprintf(prefix, sizeof(prefix), "[%7lld] ", static_cast<long long>(nowMs));
        log(prefix + text);
    }
};

}  // namespace fsm
