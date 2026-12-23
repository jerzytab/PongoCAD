#pragma once

#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace microcad::core::text {

/// Texts are written in Polish in the code; the other languages are looked up.
enum class Language { Polish, English };

/// Of the whole program. Set before the first window, as texts are not changed later.
void setLanguage(Language language) noexcept;
[[nodiscard]] Language language() noexcept;

struct Translation {
    std::string_view polish;
    std::string_view english;
};

/// What the console says (EnglishConsole.cpp).
[[nodiscard]] std::span<const Translation> consoleTranslations() noexcept;
/// What windows, menus and panels show (EnglishWindows.cpp).
[[nodiscard]] std::span<const Translation> windowTranslations() noexcept;
/// Errors of files, packages and scripts (EnglishMessages.cpp).
[[nodiscard]] std::span<const Translation> messageTranslations() noexcept;

/// A text of the program in its language; as given when there is no translation.
[[nodiscard]] std::string_view shown(std::string_view polish);
/// The same with `value` in the place of "%1".
[[nodiscard]] std::string shown(std::string_view polish, std::string_view value);

/// Nothing when there is no translation.
[[nodiscard]] std::optional<std::string_view> english(std::string_view polish);

} // namespace microcad::core::text
