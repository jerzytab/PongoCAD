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
    std::string_view shortAlias;   ///< e.g. "L"
    std::string_view englishName;  ///< e.g. "LINE"
    std::string_view displayTitle; ///< shown in suggestions, e.g. "LINIA (L)"
    std::array<std::string_view, 2> extraAliases{};
    bool suggested{true};          ///< listed by suggestCommands()

    constexpr CommandInfo(
        std::string_view canonical,
        std::string_view shortName,
        std::string_view english,
        std::string_view title,
        std::array<std::string_view, 2> extra = {},
        bool showInSuggestions = true
    ) noexcept
        : name{canonical}
        , shortAlias{shortName}
        , englishName{english}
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

/// Finds the command whose name or any alias equals `upperText` exactly. All
/// names work in every language; after "_" only the English ones.
[[nodiscard]] const CommandInfo* findCommand(
    std::span<const CommandInfo> commands,
    std::string_view upperText
) noexcept;

/// Suggestions for a partially typed command: prefix matches on any name
/// first, then substring matches on the Polish or English name.
[[nodiscard]] std::vector<const CommandInfo*> suggestCommands(
    std::span<const CommandInfo> commands,
    std::string_view upperQuery,
    std::size_t maxResults
);

} // namespace microcad::tools
