#pragma once

#include <span>
#include <string_view>

namespace pongocad::tools {

/// What HELP says about a command. All texts are in English, to be translated
/// when shown. "{TRIM}" in them is the name of a command.
struct CommandHelp {
    std::string_view command; ///< by its English name
    std::string_view group;
    std::string_view about;
    std::string_view steps;   ///< "|" between them
    std::string_view example; ///< typed parts with " > " between them, then " = " and what comes out; may be empty
};

/// A page that is not about one command.
struct HelpTopic {
    std::string_view id;
    std::string_view title;
    std::string_view about;
    std::string_view items; ///< "what - meaning", "|" between them
};

[[nodiscard]] std::span<const HelpTopic> helpTopics() noexcept;
/// Those of one group stand together.
[[nodiscard]] std::span<const CommandHelp> commandHelp() noexcept;
[[nodiscard]] const CommandHelp* findHelp(std::string_view command) noexcept;

} // namespace pongocad::tools
