#include <microcad/core/commands/LineText.hpp>

#include <microcad/core/commands/Signs.hpp>
#include <microcad/core/geometry/Text.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>
#include <variant>

namespace microcad::core::commands {

namespace {

namespace geo = geometry;

double widthOf(const std::string& text, double height) {
    geo::Text sample;
    sample.height = height;
    return sample.lineWidth(text);
}

/// The text in the characters a name may have.
std::string asName(std::string text) {
    std::ranges::replace_if(text, [](char c) { return !model::isValidBlockName(std::string_view{&c, 1}); }, '_');
    return text;
}

bool isSame(const geo::LinePattern& a, const geo::LinePattern& b) {
    const auto close = [](double x, double y) { return geo::isClose(x, y, 1e-9); };
    const auto samePoint = [](const geo::Vec2& p, const geo::Vec2& q) { return geo::areClose(p, q, 1e-9); };
    const auto sameStroke = [&](const auto& s, const auto& t) { return std::ranges::equal(s, t, samePoint); };
    return a.fromEnds == b.fromEnds && std::ranges::equal(a.dashes, b.dashes, close)
        && std::ranges::equal(a.marks, b.marks, [&](const geo::LineMark& m, const geo::LineMark& n) {
               return m.text == n.text && m.filled == n.filled && close(m.at, n.at) && close(m.offset, n.offset)
                   && close(m.height, n.height) && std::ranges::equal(m.strokes, n.strokes, sameStroke);
           });
}

/// Every place of the text of this pattern gets the new one. The gap around it
/// keeps its margins, and what comes after moves.
geo::LinePattern withText(geo::LinePattern pattern, const std::string& old, const std::string& text) {
    for (std::size_t m = 0; m < pattern.marks.size(); ++m) {
        if (pattern.marks[m].text != old) {
            continue;
        }
        auto& mark = pattern.marks[m];
        mark.text = text;
        const double width = widthOf(text, mark.height);
        const double at = mark.at;
        double from = 0.0;
        for (double& dash : pattern.dashes) {
            const double to = from + std::abs(dash);
            if (dash < 0.0 && at > from && at < to) {
                const double gap = std::max(to - from + width - widthOf(old, mark.height), width);
                const double growth = gap - (to - from);
                dash = -gap;
                for (auto& other : pattern.marks) {
                    if (other.at >= to) {
                        other.at += growth;
                    }
                }
                mark.at = at + growth / 2.0;
                break;
            }
            from = to;
        }
    }
    return pattern;
}

/// Texts in the middle of an outline.
bool isPlainText(const model::Entity& entity) {
    const auto* text = std::get_if<geo::Text>(&entity.geometry);
    return text != nullptr && !text->attribute;
}

} // namespace

std::optional<std::string> lineTextOf(const model::Linetype& linetype) {
    const auto& marks = linetype.pattern.marks;
    const auto found = std::ranges::find_if(marks, [](const geo::LineMark& mark) { return !mark.text.empty(); });
    return found != marks.end() ? std::optional{found->text} : std::nullopt;
}

bool isValidLineText(std::string_view text) noexcept {
    constexpr std::size_t kLongest = 100;
    return text.size() <= kLongest && text.find_first_not_of(' ') != std::string_view::npos
        && std::ranges::none_of(text, [](char c) { return static_cast<unsigned char>(c) < ' '; });
}

model::Linetype withLineText(const model::Document& document, const model::Linetype& linetype, const std::string& text) {
    const auto old = lineTextOf(linetype);
    if (!old || *old == text) {
        return linetype;
    }
    model::Linetype out{{}, linetype.name, linetype.description, withText(linetype.pattern, *old, text)};
    if (const auto word = asName(*old); out.name == word || out.name.ends_with(" " + word)) {
        out.name.resize(out.name.size() - word.size());
    } else {
        out.name += ' ';
    }
    out.name += asName(text);
    const auto name = out.name;
    for (int n = 2;; ++n) {
        const auto* known = document.findLinetypeByName(out.name);
        if (known == nullptr) {
            return out;
        }
        if (isSame(known->pattern, out.pattern)) {
            return *known;
        }
        out.name = std::format("{} ({})", name, n);
    }
}

SetLineTextCommand::SetLineTextCommand(std::vector<model::EntityId> objects, std::string text)
    : objects_{std::move(objects)}, text_{std::move(text)} {}

std::string_view SetLineTextCommand::description() const noexcept {
    return "Label in the line";
}

void SetLineTextCommand::execute(model::Document& document) {
    before_.clear();
    for (const auto id : objects_) {
        const auto* entity = document.findEntity(id);
        if (entity == nullptr) {
            continue;
        }
        const auto linetype = document.resolveEntityLinetype(*entity);
        if (lineTextOf(linetype).value_or(text_) == text_) {
            continue;
        }
        auto wanted = withLineText(document, linetype, text_);
        if (wanted.id == model::LinetypeId{}) {
            wanted.id = document.defineLinetype(wanted.name, wanted.description, wanted.pattern);
        }
        before_.push_back(*entity);
        auto after = *entity;
        after.linetype = wanted.id;
        document.updateEntity(after);
    }
}

void SetLineTextCommand::undo(model::Document& document) {
    for (const auto& entity : before_) {
        document.updateEntity(entity);
    }
}

std::optional<std::string> signTextOf(const model::Document& sign) {
    const auto block = signBlock(sign);
    if (!block) {
        return std::nullopt;
    }
    for (const auto& part : block->entities) {
        if (const auto text = lineTextOf(sign.resolveEntityLinetype(part))) {
            return text;
        }
    }
    const auto found = std::ranges::find_if(block->entities, isPlainText);
    return found != block->entities.end() ? std::optional{std::get<geo::Text>(found->geometry).content} : std::nullopt;
}

model::Document signWithText(const model::Document& sign, const std::string& text) {
    const auto old = signTextOf(sign);
    if (!old || *old == text) {
        return sign;
    }
    auto out = sign;
    const auto block = signBlock(sign);
    auto parts = block->entities;
    for (auto& part : parts) {
        if (isPlainText(part)) {
            auto& words = std::get<geo::Text>(part.geometry);
            if (words.content == *old) {
                const auto middle = (words.boundingBox().min + words.boundingBox().max) / 2.0;
                words.content = text;
                words.position += middle - (words.boundingBox().min + words.boundingBox().max) / 2.0;
            }
        } else if (const auto linetype = out.resolveEntityLinetype(part); lineTextOf(linetype) == old) {
            auto wanted = withLineText(out, linetype, text);
            part.linetype = wanted.id == model::LinetypeId{} ? out.defineLinetype(wanted.name, wanted.description, wanted.pattern) : wanted.id;
        }
    }
    out.defineBlock(model::makeBlock(block->name, block->base, std::move(parts), block->traits)); // in its insert too
    return out;
}

} // namespace microcad::core::commands
