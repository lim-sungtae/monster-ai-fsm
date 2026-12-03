#pragma once

#include <array>
#include <string>
#include <string_view>
#include <vector>

#include "Types.h"

namespace fsm
{

// 규칙 한 줄: 지금 상태에서 condition 이 참이면 next 로 바꾼다.
struct Rule
{
    Condition condition = Condition::NoTarget;
    StateId next = StateId::Idle;
};

// 상태 전이 규칙을 코드 밖 데이터로 둔다. 같은 상태의 규칙은 적힌 순서대로 검사하고,
// 처음 참이 되어 실제로 바뀐 규칙에서 멈춘다(위에 적은 규칙이 우선).
//
// 글자 형식(한 줄에 규칙 하나, '#' 뒤는 주석):
//   chase   in_attack_range   attack
class RuleTable
{
public:
    // 글자를 읽어 규칙을 더한다. 틀린 줄이 있으면 false 와 함께 "몇째 줄: 이유" 를 돌려준다.
    bool Load(std::string_view text, std::string& error);

    void Add(StateId from, Condition condition, StateId next);

    const std::vector<Rule>& For(StateId state) const;

    // 예제에 쓰는 기본 규칙
    static std::string_view DefaultText();
    static RuleTable CreateDefault();

private:
    std::array<std::vector<Rule>, static_cast<size_t>(StateId::Count)> rules_;
};

}  // namespace fsm
