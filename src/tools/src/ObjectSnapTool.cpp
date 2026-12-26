// -OSNAP: the points of objects the cursor is drawn to, as a typed list.

#include "BuiltinTools.hpp"

#include <pongocad/core/text/Language.hpp>
#include <pongocad/tools/SnapWords.hpp>

#include <algorithm>
#include <array>
#include <ranges>
#include <string>

namespace pongocad::tools::detail {

namespace {

using core::snap::SnapSettings;

constexpr const char* kQuestion =
    "-OSNAP Type points, separated by commas [Endpoint (END)/Midpoint (MID)/Center (CEN)/Geometric (GCE)/"
    "Quadrant (QUA)/Intersection (INT)/Extension (EXT)/Perpendicular (PER)/Tangent (TAN)/Nearest (NEA)/Node (NOD)/Insertion (INS)/"
    "Apparent (APP)/Parallel (PAR)/None (NON)]:";

/// In the order of the choices in the question; "None" comes after them.
constexpr std::array kFlags{
    &SnapSettings::endpoint,  &SnapSettings::midpoint,     &SnapSettings::center,
    &SnapSettings::geomCenter, &SnapSettings::quadrant,    &SnapSettings::intersection,
    &SnapSettings::extension, &SnapSettings::perpendicular, &SnapSettings::tangent,
    &SnapSettings::nearest,   &SnapSettings::node,         &SnapSettings::insertion,
    &SnapSettings::apparentIntersection, &SnapSettings::parallel,
};

std::string namesOf(const SnapSettings& snap, std::string_view question) {
    const auto choices = PromptChoices::parse(question);
    std::string out;
    for (std::size_t i = 0; i < kFlags.size() && snap.osnapEnabled; ++i) {
        if (snap.*kFlags[i]) {
            out += (out.empty() ? "" : ",") + choices[i].key;
        }
    }
    return out.empty() ? choices.back().key : out;
}

std::string_view trimmed(std::string_view s) {
    const auto first = s.find_first_not_of(" \t");
    return first == std::string_view::npos ? std::string_view{} : s.substr(first, s.find_last_not_of(" \t") - first + 1);
}

class ObjectSnapTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::ObjectSnap; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }
    [[nodiscard]] bool wantsText() const noexcept override { return true; }
    [[nodiscard]] bool showsTypedText() const noexcept override { return false; }

    void start(ToolHost& host) override {
        tellPoints(host);
        host.prompt(kQuestion);
    }

    void onPoint(ToolHost& /*host*/, const core::geometry::Vec2& /*point*/) override {}

    void onText(ToolHost& host, std::string_view line) override {
        if (trimmed(line).empty()) {
            finish(host);
            return;
        }
        auto snap = host.snapSettings();
        for (const auto flag : kFlags) {
            snap.*flag = false;
        }
        for (const auto part : std::views::split(line, ',')) {
            const auto word = trimmed({part.begin(), part.end()});
            if (!word.empty() && !add(snap, word)) {
                host.prompt(msg("-OSNAP There is no such point: {}", std::string{word}));
                host.prompt(kQuestion);
                return;
            }
        }
        snap.osnapEnabled = std::ranges::any_of(kFlags, [&](auto flag) { return snap.*flag; });
        if (!snap.osnapEnabled) {
            snap = host.snapSettings(); // the switch on the status bar brings these points back
            snap.osnapEnabled = false;
        }
        host.setSnapSettings(snap);
        tellPoints(host);
        finish(host);
    }

private:
    /// False when the word names no point.
    [[nodiscard]] static bool add(SnapSettings& snap, std::string_view word) {
        const Message question{kQuestion};
        const auto key = PromptChoices{question}.keyword(word);
        const auto choices = PromptChoices::parse(question.english());
        const auto found = std::ranges::find(choices, key, &PromptChoices::Choice::key);
        if (found == choices.end()) {
            return false;
        }
        if (const auto i = static_cast<std::size_t>(found - choices.begin()); i < kFlags.size()) {
            snap.*kFlags[i] = true;
        }
        return true;
    }

    static void tellPoints(ToolHost& host) {
        const Message question{kQuestion};
        const auto snap = host.snapSettings();
        host.prompt(msg("-OSNAP Points now: {}", Message{namesOf(snap, question.polish()), namesOf(snap, question.english())}));
    }
};

} // namespace

std::unique_ptr<Tool> makeObjectSnapTool() {
    return std::make_unique<ObjectSnapTool>();
}

} // namespace pongocad::tools::detail

namespace pongocad::tools {

std::optional<SnapFlag> snapOfWord(std::string_view typed) {
    const Message question{detail::kQuestion};
    const auto key = PromptChoices{question}.keyword(typed);
    const auto english = PromptChoices::parse(question.english());
    const auto found = std::ranges::find(english, key, &PromptChoices::Choice::key);
    if (key.empty() || found == english.end()) {
        return std::nullopt;
    }
    const auto i = static_cast<std::size_t>(found - english.begin());
    const bool inEnglish = typed.starts_with('_') || core::text::language() == core::text::Language::English;
    const auto word = inEnglish ? found->key : PromptChoices::parse(question.polish())[i].key;
    const auto letters = typed.substr(typed.starts_with('_') ? 1 : 0);
    // The marks of Polish letters may be left out, so only the length is compared.
    const auto length = [](std::string_view s) {
        return std::ranges::count_if(s, [](char c) { return (static_cast<unsigned char>(c) & 0xC0U) != 0x80U; });
    };
    if (length(letters) != length(word)) {
        return std::nullopt;
    }
    return i < detail::kFlags.size() ? detail::kFlags[i] : nullptr;
}

std::string wordOfSnap(SnapFlag flag) {
    const Message question{detail::kQuestion};
    const auto place = static_cast<std::size_t>(std::ranges::find(detail::kFlags, flag) - detail::kFlags.begin());
    return PromptChoices::parse(question.shown())[place].key;
}

core::snap::SnapSettings onlySnap(SnapFlag flag, core::snap::SnapSettings usual) {
    for (const auto each : detail::kFlags) {
        usual.*each = each == flag;
    }
    usual.osnapEnabled = flag != nullptr;
    usual.gridSnapEnabled = usual.gridSnapEnabled && flag == nullptr;
    return usual;
}

} // namespace pongocad::tools
