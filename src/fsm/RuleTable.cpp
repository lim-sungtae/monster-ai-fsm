#include "RuleTable.h"

#include <stdexcept>

namespace fsm
{

namespace
{

// 공백(스페이스·탭)으로 나눈 낱말들
std::vector<std::string_view> SplitWords(std::string_view line)
{
    std::vector<std::string_view> words;
    size_t index = 0;
    while (index < line.size())
    {
        while (index < line.size() && (line[index] == ' ' || line[index] == '\t'))
        {
            ++index;
        }
        const size_t start = index;
        while (index < line.size() && line[index] != ' ' && line[index] != '\t')
        {
            ++index;
        }
        if (index > start)
        {
            words.push_back(line.substr(start, index - start));
        }
    }
    return words;
}

}  // namespace

bool RuleTable::Load(std::string_view text, std::string& error)
{
    int lineNumber = 0;
    size_t start = 0;
    while (start <= text.size())
    {
        size_t end = text.find('\n', start);
        if (end == std::string_view::npos)
        {
            end = text.size();
        }
        std::string_view line = text.substr(start, end - start);
        start = end + 1;
        ++lineNumber;

        const size_t comment = line.find('#');
        if (comment != std::string_view::npos)
        {
            line = line.substr(0, comment);
        }
        if (!line.empty() && line.back() == '\r')
        {
            line.remove_suffix(1);
        }

        const std::vector<std::string_view> words = SplitWords(line);
        if (words.empty())
        {
            continue;
        }
        if (words.size() != 3)
        {
            error = std::to_string(lineNumber) + "째 줄: '상태 조건 다음상태' 세 낱말이어야 함";
            return false;
        }

        StateId from = StateId::Idle;
        Condition condition = Condition::NoTarget;
        StateId next = StateId::Idle;
        if (!TryParse(words[0], from))
        {
            error =
                std::to_string(lineNumber) + "째 줄: 모르는 상태 '" + std::string(words[0]) + "'";
            return false;
        }
        if (!TryParse(words[1], condition))
        {
            error =
                std::to_string(lineNumber) + "째 줄: 모르는 조건 '" + std::string(words[1]) + "'";
            return false;
        }
        if (!TryParse(words[2], next))
        {
            error =
                std::to_string(lineNumber) + "째 줄: 모르는 상태 '" + std::string(words[2]) + "'";
            return false;
        }
        Add(from, condition, next);
    }
    return true;
}

void RuleTable::Add(StateId from, Condition condition, StateId next)
{
    rules_[static_cast<size_t>(from)].push_back(Rule{condition, next});
}

const std::vector<Rule>& RuleTable::For(StateId state) const
{
    static const std::vector<Rule> kEmpty;
    const auto index = static_cast<size_t>(state);
    if (index >= rules_.size())
    {
        return kEmpty;
    }
    return rules_[index];
}

std::string_view RuleTable::DefaultText()
{
    return R"(# 상태     조건                  다음 상태
idle       sees_player           chase
idle       has_target            chase
patrol     sees_player           chase
patrol     has_target            chase

# 목줄 검사를 먼저 둔다: 너무 멀리 나왔으면 공격 거리 안이어도 돌아간다.
chase      beyond_leash          return
chase      no_target             return
chase      lost_target           return
chase      in_attack_range       attack

attack     beyond_leash          return
attack     no_target             return
attack     out_of_attack_range   chase

sleep      has_target            wake
)";
}

RuleTable RuleTable::CreateDefault()
{
    RuleTable table;
    std::string error;
    if (!table.Load(DefaultText(), error))
    {
        throw std::runtime_error(error);
    }
    return table;
}

}  // namespace fsm
