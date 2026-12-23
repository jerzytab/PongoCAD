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
    std::string_view name;        ///< the English one, by which the code knows the command, e.g. "TRIM"
    std::string_view shortName;   ///< as in AutoCAD, e.g. "TR"
    std::string_view polishName;  ///< e.g. "PRZETNIJ"
    std::string_view polishShort; ///< as in the Polish AutoCAD, e.g. "UT"
    /// Polish ones, or English when written with "_".
    std::array<std::string_view, 3> extraAliases{};
    std::string_view keys{};      ///< shown instead of the short name, e.g. "Ctrl+N"
    bool suggested{true};         ///< listed by suggestCommands()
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
