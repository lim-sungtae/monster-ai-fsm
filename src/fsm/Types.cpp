#include "Types.h"

#include <array>

namespace fsm
{

namespace
{

constexpr std::array<std::string_view, static_cast<size_t>(StateId::Count)> kStateNames = {
    "idle",
    "patrol",
    "chase",
    "attack",
    "flee",
    "return",
    "disabled",
    "cutscene",
    "sleep",
    "wake",
    "recover",
    "dead",
};

constexpr std::array<std::string_view, static_cast<size_t>(Condition::Count)> kConditionNames = {
    "sees_player",
    "has_target",
    "no_target",
    "lost_target",
    "in_attack_range",
    "out_of_attack_range",
    "beyond_leash",
    "arrived",
};

constexpr std::array<std::string_view, 3> kReasonNames = {
    "none",
    "stun",
    "spawn",
};

template <size_t N>
std::string_view NameAt(const std::array<std::string_view, N>& names, int index)
{
    if (index < 0 || static_cast<size_t>(index) >= names.size())
    {
        return "?";
    }
    return names[static_cast<size_t>(index)];
}

template <typename T, size_t N>
bool ParseName(const std::array<std::string_view, N>& names, std::string_view text, T& out)
{
    for (size_t i = 0; i < names.size(); ++i)
    {
        if (names[i] == text)
        {
            out = static_cast<T>(i);
            return true;
        }
    }
    return false;
}

}  // namespace

std::string_view ToString(StateId id)
{
    return NameAt(kStateNames, static_cast<int>(id));
}

std::string_view ToString(Condition condition)
{
    return NameAt(kConditionNames, static_cast<int>(condition));
}

std::string_view ToString(DisableReason reason)
{
    return NameAt(kReasonNames, static_cast<int>(reason));
}

bool TryParse(std::string_view text, StateId& out)
{
    return ParseName(kStateNames, text, out);
}

bool TryParse(std::string_view text, Condition& out)
{
    return ParseName(kConditionNames, text, out);
}

}  // namespace fsm
