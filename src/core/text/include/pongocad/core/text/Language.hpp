#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace pongocad::core::text {

/// Texts are written in English in the code; the other languages are looked up.
enum class Language { Polish, English };

/// Of the whole program. Set before the first window, as texts are not changed later.
void setLanguage(Language language) noexcept;
[[nodiscard]] Language language() noexcept;

struct Translation {
    std::string_view english;
    std::string_view polish;
};

/// What the console says (PolishConsole.cpp).
[[nodiscard]] std::span<const Translation> consoleTranslations() noexcept;
/// What windows, menus and panels show (PolishWindows.cpp).
[[nodiscard]] std::span<const Translation> windowTranslations() noexcept;
/// Errors of files, packages and scripts (PolishMessages.cpp).
[[nodiscard]] std::span<const Translation> messageTranslations() noexcept;
/// What HELP says about commands (PolishHelp.cpp).
[[nodiscard]] std::span<const Translation> helpTranslations() noexcept;

/// A text of the program in its language; as given when there is no translation.
[[nodiscard]] std::string_view shown(std::string_view polish);
/// The same with `value` in the place of "%1".
[[nodiscard]] std::string shown(std::string_view polish, std::string_view value);

/// The Polish text for an English one; nothing when there is no translation.
[[nodiscard]] std::optional<std::string_view> polish(std::string_view english);
/// The other way round, for Polish texts kept in drawings, such as descriptions of linetypes.
[[nodiscard]] std::optional<std::string_view> english(std::string_view polish);

/// A text of the program in its language; as given when there is no translation.
[[nodiscard]] std::string_view shown(std::string_view english);
/// The same with `value` in the place of "%1".
[[nodiscard]] std::string shown(std::string_view english, std::string_view value);

} // namespace pongocad::core::text
