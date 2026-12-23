#pragma once

#include <array>
#include <cstddef>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::tools {

/// One command-line command and every name it can be typed as.
/// All names are upper case UTF-8; callers upper-case user input first.
struct CommandInfo {
    std::string_view name;         ///< canonical Polish name, e.g. "LINIA"
    std::string_view shortAlias;   ///< Polish, as in the Polish AutoCAD, e.g. "UT" of UTNIJ
    std::string_view englishName;  ///< e.g. "LINE"
    std::string_view englishShort; ///< as in AutoCAD, e.g. "TR" of TRIM
    std::string_view displayTitle; ///< shown in suggestions, e.g. "LINIA (L)"
    /// Polish ones, or English when written with "_".
    std::array<std::string_view, 3> extraAliases{};
    bool suggested{true};          ///< listed by suggestCommands()

    constexpr CommandInfo(
        std::string_view canonical,
        std::string_view shortName,
        std::string_view english,
        std::string_view englishShortName,
        std::string_view title,
        std::array<std::string_view, 3> extra = {},
        bool showInSuggestions = true
    ) noexcept
        : name{canonical}
        , shortAlias{shortName}
        , englishName{english}
        , englishShort{englishShortName}
        , displayTitle{title}
        , extraAliases{extra}
        , suggested{showInSuggestions} {}
};

/// The built-in command table, shared by the command line, the dynamic input
/// suggestions and the command dispatcher.
[[nodiscard]] std::span<const CommandInfo> standardCommands() noexcept;

/// In the language of the program, e.g. "PRZETNIJ" or "TRIM".
[[nodiscard]] std::string_view shownName(const CommandInfo& command) noexcept;
/// The same with the short name, e.g. "TRIM (TR)".
[[nodiscard]] std::string shownTitle(const CommandInfo& command);

/// Finds the command by any of its names, in either language: for names in the
/// code, and to tell which are taken.
[[nodiscard]] const CommandInfo* findCommand(
    std::span<const CommandInfo> commands,
    std::string_view upperText
) noexcept;

/// The same for what the user typed: names in the language of the program, or
/// the English ones after "_".
[[nodiscard]] const CommandInfo* findTypedCommand(
    std::span<const CommandInfo> commands,
    std::string_view upperText
) noexcept;

/// Suggestions for a partially typed command, by the same names: the one typed
/// whole first, then those that start with it, then those that have it inside.
[[nodiscard]] std::vector<const CommandInfo*> suggestCommands(
    std::span<const CommandInfo> commands,
    std::string_view upperQuery,
    std::size_t maxResults
);

} // namespace microcad::tools
