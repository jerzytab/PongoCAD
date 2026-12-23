#pragma once

#include <microcad/assistant/ChatProvider.hpp>

#include <initializer_list>
#include <string_view>
#include <vector>

namespace microcad::assistant {

/// Those of all services that are named, from the shortest.
[[nodiscard]] inline std::vector<ChatEffort> effortsNamed(std::initializer_list<std::string_view> wanted) {
    static const std::vector<ChatEffort> kAll{
        {QStringLiteral("minimal"), "Minimal"},
        {QStringLiteral("low"), "Low"},
        {QStringLiteral("medium"), "Medium"},
        {QStringLiteral("high"), "High"},
        {QStringLiteral("xhigh"), "Very High"},
        {QStringLiteral("max"), "Maximum"},
    };
    std::vector<ChatEffort> out;
    for (const auto& effort : kAll) {
        for (const auto name : wanted) {
            if (effort.id == QLatin1String{name.data(), static_cast<qsizetype>(name.size())}) {
                out.push_back(effort);
            }
        }
    }
    return out;
}

} // namespace microcad::assistant
