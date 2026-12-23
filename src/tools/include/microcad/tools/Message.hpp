#pragma once

#include <format>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace microcad::tools {

/// A text of the program in every language. Written in English; the Polish one
/// comes from core::text. The command a text begins with is translated by its
/// name in the catalog, so the translations do without it.
class Message {
public:
    Message() = default;
    Message(const char* english) : Message{ofProgram(english)} {} // NOLINT: literals are texts of the program

    /// A text of the program, not of the user. Also a Polish one kept in a drawing.
    [[nodiscard]] static Message ofProgram(std::string_view text);
    /// A name or a text from the drawing, a file or a script: the same in every language.
    [[nodiscard]] static Message verbatim(std::string text);
    Message(std::string polish, std::string english) : polish_{std::move(polish)}, english_{std::move(english)} {}

    [[nodiscard]] const std::string& polish() const noexcept { return polish_; }
    [[nodiscard]] const std::string& english() const noexcept { return english_; }
    /// In the language of the program.
    [[nodiscard]] const std::string& shown() const noexcept;
    [[nodiscard]] bool empty() const noexcept { return polish_.empty(); }

    [[nodiscard]] friend Message operator+(const Message& a, const Message& b) {
        return {a.polish_ + b.polish_, a.english_ + b.english_};
    }

private:
    std::string polish_{};
    std::string english_{};
};

/// The Polish text for an English one with or without a command in front; empty if there is none.
[[nodiscard]] std::string polishText(std::string_view english);

namespace detail {

/// Literals and views are texts of the program and get translated; a std::string is data.
template <typename T>
inline constexpr bool kIsText = std::is_same_v<T, Message> || std::is_same_v<T, const char*> || std::is_same_v<T, char*>
                                || std::is_same_v<T, std::string_view>;

template <typename T>
using Formatted = std::conditional_t<kIsText<std::decay_t<T>>, const std::string&, const std::decay_t<T>&>;

template <typename T>
decltype(auto) held(const T& value) {
    if constexpr (std::is_same_v<T, Message>) {
        return (value);
    } else if constexpr (kIsText<std::decay_t<T>>) {
        return Message::ofProgram(value);
    } else {
        return (value);
    }
}

template <bool English, typename T>
const auto& pick(const T& value) {
    if constexpr (std::is_same_v<T, Message>) {
        return English ? value.english() : value.polish();
    } else {
        return value;
    }
}

template <bool English, typename... Args>
std::string formatAll(std::string_view format, const Args&... args) {
    return [&](const auto&... each) {
        return std::vformat(format, std::make_format_args(each...));
    }(pick<English>(args)...);
}

} // namespace detail

/// std::format() in every language.
template <typename... Args>
[[nodiscard]] Message msg(std::format_string<detail::Formatted<Args>...> english, const Args&... args) {
    const auto polish = polishText(english.get());
    return [&](const auto&... each) {
        return Message{
            detail::formatAll<false>(polish.empty() ? english.get() : std::string_view{polish}, each...),
            detail::formatAll<true>(english.get(), each...)
        };
    }(detail::held(args)...);
}

/// The choices in the brackets of a prompt, e.g. "[Close (C)/Undo (U)]" or
/// "[Hor/Ver]". The tools know the English letters; what is typed in
/// another language is matched by the place in the brackets.
class PromptChoices {
public:
    PromptChoices() = default;
    explicit PromptChoices(const Message& prompt);

    /// The English letter for a typed one or for its word (upper case, the Polish
    /// letters may lack their marks); empty if there is no such choice.
    /// "_C" is always English, others are of the language of the program.
    [[nodiscard]] std::string keyword(std::string_view typed) const;

    [[nodiscard]] bool empty() const noexcept { return english_.empty(); }

    struct Choice {
        std::string key;  ///< e.g. "C"
        std::string name; ///< e.g. "CLOSE"; upper case only for ASCII
    };
    [[nodiscard]] static std::vector<Choice> parse(std::string_view prompt);

private:
    std::vector<Choice> polish_{};
    std::vector<Choice> english_{};
    bool translated_{false};
};

} // namespace microcad::tools
