#include <microcad/tools/Message.hpp>

#include <microcad/core/text/Language.hpp>
#include <microcad/tools/CommandCatalog.hpp>

#include <algorithm>
#include <utility>

namespace microcad::tools {

namespace text = core::text;

namespace {

/// Length of the upper case letter at `at`, 0 if there is another character.
std::size_t capitalAt(std::string_view s, std::size_t at) {
    static constexpr std::string_view kPolish[] = {"Ą", "Ć", "Ę", "Ł", "Ń", "Ó", "Ś", "Ź", "Ż"};
    if (at < s.size() && s[at] >= 'A' && s[at] <= 'Z') {
        return 1;
    }
    for (const auto letter : kPolish) {
        if (s.substr(std::min(at, s.size())).starts_with(letter)) {
            return letter.size();
        }
    }
    return 0;
}

std::string capitalsFrom(std::string_view s, std::size_t at) {
    std::string out;
    while (const auto size = capitalAt(s, at)) {
        out += s.substr(at, size);
        at += size;
    }
    return out;
}

/// The English name of a command that is written as in the catalog.
std::string_view englishCommand(std::string_view name) {
    if (name == "ZNAK") { // a sign from the library, not a command
        return "SIGN";
    }
    const auto* info = findCommand(standardCommands(), name);
    return info != nullptr && info->name == name ? info->englishName : std::string_view{};
}

} // namespace

std::string englishText(std::string_view polish) {
    if (const auto whole = text::english(polish)) {
        return std::string{*whole};
    }
    if (const auto command = englishCommand(polish); !command.empty()) {
        return std::string{command};
    }
    const auto space = polish.find(' ');
    if (space == std::string_view::npos) {
        return {};
    }
    const auto first = polish.substr(0, space);
    const auto command = first == "{}" ? first : englishCommand(first);
    const auto rest = text::english(polish.substr(space + 1));
    if (command.empty() || (!rest && space + 1 < polish.size())) {
        return {};
    }
    return std::string{command} + ' ' + std::string{rest.value_or("")};
}

Message Message::ofProgram(std::string_view polish) {
    auto english = englishText(polish);
    return {std::string{polish}, english.empty() ? std::string{polish} : std::move(english)};
}

Message Message::verbatim(std::string text) {
    auto copy = text;
    return {std::move(text), std::move(copy)};
}

const std::string& Message::shown() const noexcept {
    return text::language() == text::Language::English ? english_ : polish_;
}

PromptChoices::PromptChoices(const Message& prompt)
    : polish_{parse(prompt.polish())}, english_{parse(prompt.english())}, translated_{prompt.polish() != prompt.english()} {}

std::vector<PromptChoices::Choice> PromptChoices::parse(std::string_view prompt) {
    std::vector<Choice> out;
    for (auto open = prompt.find('['); open != std::string_view::npos; open = prompt.find('[', open + 1)) {
        const auto close = prompt.find(']', open);
        if (close == std::string_view::npos) {
            break;
        }
        auto inside = prompt.substr(open + 1, close - open - 1);
        if (const auto enter = inside.rfind(", Enter"); enter != std::string_view::npos) {
            inside = inside.substr(0, enter);
        }
        while (!inside.empty()) {
            const auto item = inside.substr(0, inside.find('/'));
            inside.remove_prefix(std::min(inside.size(), item.size() + 1));
            if (item.contains("Enter")) {
                continue;
            }
            Choice choice;
            auto name = item;
            for (auto at = item.find(" ("); at != std::string_view::npos && choice.key.empty(); at = item.find(" (", at + 1)) {
                const auto key = capitalsFrom(item, at + 2);
                if (!key.empty() && item.substr(at + 2 + key.size()).starts_with(')')) {
                    choice.key = key;
                    name = item.substr(0, at);
                }
            }
            for (std::size_t at = 0; choice.key.empty() && at < item.size(); ++at) {
                choice.key = capitalsFrom(item, at);
            }
            if (choice.key.empty()) {
                continue;
            }
            for (const char c : name) {
                choice.name += c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
            }
            out.push_back(std::move(choice));
        }
    }
    return out;
}

std::string PromptChoices::keyword(std::string_view typed) const {
    const bool inEnglish = typed.size() > 1 && typed.starts_with('_');
    if (inEnglish) {
        typed.remove_prefix(1);
    }
    if (!translated_ || (!inEnglish && text::language() == text::Language::Polish)) {
        return std::string{typed};
    }
    for (std::size_t i = 0; i < std::min(english_.size(), polish_.size()); ++i) {
        const auto& [key, name] = english_[i];
        if (typed == key || typed == name || typed == name.substr(0, name.find(' '))) {
            return polish_[i].key;
        }
    }
    return {};
}

} // namespace microcad::tools
