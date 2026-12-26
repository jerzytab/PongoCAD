#include <pongocad/core/text/Language.hpp>

#include <atomic>
#include <unordered_map>

namespace pongocad::core::text {

namespace {

std::atomic<Language> current{Language::Polish};

using Table = std::unordered_map<std::string_view, std::string_view>;

Table tableOf(std::string_view Translation::* from, std::string_view Translation::* to) {
    Table out;
    for (const auto table : {consoleTranslations(), windowTranslations(), messageTranslations(), helpTranslations()}) {
        for (const auto& each : table) {
            out.emplace(each.*from, each.*to);
        }
    }
    return out;
}

std::optional<std::string_view> found(const Table& table, std::string_view text) {
    const auto it = table.find(text);
    return it == table.end() ? std::nullopt : std::optional{it->second};
}

} // namespace

void setLanguage(Language language) noexcept {
    current = language;
}

Language language() noexcept {
    return current;
}

std::optional<std::string_view> polish(std::string_view english) {
    static const auto all = tableOf(&Translation::english, &Translation::polish);
    return found(all, english);
}

std::optional<std::string_view> english(std::string_view polish) {
    static const auto all = tableOf(&Translation::polish, &Translation::english);
    return found(all, polish);
}

std::string_view shown(std::string_view english) {
    return language() == Language::Polish ? polish(english).value_or(english) : english;
}

std::string shown(std::string_view english, std::string_view value) {
    std::string out{shown(english)};
    if (const auto place = out.find("%1"); place != std::string::npos) {
        out.replace(place, 2, value);
    }
    return out;
}

} // namespace pongocad::core::text
