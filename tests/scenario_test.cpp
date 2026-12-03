// 화면 없이 정해진 시나리오를 50ms 단위로 돌리면서, 시각마다 몬스터 상태를 확인한다.
// 난수(몬스터별 xorshift)와 시간이 고정이라 실행할 때마다 같은 결과가 나온다.
//
//   scenario_test [--log <전이 로그 파일>]
//   종료 코드 0 = 모든 확인 통과

#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "fsm/Ai.h"

namespace
{

using namespace fsm;

constexpr int kStepMs = 50;
constexpr int64_t kEndMs = 54000;

struct Expect
{
    int64_t atMs;
    int monsterId;
    StateId state;
    int hp;  // -1 이면 보지 않는다
};

// 몬스터 #1 은 버튼 조작을 받고, #2 는 멀리서 지내다 마지막에 플레이어가 다가간다.
const Expect kExpects[] = {
    {500, 1, StateId::Disabled, -1},    // 스폰 연출
    {1200, 1, StateId::Idle, -1},       // 연출 끝
    {8000, 1, StateId::Attack, -1},     // 6000 플레이어가 다가옴 → 추격 → 공격
    {11000, 1, StateId::Idle, 1000},    // 9000 멀리 순간이동 → 놓침 → 복귀(HP 채움) → 대기
    {12100, 1, StateId::Idle, -1},      // 대상 없이 Flee 버튼 → 거부
    {13000, 1, StateId::Flee, 900},     // 맞은 뒤 Flee 버튼
    {16000, 1, StateId::Idle, 1000},    // 도주 끝(15600) → HP 가득
    {18000, 1, StateId::Disabled, -1},  // 17000 기절(5초)
    {21900, 1, StateId::Disabled, -1},  // 기절 5초 동안 유지
    {22100, 1, StateId::Idle, -1},      // 기절 끝
    {23900, 1, StateId::Attack, -1},    // 23000 바로 옆으로 → 추격 → 공격
    {24050, 1, StateId::Return, -1},    // 24000 플레이어가 안전지대 → 복귀
    {27000, 1, StateId::Cutscene, -1},  // 26000 연출 2초
    {28500, 1, StateId::Idle, -1},      // 연출 끝
    {30000, 1, StateId::Sleep, -1},     // 29000 잠
    {31300, 1, StateId::Wake, -1},      // 31000 맞음 → 깨어남
    {33500, 1, StateId::Attack, -1},    // 깨어난 뒤 대기 → 시야 안 → 추격 → 공격
    {33650, 1, StateId::Chase, 650},    // 33600 피해 500(→400) 뒤 회복 25%(→650), 대상 유지 → 추격
    {33900, 1, StateId::Attack, 650},   // 다시 공격
    {34500, 1, StateId::Dead, 0},       // 34000 큰 피해
    {35050, 1, StateId::Dead, 0},       // 35000 Recover 버튼·기절·피해 → 모두 무시
    {38900, 1, StateId::Dead, 0},       // 사망 5초 전까지 Dead
    {39050, 1, StateId::Disabled, 1000},  // 39000 처음 자리에서 다시 스폰
    {43000, 1, StateId::Chase, -1},       // 41000 플레이어가 걸어서 멀어짐 → 공격하다 다시 쫓아감
    {45000, 1, StateId::Return, 1000},    // 목줄 끝 → 복귀. 44500 피해·버튼은 모두 무시
    {46500, 1, StateId::Idle, -1},        // 복귀 도착
    {47950, 2, StateId::Patrol, -1},      // #2 는 플레이어와 멀어서 대기·배회만
    {53500, 2, StateId::Attack, -1},      // 48000 플레이어가 #2 쪽으로 걸어감 → #2 공격
    {53500, 1, StateId::Attack, -1},      // #1 도 목줄 안이라 따라와 같이 공격
};

// #1 이 어디 있든 바로 옆(시야 안, 공격 거리 밖)
Vec2 NextToFirst(World& world)
{
    return world.FindMonster(1)->pos + Vec2{60.0f, 0.0f};
}

void Act(World& world, int64_t t)
{
    Monster& first = *world.FindMonster(1);
    switch (t)
    {
    case 0:
        ai::Spawn(world, first);
        ai::Spawn(world, *world.FindMonster(2));
        break;
    case 6000:
        ai::TeleportPlayer(world, Vec2{360.0f, 260.0f});
        break;
    case 9000:
        ai::TeleportPlayer(world, Vec2{630.0f, 470.0f});
        break;
    case 12000:
        ai::ForceState(world, first, StateId::Flee);
        break;
    case 12500:
        ai::TeleportPlayer(world, NextToFirst(world));
        ai::Damage(world, first, 100);
        ai::ForceState(world, first, StateId::Flee);
        break;
    case 17000:
        ai::ForceState(world, first, StateId::Disabled);
        break;
    case 23000:
        ai::TeleportPlayer(world, NextToFirst(world));
        break;
    case 24000:
        ai::SetSafeZone(world, true);
        break;
    case 26000:
        ai::SetSafeZone(world, false);
        ai::TeleportPlayer(world, Vec2{600.0f, 440.0f});
        ai::ForceState(world, first, StateId::Cutscene);
        break;
    case 29000:
        ai::ForceState(world, first, StateId::Sleep);
        break;
    case 31000:
        ai::TeleportPlayer(world, NextToFirst(world));
        ai::Damage(world, first, 100);
        break;
    case 33600:
        // 전투 중 회복: 체력을 더하고 하던 전투로 돌아간다.
        ai::Damage(world, first, 500);
        ai::ForceState(world, first, StateId::Recover);
        break;
    case 34000:
        ai::Damage(world, first, 2000);
        break;
    case 35000:
        // 죽은 동안에는 버튼·기절·피해가 모두 먹히지 않아야 한다.
        ai::ForceState(world, first, StateId::Recover);
        ai::ForceState(world, first, StateId::Disabled);
        ai::Damage(world, first, 100);
        break;
    case 41000:
        // 걸어서 멀어진다: #1 은 공격하며 따라붙다가 목줄 끝에서 돌아간다.
        ai::WalkPlayerTo(world, Vec2{630.0f, 470.0f});
        break;
    case 44500:
        // 복귀 중에는 피해도 상태 바꾸기도 먹히지 않아야 한다.
        ai::Damage(world, first, 300);
        ai::ForceState(world, first, StateId::Disabled);
        ai::ForceState(world, first, StateId::Dead);
        ai::ForceState(world, first, StateId::Idle);
        break;
    case 45500:
        // 걸어서 다시 다가온다.
        ai::WalkPlayerTo(world, Vec2{360.0f, 260.0f});
        break;
    case 48000:
        // #2 쪽으로 걸어간다.
        ai::WalkPlayerTo(world, Vec2{150.0f, 390.0f});
        break;
    default:
        break;
    }
}

}  // namespace

int main(int argc, char** argv)
{
    std::string logPath;
    for (int i = 1; i + 1 < argc; ++i)
    {
        if (std::string(argv[i]) == "--log")
        {
            logPath = argv[i + 1];
        }
    }

    std::vector<std::string> lines;
    World world;
    world.log = [&lines](const std::string& line) { lines.push_back(line); };
    world.AddMonster(Vec2{320.0f, 240.0f});  // #1
    world.AddMonster(Vec2{90.0f, 410.0f});   // #2
    world.player.pos = Vec2{600.0f, 440.0f};

    int failures = 0;
    const auto report = [&lines, &failures](bool ok, const std::string& text)
    {
        lines.push_back((ok ? "CHECK OK   " : "CHECK FAIL ") + text);
        if (!ok)
        {
            ++failures;
        }
    };

    for (int64_t t = 0; t <= kEndMs; t += kStepMs)
    {
        world.nowMs = t;
        Act(world, t);
        ai::Tick(world, kStepMs);

        for (const Expect& expect : kExpects)
        {
            if (expect.atMs != t)
            {
                continue;
            }
            const Monster& monster = *world.FindMonster(expect.monsterId);
            const bool ok =
                monster.ai.state == expect.state && (expect.hp < 0 || monster.hp == expect.hp);
            std::string text = "t=" + std::to_string(t) + " #" + std::to_string(expect.monsterId) +
                               " 기대=" + std::string(ToString(expect.state));
            if (expect.hp >= 0)
            {
                text += "/hp" + std::to_string(expect.hp);
            }
            text += " 실제=" + std::string(ToString(monster.ai.state)) + "/hp" +
                    std::to_string(monster.hp);
            report(ok, text);
        }

        // 죽은 뒤 2초까지는 제자리에 보이고, 그 뒤로는 사라진다. 다시 스폰하면 처음 자리에 보인다.
        const Monster& first = *world.FindMonster(1);
        if (t == 35500 || t == 36500 || t == 39050)
        {
            const bool expectVisible = t != 36500;
            const bool atHome = Length(first.pos - first.home) < 0.5f;
            const bool ok = ai::IsVisible(first) == expectVisible && (t != 39050 || atHome);
            report(ok,
                   "t=" + std::to_string(t) +
                       " #1 보임=" + (ai::IsVisible(first) ? "예" : "아니오") +
                       (t == 39050 ? (atHome ? " 처음 자리" : " 다른 자리") : ""));
        }
    }

    lines.push_back(failures == 0 ? "RESULT PASS" : "RESULT FAIL " + std::to_string(failures));

    if (!logPath.empty())
    {
        std::ofstream file(logPath, std::ios::binary);
        for (const std::string& line : lines)
        {
            file << line << '\n';
        }
    }
    for (const std::string& line : lines)
    {
        if (line.rfind("CHECK FAIL", 0) == 0 || line.rfind("RESULT", 0) == 0)
        {
            std::fwrite(line.data(), 1, line.size(), stdout);
            std::fputc('\n', stdout);
        }
    }
    return failures == 0 ? 0 : 1;
}
