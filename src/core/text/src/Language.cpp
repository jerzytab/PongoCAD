#include <microcad/core/text/Language.hpp>

#include <atomic>
#include <unordered_map>

namespace microcad::core::text {

namespace {

std::atomic<Language> current{Language::Polish};

} // namespace

void setLanguage(Language language) noexcept {
    current = language;
}

Language language() noexcept {
    return current;
}

std::optional<std::string_view> english(std::string_view polish) {
    static const auto all = [] {
        std::unordered_map<std::string_view, std::string_view> out;
        for (const auto table : {consoleTranslations(), windowTranslations(), messageTranslations()}) {
            for (const auto& [from, to] : table) {
                out.emplace(from, to);
            }
        }
        return out;
    }();
    const auto found = all.find(polish);
    return found == all.end() ? std::nullopt : std::optional{found->second};
}

std::string_view shown(std::string_view polish) {
    return language() == Language::English ? english(polish).value_or(polish) : polish;
}

std::string shown(std::string_view polish, std::string_view value) {
    std::string out{shown(polish)};
    if (const auto place = out.find("%1"); place != std::string::npos) {
        out.replace(place, 2, value);
    }
    return out;
}

} // namespace microcad::core::text
