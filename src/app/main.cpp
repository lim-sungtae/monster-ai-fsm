// 몬스터 AI 상태 기계 데모 화면(Win32 + GDI).
// 왼쪽 위: 월드(몬스터 여러 마리·플레이어·범위), 오른쪽: 상태 버튼·조작, 왼쪽 아래: 전이 로그.
// 몬스터를 클릭하면 선택, 빈 곳을 좌클릭하면 플레이어가 걸어가고 우클릭하면 순간이동한다.

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <windowsx.h>

#include <algorithm>
#include <string>

#include "fsm/Ai.h"

namespace
{

using namespace fsm;

constexpr int kCanvasX = 10;
constexpr int kCanvasY = 10;
constexpr int kCanvasW = static_cast<int>(World::kWidth);
constexpr int kCanvasH = static_cast<int>(World::kHeight);
constexpr int kClientW = 1180;
constexpr int kClientH = 800;
constexpr UINT_PTR kTimerId = 1;
constexpr UINT kTickMs = 30;
constexpr int kMaxLogLines = 1000;
constexpr int kInitialMonsters = 4;

// 몬스터를 둘 수 있는 자리(최대 마릿수 = 자리 수)
constexpr Vec2 kSpawnSlots[] = {
    {170.0f, 140.0f},
    {470.0f, 130.0f},
    {180.0f, 360.0f},
    {470.0f, 350.0f},
    {320.0f, 240.0f},
    {80.0f, 250.0f},
    {570.0f, 240.0f},
    {320.0f, 430.0f},
};

enum ControlId : int
{
    kStateButtonBase = 1000,  // + StateId 값
    kDamageButton = 2000,
    kForgetTargetButton,
    kSpawnButton,
    kAddMonsterButton,
    kRemoveMonsterButton,
    kNextMonsterButton,
    kAutoThinkCheck,
    kSafeZoneCheck,
    kStartsAsleepCheck,
    kApplyAllCheck,
    kLogList,
    kStatusText,
};

struct StateButton
{
    StateId state;
    const wchar_t* label;
};

const StateButton kStateButtons[] = {
    {StateId::Idle, L"Idle 대기"},
    {StateId::Patrol, L"Patrol 배회"},
    {StateId::Chase, L"Chase 추격"},
    {StateId::Attack, L"Attack 공격"},
    {StateId::Flee, L"Flee 도주"},
    {StateId::Return, L"Return 복귀"},
    {StateId::Disabled, L"Disabled (기절 5초)"},
    {StateId::Cutscene, L"Cutscene (연출 2초)"},
    {StateId::Sleep, L"Sleep 잠"},
    {StateId::Wake, L"Wake 깨어남"},
    {StateId::Recover, L"Recover 회복"},
    {StateId::Dead, L"Dead 사망"},
};

struct App
{
    HWND window = nullptr;
    HWND logList = nullptr;
    HWND statusText = nullptr;
    HFONT font = nullptr;
    HFONT smallFont = nullptr;
    World world;
    int selectedId = 0;
    ULONGLONG lastTick = 0;
    std::wstring lastStatus;
    int64_t lastStatusMs = -1000;
};

App g_app;

std::wstring ToWide(std::string_view text)
{
    if (text.empty())
    {
        return {};
    }
    const int size =
        MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring wide(static_cast<size_t>(size), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), size);
    return wide;
}

COLORREF StateColor(StateId state)
{
    switch (state)
    {
    case StateId::Idle:
        return RGB(150, 150, 150);
    case StateId::Patrol:
        return RGB(80, 170, 90);
    case StateId::Chase:
        return RGB(240, 150, 40);
    case StateId::Attack:
        return RGB(220, 50, 50);
    case StateId::Flee:
        return RGB(150, 80, 200);
    case StateId::Return:
        return RGB(60, 120, 220);
    case StateId::Dead:
        return RGB(40, 40, 40);
    case StateId::Disabled:
        return RGB(220, 200, 40);
    case StateId::Cutscene:
        return RGB(40, 180, 180);
    case StateId::Sleep:
        return RGB(70, 70, 140);
    case StateId::Wake:
        return RGB(230, 120, 180);
    case StateId::Recover:
        return RGB(140, 210, 60);
    default:
        return RGB(255, 255, 255);
    }
}

void AppendLog(const std::string& line)
{
    if (g_app.logList == nullptr)
    {
        return;
    }
    const std::wstring wide = ToWide(line);
    SendMessageW(g_app.logList, LB_ADDSTRING, 0, reinterpret_cast<LPARAM>(wide.c_str()));
    LRESULT count = SendMessageW(g_app.logList, LB_GETCOUNT, 0, 0);
    while (count > kMaxLogLines)
    {
        SendMessageW(g_app.logList, LB_DELETESTRING, 0, 0);
        --count;
    }
    // 마지막 줄이 목록 맨 아래에 오도록 맨 위 줄을 정한다.
    RECT client{};
    GetClientRect(g_app.logList, &client);
    const LRESULT itemHeight =
        std::max<LRESULT>(1, SendMessageW(g_app.logList, LB_GETITEMHEIGHT, 0, 0));
    const LRESULT visible = std::max<LRESULT>(1, (client.bottom - client.top) / itemHeight);
    SendMessageW(g_app.logList,
                 LB_SETTOPINDEX,
                 static_cast<WPARAM>(std::max<LRESULT>(0, count - visible)),
                 0);
}

HWND CreateControl(const wchar_t* className,
                   const wchar_t* text,
                   DWORD style,
                   int id,
                   int x,
                   int y,
                   int width,
                   int height,
                   HFONT font)
{
    HWND control = CreateWindowExW(0,
                                   className,
                                   text,
                                   WS_CHILD | WS_VISIBLE | style,
                                   x,
                                   y,
                                   width,
                                   height,
                                   g_app.window,
                                   reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
                                   GetModuleHandleW(nullptr),
                                   nullptr);
    SendMessageW(control, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    return control;
}

bool IsChecked(int id)
{
    return SendMessageW(GetDlgItem(g_app.window, id), BM_GETCHECK, 0, 0) == BST_CHECKED;
}

void SetChecked(int id, bool value)
{
    SendMessageW(GetDlgItem(g_app.window, id), BM_SETCHECK, value ? BST_CHECKED : BST_UNCHECKED, 0);
}

Monster* Selected()
{
    return g_app.world.FindMonster(g_app.selectedId);
}

void Select(int id)
{
    g_app.selectedId = id;
    if (const Monster* monster = Selected())
    {
        SetChecked(kStartsAsleepCheck, monster->stats.startsAsleep);
    }
}

// 버튼 조작 대상: "모든 몬스터에 적용"이면 전부, 아니면 선택한 한 마리
template <typename Func>
void ForEachTarget(Func func)
{
    if (IsChecked(kApplyAllCheck))
    {
        for (Monster& monster : g_app.world.monsters)
        {
            func(monster);
        }
        return;
    }
    if (Monster* monster = Selected())
    {
        func(*monster);
    }
}

void AddMonster()
{
    World& world = g_app.world;
    for (const Vec2& slot : kSpawnSlots)
    {
        const bool used =
            std::any_of(world.monsters.begin(),
                        world.monsters.end(),
                        [&slot](const Monster& monster)
                        { return monster.home.x == slot.x && monster.home.y == slot.y; });
        if (used)
        {
            continue;
        }
        const int id = world.AddMonster(slot).id;
        ai::Spawn(world, *world.FindMonster(id));
        Select(id);
        return;
    }
    world.Log("몬스터 추가 안 됨: 자리가 다 찼음(최대 " + std::to_string(std::size(kSpawnSlots)) +
              "마리)");
}

void RemoveSelectedMonster()
{
    World& world = g_app.world;
    if (Selected() == nullptr)
    {
        return;
    }

    ai::RemoveMonster(world, g_app.selectedId);
    Select(world.monsters.empty() ? 0 : world.monsters.front().id);
}

void SelectNextMonster()
{
    const World& world = g_app.world;
    if (world.monsters.empty())
    {
        return;
    }
    auto it = std::find_if(world.monsters.begin(),
                           world.monsters.end(),
                           [](const Monster& monster) { return monster.id == g_app.selectedId; });
    if (it == world.monsters.end() || ++it == world.monsters.end())
    {
        it = world.monsters.begin();
    }
    Select(it->id);
}

void CreateControls()
{
    const int panelX = kCanvasX + kCanvasW + 20;
    constexpr int kButtonW = 160;
    constexpr int kButtonH = 32;
    constexpr int kGap = 6;

    CreateControl(L"STATIC",
                  L"상태 강제 전환 (ChangeState) — 선택한 몬스터",
                  0,
                  -1,
                  panelX,
                  12,
                  490,
                  20,
                  g_app.font);
    for (size_t i = 0; i < std::size(kStateButtons); ++i)
    {
        const int column = static_cast<int>(i % 3);
        const int row = static_cast<int>(i / 3);
        CreateControl(L"BUTTON",
                      kStateButtons[i].label,
                      WS_TABSTOP | BS_PUSHBUTTON,
                      kStateButtonBase + static_cast<int>(kStateButtons[i].state),
                      panelX + column * (kButtonW + kGap),
                      36 + row * (kButtonH + kGap),
                      kButtonW,
                      kButtonH,
                      g_app.font);
    }

    CreateControl(L"STATIC", L"조작", 0, -1, panelX, 196, 480, 20, g_app.font);
    const struct
    {
        const wchar_t* label;
        int id;
        int column;
        int y;
    } buttons[] = {
        {L"피해 주기 (-200)", kDamageButton, 0, 220},
        {L"대상 잊기", kForgetTargetButton, 1, 220},
        {L"다시 스폰", kSpawnButton, 2, 220},
        {L"몬스터 추가", kAddMonsterButton, 0, 258},
        {L"선택 몬스터 제거", kRemoveMonsterButton, 1, 258},
        {L"다음 몬스터 선택", kNextMonsterButton, 2, 258},
    };
    for (const auto& button : buttons)
    {
        CreateControl(L"BUTTON",
                      button.label,
                      WS_TABSTOP | BS_PUSHBUTTON,
                      button.id,
                      panelX + button.column * (kButtonW + kGap),
                      button.y,
                      kButtonW,
                      kButtonH,
                      g_app.font);
    }

    const struct
    {
        const wchar_t* label;
        int id;
        int y;
    } checks[] = {
        {L"AI 자동 생각 (끄면 버튼으로만 바뀜)", kAutoThinkCheck, 300},
        {L"플레이어가 안전지대에 있음", kSafeZoneCheck, 326},
        {L"잠자는 몬스터 (스폰 뒤 Sleep)", kStartsAsleepCheck, 352},
        {L"버튼을 모든 몬스터에 적용", kApplyAllCheck, 378},
    };
    for (const auto& check : checks)
    {
        CreateControl(L"BUTTON",
                      check.label,
                      WS_TABSTOP | BS_AUTOCHECKBOX,
                      check.id,
                      panelX,
                      check.y,
                      490,
                      24,
                      g_app.font);
    }
    SetChecked(kAutoThinkCheck, true);

    g_app.statusText = CreateControl(
        L"STATIC", L"", SS_LEFT, kStatusText, panelX, 414, 490, kClientH - 424, g_app.font);

    g_app.logList = CreateControl(L"LISTBOX",
                                  L"",
                                  WS_BORDER | WS_VSCROLL | LBS_NOINTEGRALHEIGHT | LBS_NOSEL,
                                  kLogList,
                                  kCanvasX,
                                  kCanvasY + kCanvasH + 10,
                                  kCanvasW,
                                  kClientH - (kCanvasY + kCanvasH + 20),
                                  g_app.smallFont);
}

// 죽은 몬스터: 다시 스폰까지 남은 시간
std::wstring RespawnText(const World& world, const Monster& monster)
{
    if (monster.ai.state != StateId::Dead)
    {
        return L"";
    }
    const int64_t left = monster.stats.respawnTimeMs - (world.nowMs - monster.ai.stateSinceMs);
    const int64_t tenths = std::max<int64_t>(0, left) / 100;
    return L"   스폰까지 " + std::to_wstring(tenths / 10) + L"." + std::to_wstring(tenths % 10) +
           L"초";
}

void UpdateStatus()
{
    const World& world = g_app.world;
    const Player& player = world.player;
    std::wstring text;

    if (const Monster* monster = g_app.world.FindMonster(g_app.selectedId))
    {
        text +=
            L"선택: #" + std::to_wstring(monster->id) + L"  " + ToWide(ToString(monster->ai.state));
        text += L"   (이전: " + ToWide(ToString(monster->ai.prevState)) + L")\r\n";
        text += L"상태 경과: " + std::to_wstring(world.nowMs - monster->ai.stateSinceMs) +
                L" ms    공격 횟수: " + std::to_wstring(monster->attackCount) + L"\r\n";
        text += L"HP: " + std::to_wstring(monster->hp) + L" / " +
                std::to_wstring(monster->stats.maxHp) + L"    Disabled 이유: " +
                ToWide(ToString(monster->ai.disableReason)) + L"\r\n";
    }
    else
    {
        text += L"선택한 몬스터 없음 (몬스터를 클릭)\r\n\r\n\r\n";
    }
    text += L"플레이어: " + std::wstring(player.moving ? L"걷는 중" : L"멈춤") + L"\r\n\r\n";

    text += L"몬스터 " + std::to_wstring(world.monsters.size()) + L"마리\r\n";
    for (const Monster& monster : world.monsters)
    {
        text += (monster.id == g_app.selectedId ? L"▶ #" : L"   #") + std::to_wstring(monster.id) +
                L"  " + ToWide(ToString(monster.ai.state)) + L"   HP " +
                std::to_wstring(monster.hp) + L"   거리 " +
                std::to_wstring(static_cast<int>(Length(player.pos - monster.pos))) +
                (monster.hasTarget ? L"   대상" : L"") + RespawnText(world, monster) + L"\r\n";
    }
    text +=
        L"\r\n몬스터 클릭: 선택 · 빈 곳 좌클릭: 걷기\r\n우클릭: 순간이동 · WASD/방향키: 직접 이동";

    if (text != g_app.lastStatus)
    {
        g_app.lastStatus = text;
        SetWindowTextW(g_app.statusText, text.c_str());
    }
}

void DrawCircle(HDC dc, Vec2 center, float radius)
{
    Ellipse(dc,
            static_cast<int>(center.x - radius),
            static_cast<int>(center.y - radius),
            static_cast<int>(center.x + radius),
            static_cast<int>(center.y + radius));
}

void DrawOutline(HDC dc, Vec2 center, float radius, int penStyle, COLORREF color, int width = 1)
{
    HPEN pen = CreatePen(penStyle, width, color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
    DrawCircle(dc, center, radius);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void DrawLine(HDC dc, Vec2 from, Vec2 to, int penStyle, COLORREF color)
{
    HPEN pen = CreatePen(penStyle, 1, color);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    MoveToEx(dc, static_cast<int>(from.x), static_cast<int>(from.y), nullptr);
    LineTo(dc, static_cast<int>(to.x), static_cast<int>(to.y));
    SelectObject(dc, oldPen);
    DeleteObject(pen);
}

void DrawLabel(HDC dc, int x, int y, const std::wstring& text, COLORREF color)
{
    SetTextColor(dc, color);
    TextOutW(dc, x, y, text.c_str(), static_cast<int>(text.size()));
}

// 선택한 몬스터만 범위를 자세히 그린다(여러 마리 범위가 겹치면 알아보기 어려움).
void DrawSelectedRanges(HDC dc, const Monster& monster, const Player& player)
{
    DrawOutline(dc, monster.home, monster.stats.wanderRange, PS_DOT, RGB(170, 170, 170));
    DrawLabel(dc,
              static_cast<int>(monster.home.x) - 6,
              static_cast<int>(monster.home.y) - 8,
              L"+",
              RGB(150, 150, 150));

    DrawOutline(dc, monster.ai.leashAnchor, monster.stats.leashRange, PS_DASH, RGB(230, 140, 40));
    DrawLabel(
        dc,
        std::max(4, static_cast<int>(monster.ai.leashAnchor.x - monster.stats.leashRange) + 4),
        static_cast<int>(monster.ai.leashAnchor.y) - 8,
        L"목줄 범위",
        RGB(230, 140, 40));

    DrawOutline(dc, monster.pos, monster.stats.viewRange, PS_SOLID, RGB(120, 160, 230));
    DrawOutline(
        dc, monster.pos, monster.stats.attackRange + player.radius, PS_SOLID, RGB(230, 120, 120));
}

void DrawMonster(HDC dc, const World& world, const Monster& monster, bool selected)
{
    if (!selected)
    {
        // 다른 몬스터는 시야만 옅게
        DrawOutline(dc, monster.pos, monster.stats.viewRange, PS_DOT, RGB(200, 215, 240));
    }

    if (monster.moving)
    {
        DrawLine(dc, monster.pos, monster.moveDest, PS_DOT, RGB(90, 90, 90));
    }

    if (ai::IsAttacking(world, monster) && monster.ai.state == StateId::Attack)
    {
        DrawOutline(dc, monster.pos, monster.stats.radius + 7.0f, PS_SOLID, RGB(240, 40, 40), 3);
    }

    HPEN pen = CreatePen(
        PS_SOLID, monster.hasTarget ? 3 : 1, monster.hasTarget ? RGB(200, 0, 0) : RGB(30, 30, 30));
    // 죽은 직후에는 사라지기 전까지 0.2초마다 어둡게·밝게 깜박인다.
    COLORREF body = StateColor(monster.ai.state);
    if (monster.ai.state == StateId::Dead && (world.nowMs - monster.ai.stateSinceMs) / 200 % 2 == 1)
    {
        body = RGB(225, 225, 225);
    }
    HBRUSH brush = CreateSolidBrush(body);
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    DrawCircle(dc, monster.pos, monster.stats.radius);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);

    if (selected)
    {
        // 선택 표시: 점선 사각형
        const int r = static_cast<int>(monster.stats.radius) + 5;
        HPEN selectPen = CreatePen(PS_DOT, 1, RGB(0, 0, 0));
        HGDIOBJ oldSelectPen = SelectObject(dc, selectPen);
        HGDIOBJ oldSelectBrush = SelectObject(dc, GetStockObject(NULL_BRUSH));
        Rectangle(dc,
                  static_cast<int>(monster.pos.x) - r,
                  static_cast<int>(monster.pos.y) - r,
                  static_cast<int>(monster.pos.x) + r,
                  static_cast<int>(monster.pos.y) + r);
        SelectObject(dc, oldSelectBrush);
        SelectObject(dc, oldSelectPen);
        DeleteObject(selectPen);
    }

    const std::wstring name =
        L"#" + std::to_wstring(monster.id) + L" " + ToWide(ToString(monster.ai.state));
    SIZE size{};
    GetTextExtentPoint32W(dc, name.c_str(), static_cast<int>(name.size()), &size);
    DrawLabel(dc,
              static_cast<int>(monster.pos.x) - size.cx / 2,
              static_cast<int>(monster.pos.y - monster.stats.radius) - size.cy - 2,
              name,
              RGB(20, 20, 20));

    // HP 막대
    const int barW = 44;
    const int barX = static_cast<int>(monster.pos.x) - barW / 2;
    const int barY = static_cast<int>(monster.pos.y + monster.stats.radius) + 4;
    RECT back{barX, barY, barX + barW, barY + 5};
    HBRUSH backBrush = CreateSolidBrush(RGB(210, 210, 210));
    FillRect(dc, &back, backBrush);
    DeleteObject(backBrush);
    const int fill = barW * std::max(0, monster.hp) / monster.stats.maxHp;
    RECT front{barX, barY, barX + fill, barY + 5};
    HBRUSH frontBrush = CreateSolidBrush(RGB(60, 180, 75));
    FillRect(dc, &front, frontBrush);
    DeleteObject(frontBrush);
}

void DrawPlayer(HDC dc, const Player& player)
{
    if (player.moving)
    {
        const COLORREF color = RGB(70, 110, 220);
        const Vec2 dest = player.moveDest;
        DrawLine(dc, player.pos, dest, PS_DOT, color);
        DrawLine(dc, dest + Vec2{-5.0f, -5.0f}, dest + Vec2{6.0f, 6.0f}, PS_SOLID, color);
        DrawLine(dc, dest + Vec2{5.0f, -5.0f}, dest + Vec2{-6.0f, 6.0f}, PS_SOLID, color);
    }

    const COLORREF edge = player.inSafeZone ? RGB(40, 170, 80) : RGB(30, 60, 160);
    HPEN pen = CreatePen(PS_SOLID, player.inSafeZone ? 3 : 1, edge);
    HBRUSH brush = CreateSolidBrush(RGB(70, 110, 220));
    HGDIOBJ oldPen = SelectObject(dc, pen);
    HGDIOBJ oldBrush = SelectObject(dc, brush);
    const int r = static_cast<int>(player.radius);
    Rectangle(dc,
              static_cast<int>(player.pos.x) - r,
              static_cast<int>(player.pos.y) - r,
              static_cast<int>(player.pos.x) + r,
              static_cast<int>(player.pos.y) + r);
    SelectObject(dc, oldBrush);
    SelectObject(dc, oldPen);
    DeleteObject(brush);
    DeleteObject(pen);
    DrawLabel(dc,
              static_cast<int>(player.pos.x) - 18,
              static_cast<int>(player.pos.y) + r + 2,
              player.inSafeZone ? L"플레이어(안전)" : L"플레이어",
              edge);
}

void DrawWorld(HDC dc)
{
    const World& world = g_app.world;

    RECT all{0, 0, kCanvasW, kCanvasH};
    HBRUSH background = CreateSolidBrush(RGB(246, 248, 251));
    FillRect(dc, &all, background);
    DeleteObject(background);
    SetBkMode(dc, TRANSPARENT);
    HGDIOBJ oldFont = SelectObject(dc, g_app.smallFont);

    const Monster* selected = g_app.world.FindMonster(g_app.selectedId);
    if (selected != nullptr && ai::IsVisible(*selected))
    {
        DrawSelectedRanges(dc, *selected, world.player);
    }
    for (const Monster& monster : world.monsters)
    {
        // 죽어서 사라진 몬스터는 그리지 않는다.
        if (ai::IsVisible(monster))
        {
            DrawMonster(dc, world, monster, &monster == selected);
        }
    }
    DrawPlayer(dc, world.player);

    DrawLabel(dc,
              6,
              4,
              L"t = " + std::to_wstring(world.nowMs) + L" ms" +
                  (world.autoThink ? L"" : L"   (AI 자동 생각 꺼짐)"),
              RGB(80, 80, 80));

    SelectObject(dc, oldFont);
}

void PaintCanvas(HDC target)
{
    HDC memory = CreateCompatibleDC(target);
    HBITMAP bitmap = CreateCompatibleBitmap(target, kCanvasW, kCanvasH);
    HGDIOBJ oldBitmap = SelectObject(memory, bitmap);
    DrawWorld(memory);
    BitBlt(target, kCanvasX, kCanvasY, kCanvasW, kCanvasH, memory, 0, 0, SRCCOPY);
    SelectObject(memory, oldBitmap);
    DeleteObject(bitmap);
    DeleteDC(memory);
}

void InvalidateCanvas()
{
    RECT rect{kCanvasX, kCanvasY, kCanvasX + kCanvasW, kCanvasY + kCanvasH};
    InvalidateRect(g_app.window, &rect, FALSE);
}

void OnTimer()
{
    const ULONGLONG now = GetTickCount64();
    const int dtMs = static_cast<int>(std::min<ULONGLONG>(now - g_app.lastTick, 100));
    g_app.lastTick = now;
    g_app.world.nowMs += dtMs;

    // 창이 앞에 있을 때만 WASD·방향키로 플레이어를 움직인다.
    if (GetForegroundWindow() == g_app.window)
    {
        const auto down = [](int key) { return (GetAsyncKeyState(key) & 0x8000) != 0; };
        Vec2 dir;
        dir.x -= (down('A') || down(VK_LEFT)) ? 1.0f : 0.0f;
        dir.x += (down('D') || down(VK_RIGHT)) ? 1.0f : 0.0f;
        dir.y -= (down('W') || down(VK_UP)) ? 1.0f : 0.0f;
        dir.y += (down('S') || down(VK_DOWN)) ? 1.0f : 0.0f;
        ai::NudgePlayer(g_app.world, dir, dtMs);
    }

    ai::Tick(g_app.world, dtMs);
    // 상태 글은 200ms 마다만 고친다(매 틱 다시 쓰면 글자가 깜빡인다).
    if (g_app.world.nowMs - g_app.lastStatusMs >= 200)
    {
        g_app.lastStatusMs = g_app.world.nowMs;
        UpdateStatus();
    }
    InvalidateCanvas();
}

void OnCommand(int id)
{
    World& world = g_app.world;

    if (id >= kStateButtonBase && id < kStateButtonBase + static_cast<int>(StateId::Count))
    {
        const auto state = static_cast<StateId>(id - kStateButtonBase);
        ForEachTarget([&world, state](Monster& monster) { ai::ForceState(world, monster, state); });
        return;
    }

    switch (id)
    {
    case kDamageButton:
        ForEachTarget([&world](Monster& monster) { ai::Damage(world, monster, 200); });
        break;
    case kForgetTargetButton:
        ForEachTarget(
            [&world](Monster& monster)
            {
                ai::ForgetTarget(world, monster);
                world.Log(monster, "대상 잊음");
            });
        break;
    case kSpawnButton:
        ForEachTarget([&world](Monster& monster) { ai::Spawn(world, monster); });
        break;
    case kAddMonsterButton:
        AddMonster();
        break;
    case kRemoveMonsterButton:
        RemoveSelectedMonster();
        break;
    case kNextMonsterButton:
        SelectNextMonster();
        break;
    case kAutoThinkCheck:
        world.autoThink = IsChecked(kAutoThinkCheck);
        world.Log(world.autoThink ? "AI 자동 생각 켬" : "AI 자동 생각 끔");
        break;
    case kSafeZoneCheck:
        ai::SetSafeZone(world, IsChecked(kSafeZoneCheck));
        break;
    case kStartsAsleepCheck:
    {
        const bool sleepType = IsChecked(kStartsAsleepCheck);
        ForEachTarget(
            [&world, sleepType](Monster& monster)
            {
                monster.stats.startsAsleep = sleepType;
                world.Log(monster,
                          sleepType ? "startsAsleep 켬(다음 스폰부터)" : "startsAsleep 끔");
            });
        break;
    }
    default:
        break;
    }
}

// 캔버스 좌표에서 가장 가까운 몬스터(몸통 + 여유 6픽셀 안)
const Monster* HitMonster(Vec2 pos)
{
    const Monster* hit = nullptr;
    float best = 0.0f;
    for (const Monster& monster : g_app.world.monsters)
    {
        if (!ai::IsVisible(monster))
        {
            continue;
        }
        const float distance = Length(monster.pos - pos);
        if (distance <= monster.stats.radius + 6.0f && (hit == nullptr || distance < best))
        {
            hit = &monster;
            best = distance;
        }
    }
    return hit;
}

void OnCanvasClick(Vec2 pos, bool left)
{
    if (const Monster* monster = HitMonster(pos))
    {
        Select(monster->id);
        return;
    }
    if (left)
    {
        ai::WalkPlayerTo(g_app.world, pos);
    }
    else
    {
        ai::TeleportPlayer(g_app.world, pos);
    }
}

LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_CREATE:
    {
        g_app.window = window;
        CreateControls();
        World& world = g_app.world;
        world.log = AppendLog;
        world.player.pos = Vec2{620.0f, 30.0f};
        for (int i = 0; i < kInitialMonsters; ++i)
        {
            const int id = world.AddMonster(kSpawnSlots[i]).id;
            ai::Spawn(world, *world.FindMonster(id));
        }
        Select(world.monsters.front().id);
        g_app.lastTick = GetTickCount64();
        SetTimer(window, kTimerId, kTickMs, nullptr);
        return 0;
    }
    case WM_TIMER:
        if (wParam == kTimerId)
        {
            OnTimer();
        }
        return 0;
    case WM_COMMAND:
        if (HIWORD(wParam) == BN_CLICKED)
        {
            OnCommand(LOWORD(wParam));
        }
        return 0;
    case WM_LBUTTONDOWN:
    case WM_RBUTTONDOWN:
    {
        // 키 입력이 버튼이 아니라 창으로 오도록 포커스를 가져온다.
        SetFocus(window);
        const int x = GET_X_LPARAM(lParam) - kCanvasX;
        const int y = GET_Y_LPARAM(lParam) - kCanvasY;
        if (x >= 0 && y >= 0 && x < kCanvasW && y < kCanvasH)
        {
            OnCanvasClick(Vec2{static_cast<float>(x), static_cast<float>(y)},
                          message == WM_LBUTTONDOWN);
        }
        return 0;
    }
    case WM_PAINT:
    {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(window, &paint);
        PaintCanvas(dc);
        EndPaint(window, &paint);
        return 0;
    }
    case WM_DESTROY:
        KillTimer(window, kTimerId);
        g_app.world.log = nullptr;
        PostQuitMessage(0);
        return 0;
    default:
        return DefWindowProcW(window, message, wParam, lParam);
    }
}

HFONT CreateUiFont(int height)
{
    return CreateFontW(height,
                       0,
                       0,
                       0,
                       FW_NORMAL,
                       FALSE,
                       FALSE,
                       FALSE,
                       DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS,
                       CLIP_DEFAULT_PRECIS,
                       CLEARTYPE_QUALITY,
                       DEFAULT_PITCH,
                       L"Malgun Gothic");
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int showCommand)
{
    g_app.font = CreateUiFont(-15);
    g_app.smallFont = CreateUiFont(-13);

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
    windowClass.lpszClassName = L"MonsterAiDemoWindow";
    RegisterClassExW(&windowClass);

    RECT rect{0, 0, kClientW, kClientH};
    const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
    AdjustWindowRect(&rect, style, FALSE);

    HWND window = CreateWindowExW(0,
                                  windowClass.lpszClassName,
                                  L"Monster AI FSM Demo",
                                  style,
                                  CW_USEDEFAULT,
                                  CW_USEDEFAULT,
                                  rect.right - rect.left,
                                  rect.bottom - rect.top,
                                  nullptr,
                                  nullptr,
                                  instance,
                                  nullptr);
    if (window == nullptr)
    {
        return 1;
    }
    ShowWindow(window, showCommand);
    UpdateWindow(window);

    MSG message{};
    while (GetMessageW(&message, nullptr, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }

    DeleteObject(g_app.font);
    DeleteObject(g_app.smallFont);
    return static_cast<int>(message.wParam);
}
