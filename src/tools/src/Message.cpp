#include <pongocad/tools/Message.hpp>

#include <pongocad/core/text/Language.hpp>
#include <pongocad/tools/CommandCatalog.hpp>

#include <algorithm>
#include <utility>

namespace pongocad::tools {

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

/// "Średnica" gives "SREDNICA".
std::string withoutMarks(std::string_view s) {
    static constexpr std::pair<std::string_view, char> kLetters[] = {
        {"Ą", 'A'}, {"Ć", 'C'}, {"Ę", 'E'}, {"Ł", 'L'}, {"Ń", 'N'}, {"Ó", 'O'}, {"Ś", 'S'}, {"Ź", 'Z'}, {"Ż", 'Z'},
        {"ą", 'A'}, {"ć", 'C'}, {"ę", 'E'}, {"ł", 'L'}, {"ń", 'N'}, {"ó", 'O'}, {"ś", 'S'}, {"ź", 'Z'}, {"ż", 'Z'},
    };
    std::string out;
    while (!s.empty()) {
        const auto marked = std::ranges::find_if(kLetters, [&](const auto& each) { return s.starts_with(each.first); });
        if (marked != std::end(kLetters)) {
            out += marked->second;
            s.remove_prefix(marked->first.size());
        } else {
            out += s.front() >= 'a' && s.front() <= 'z' ? static_cast<char>(s.front() - 'a' + 'A') : s.front();
            s.remove_prefix(1);
        }
    }
    return out;
}

/// The Polish name of a command that is written as in the catalog.
std::string_view polishCommand(std::string_view name) {
    if (name == "SIGN") { // from the library, not a command
        return "ZNAK";
    }
    const auto commands = standardCommands();
    const auto info = std::ranges::find(commands, name, &CommandInfo::name);
    return info != commands.end() ? info->polishName : std::string_view{};
}

bool hasWords(std::string_view text) {
    return std::ranges::any_of(text, [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c < 0; });
}

} // namespace

std::string polishText(std::string_view english) {
    if (const auto whole = text::polish(english)) {
        return std::string{*whole};
    }
    if (const auto command = polishCommand(english); !command.empty()) {
        return std::string{command};
    }
    const auto space = english.find(' ');
    if (space == std::string_view::npos) {
        return {};
    }
    const auto first = english.substr(0, space);
    const auto rest = english.substr(space + 1);
    const auto command = first == "{}" ? first : polishCommand(first);
    const auto translated = text::polish(rest);
    if (command.empty() || (!translated && hasWords(rest))) {
        return {};
    }
    return std::string{command} + ' ' + std::string{translated.value_or(rest)};
}

Message Message::ofProgram(std::string_view text) {
    if (auto polish = polishText(text); !polish.empty()) {
        return {std::move(polish), std::string{text}};
    }
    if (const auto english = text::english(text)) {
        return {std::string{text}, std::string{*english}};
    }
    return verbatim(std::string{text});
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
                // "3 points (3P)": in brackets a digit may come first.
                const bool digit = at + 2 < item.size() && item[at + 2] >= '0' && item[at + 2] <= '9';
                const auto letters = capitalsFrom(item, at + (digit ? 3 : 2));
                const auto key = letters.empty() ? letters : std::string{item.substr(at + 2, digit ? 1 : 0)} + letters;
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
    const bool underscore = typed.size() > 1 && typed.starts_with('_');
    if (underscore) {
        typed.remove_prefix(1);
    }
    if (!translated_) {
        return std::string{typed};
    }
    const bool inEnglish = underscore || text::language() == text::Language::English;
    const auto& offered = inEnglish ? english_ : polish_;
    const auto wanted = withoutMarks(typed);
    for (std::size_t i = 0; i < std::min(english_.size(), polish_.size()); ++i) {
        const auto name = withoutMarks(offered[i].name);
        if (wanted == withoutMarks(offered[i].key) || wanted == name || wanted == name.substr(0, name.find(' '))) {
            return english_[i].key;
        }
    }
    return {};
}

} // namespace pongocad::tools
