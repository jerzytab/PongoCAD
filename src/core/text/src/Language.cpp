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
        for (const auto table : {consoleTranslations(), windowTranslations()}) {
            for (const auto& [from, to] : table) {
                out.emplace(from, to);
            }
        }
        return out;
    }();
    const auto found = all.find(polish);
    return found == all.end() ? std::nullopt : std::optional{found->second};
}

} // namespace microcad::core::text
