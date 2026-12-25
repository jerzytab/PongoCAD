#include <microcad/core/commands/FindText.hpp>

#include <microcad/core/model/Block.hpp>

#include <algorithm>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace microcad::core::commands {

namespace {

namespace geo = geometry;

struct Letter {
    char32_t code{0};
    std::size_t at{0}; ///< its first byte
};

/// Small letters of the alphabets of Europe; others stay.
char32_t folded(char32_t code) noexcept {
    const auto within = [code](char32_t first, char32_t last) { return code >= first && code <= last; };
    if (within(U'A', U'Z') || (within(0xC0, 0xDE) && code != 0xD7) || within(0x0391, 0x03A9) || within(0x0410, 0x042F)) {
        return code + 0x20;
    }
    if (within(0x0400, 0x040F)) {
        return code + 0x50;
    }
    // Pairs of a capital and a small letter; capitals are even here ...
    if (within(0x0100, 0x0137) || within(0x014A, 0x0177)) {
        return code | 1U;
    }
    // ... and odd there.
    if (within(0x0139, 0x0148) || within(0x0179, 0x017E)) {
        return code % 2 != 0 ? code + 1 : code;
    }
    return code;
}

/// A byte that is not UTF-8 is a letter of its own.
std::vector<Letter> lettersOf(std::string_view text, bool matchCase) {
    std::vector<Letter> out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        const auto lead = static_cast<unsigned char>(text[i]);
        const std::size_t length = lead < 0x80 ? 1 : lead >= 0xF0 ? 4 : lead >= 0xE0 ? 3 : lead >= 0xC0 ? 2 : 1;
        char32_t code = length == 1 ? lead : lead & (0x7FU >> length);
        for (std::size_t k = 1; k < length && i + k < text.size(); ++k) {
            code = (code << 6U) | (static_cast<unsigned char>(text[i + k]) & 0x3FU);
        }
        out.push_back({matchCase ? code : folded(code), i});
        i += length;
    }
    return out;
}

bool isOfWord(char32_t code) noexcept {
    return code >= 0xC0 || code == U'_' || (code >= U'0' && code <= U'9') || (code >= U'A' && code <= U'Z')
        || (code >= U'a' && code <= U'z');
}

bool isSpace(char32_t code) noexcept {
    return code <= U' ' || code == 0xA0;
}

class Finder {
public:
    explicit Finder(const TextQuery& query) : query_{query}, wanted_{lettersOf(query.text, query.matchCase)} {
        if (query.wildcards) { // two stars are one
            const auto twice = std::ranges::unique(wanted_, [](const Letter& a, const Letter& b) { return a.code == U'*' && b.code == U'*'; });
            wanted_.erase(twice.begin(), twice.end());
        }
    }

    /// Calls found(from, to), in bytes, for every place; they do not overlap.
    template <typename Found>
    void search(std::string_view text, Found found) const {
        const auto letters = lettersOf(text, query_.matchCase);
        // What did not fit once will not fit when tried from an earlier letter.
        std::vector<bool> failed(query_.wildcards ? (wanted_.size() + 1) * (letters.size() + 1) : 0);
        for (std::size_t i = 0; i < letters.size();) {
            const auto end = isWordEdge(letters, i) ? endOf(letters, 0, i, failed) : std::nullopt;
            if (!end || *end == i) {
                ++i;
                continue;
            }
            found(letters[i].at, *end == letters.size() ? text.size() : letters[*end].at);
            i = *end;
        }
    }

private:
    using Letters = std::vector<Letter>;

    [[nodiscard]] bool isWordEdge(const Letters& letters, std::size_t at) const {
        return !query_.wholeWords || at == 0 || at == letters.size() || !isOfWord(letters[at - 1].code) || !isOfWord(letters[at].code);
    }

    [[nodiscard]] bool fits(char32_t wanted, char32_t code) const noexcept {
        if (query_.wildcards && wanted == U'?') {
            return code != U'\n';
        }
        if (query_.wildcards && wanted == U'#') {
            return code >= U'0' && code <= U'9';
        }
        return wanted == code;
    }

    /// Where the rest of what is wanted, from `next`, ends when it begins at `at`.
    [[nodiscard]] std::optional<std::size_t> endOf(const Letters& letters, std::size_t next, std::size_t at, std::vector<bool>& failed) const {
        for (; next < wanted_.size() && !isStar(next); ++next, ++at) {
            if (at == letters.size() || !fits(wanted_[next].code, letters[at].code)) {
                return std::nullopt;
            }
        }
        if (next < wanted_.size()) {
            return endFromStar(letters, next, at, failed);
        }
        return isWordEdge(letters, at) ? std::optional{at} : std::nullopt;
    }

    [[nodiscard]] std::optional<std::size_t> endFromStar(const Letters& letters, std::size_t star, std::size_t at, std::vector<bool>& failed) const {
        const auto isFailed = [&](std::size_t from) { return failed[star * (letters.size() + 1) + from]; };
        const bool isEdge = star == 0 || star + 1 == wanted_.size();
        std::size_t last = at;
        while (last < letters.size() && letters[last].code != U'\n' && !(isEdge && isSpace(letters[last].code))) {
            ++last;
        }
        if (star + 1 == wanted_.size()) { // the comma after a word is not of it
            while (last > at && std::u32string_view{U",.;:!?)"}.contains(letters[last - 1].code)) {
                --last;
            }
        }
        // As much as it can at an edge, as little as it must inside.
        for (std::size_t k = 0; k <= last - at; ++k) {
            const std::size_t from = isEdge ? last - k : at + k;
            if (isFailed(from)) {
                if (isEdge) {
                    continue;
                }
                break;
            }
            if (const auto end = endOf(letters, star + 1, from, failed)) {
                return end;
            }
            failed[star * (letters.size() + 1) + from] = true;
        }
        return std::nullopt;
    }

    [[nodiscard]] bool isStar(std::size_t at) const { return query_.wildcards && wanted_[at].code == U'*'; }

    const TextQuery& query_;
    Letters wanted_;
};

bool touchesField(const geo::Text& text, std::size_t from, std::size_t to) {
    return std::ranges::any_of(text.runs, [&](const geo::TextRun& run) { return run.format.field && run.from < to && from < run.to; });
}

class Search {
public:
    Search(const model::Document& document, const TextQuery& query) : document_{document}, finder_{query} {
        if (query.within) {
            within_.emplace(query.within->begin(), query.within->end());
        }
    }

    std::vector<TextMatch> run() {
        for (const auto& entity : document_.entities()) {
            if (within_ && !within_->contains(entity.id)) {
                continue;
            }
            const auto* layer = document_.findLayer(entity.layerId);
            if (layer != nullptr && (!layer->visible || layer->frozen)) {
                continue;
            }
            base_ = {.entity = entity.id, .space = entity.space, .replaceable = layer == nullptr || !layer->locked};
            std::visit([this](const auto& geometry) { look(geometry); }, entity.geometry);
        }
        return std::move(found_);
    }

private:
    template <typename CanReplace>
    void add(TextPlace place, std::size_t part, const std::string& content, const geo::BoundingBox& area, CanReplace canReplace) {
        finder_.search(content, [&](std::size_t from, std::size_t to) {
            auto match = base_;
            match.place = place;
            match.part = part;
            match.content = content;
            match.from = from;
            match.to = to;
            match.area = area;
            match.replaceable = base_.replaceable && canReplace(from, to);
            found_.push_back(std::move(match));
        });
    }
    static bool always(std::size_t, std::size_t) noexcept { return true; }
    static bool never(std::size_t, std::size_t) noexcept { return false; }

    template <typename Geometry>
    void look(const Geometry&) {}

    void look(const geo::Text& text) {
        add(TextPlace::Text, 0, text.content, text.boundingBox(), [&](std::size_t from, std::size_t to) {
            return !text.attribute && !touchesField(text, from, to);
        });
    }
    void look(const geo::Leader& leader) { add(TextPlace::Leader, 0, leader.text, leader.boundingBox(), always); }
    void look(const geo::Dimension& dimension) {
        if (dimension.text.empty()) {
            add(TextPlace::Dimension, 0, dimension.displayedText(), dimension.boundingBox(), never);
        } else {
            add(TextPlace::Dimension, 0, dimension.text, dimension.boundingBox(), always);
        }
    }
    void look(const geo::Table& table) {
        const auto shown = table.shownCells();
        const auto area = table.boundingBox();
        for (std::size_t i = 0; i < shown.size(); ++i) {
            const bool typed = shown[i] == table.cells[i] && table.fieldAt(i / table.columns.size(), i % table.columns.size()) == nullptr;
            add(TextPlace::TableCell, i, shown[i], area, [typed](std::size_t, std::size_t) { return typed; });
        }
    }
    void look(const model::Insert& insert) {
        if (!insert.block) {
            return;
        }
        const auto definitions = model::attributesOf(*insert.block);
        for (std::size_t i = 0; i < definitions.size(); ++i) {
            if (!definitions[i]->attribute->hidden) {
                add(TextPlace::Attribute, i, model::attributeValue(insert, *definitions[i]), insert.boundingBox(), always);
            }
        }
        lookInside(insert, [&insert](const geo::Vec2& point) { return insert.toDrawing(point); });
    }

    /// `toDrawing` takes points of the contents to the drawing.
    void lookInside(const model::Insert& insert, const std::function<geo::Vec2(const geo::Vec2&)>& toDrawing) {
        for (const auto& entity : insert.block->entities) {
            if (insert.block->hides(entity)) {
                continue;
            }
            if (const auto* text = std::get_if<geo::Text>(&entity.geometry); text != nullptr && !text->attribute) {
                geo::BoundingBox area;
                for (const auto& corner : text->corners()) {
                    area.expandToInclude(toDrawing(corner));
                }
                add(TextPlace::Block, 0, text->content, area, never);
            } else if (const auto* inner = std::get_if<model::Insert>(&entity.geometry); inner != nullptr && inner->block) {
                lookInside(*inner, [&](const geo::Vec2& point) { return toDrawing(inner->toDrawing(point)); });
            }
        }
    }

    const model::Document& document_;
    Finder finder_;
    std::optional<std::set<model::EntityId>> within_{};
    TextMatch base_{};
    std::vector<TextMatch> found_{};
};

void setContent(model::EntityGeometry& geometry, const TextMatch& match, std::string content) {
    if (auto* text = std::get_if<geo::Text>(&geometry)) {
        text->setContent(std::move(content));
    } else if (auto* leader = std::get_if<geo::Leader>(&geometry)) {
        leader->text = std::move(content);
    } else if (auto* dimension = std::get_if<geo::Dimension>(&geometry)) {
        dimension->text = std::move(content);
    } else if (auto* table = std::get_if<geo::Table>(&geometry)) {
        table->cells[match.part] = std::move(content);
    } else if (auto* insert = std::get_if<model::Insert>(&geometry)) {
        const auto tag = model::attributesOf(*insert->block)[match.part]->content;
        model::setAttributeValue(*insert, tag, std::move(content));
    }
}

} // namespace

bool matchesPattern(std::string_view text, std::string_view pattern) {
    const auto letters = lettersOf(text, false);
    const auto wanted = lettersOf(pattern, false);
    std::size_t at = 0;
    std::size_t next = 0;
    std::optional<std::size_t> star; // the last one passed, and where what follows it was tried
    std::size_t tried = 0;
    while (at < letters.size()) {
        if (next < wanted.size() && wanted[next].code == U'*') {
            star = next++;
            tried = at;
        } else if (next < wanted.size() && (wanted[next].code == U'?' || wanted[next].code == letters[at].code)) {
            ++next;
            ++at;
        } else if (star) {
            next = *star + 1;
            at = ++tried;
        } else {
            return false;
        }
    }
    return std::all_of(wanted.begin() + static_cast<std::ptrdiff_t>(next), wanted.end(), [](const Letter& l) { return l.code == U'*'; });
}

std::vector<TextMatch> findTexts(const model::Document& document, const TextQuery& query) {
    return query.text.empty() ? std::vector<TextMatch>{} : Search{document, query}.run();
}

std::unique_ptr<Command> replaceTexts(const model::Document& document, std::span<const TextMatch> matches, std::string_view with) {
    std::map<std::pair<model::EntityId, std::size_t>, std::vector<const TextMatch*>> places;
    for (const auto& match : matches) {
        if (match.replaceable) {
            places[{match.entity, match.part}].push_back(&match);
        }
    }
    std::map<model::EntityId, model::Entity> changed;
    for (auto& [place, its] : places) {
        const auto* entity = document.findEntity(place.first);
        if (entity == nullptr) {
            continue;
        }
        auto& after = changed.try_emplace(place.first, *entity).first->second;
        // From the end, so that the places before stay where they were. One at
        // a time, so that a formatted text can tell which letters are new.
        std::ranges::sort(its, std::greater{}, &TextMatch::from);
        std::string content = its.front()->content;
        for (const auto* match : its) {
            content.replace(match->from, match->to - match->from, with);
            setContent(after.geometry, *match, content);
        }
    }
    if (changed.empty()) {
        return nullptr;
    }
    std::vector<model::Entity> before;
    std::vector<model::Entity> after;
    for (auto& [id, entity] : changed) {
        before.push_back(*document.findEntity(id));
        after.push_back(std::move(entity));
    }
    return std::make_unique<ModifyEntitiesCommand>(std::move(before), std::move(after), "FIND");
}

} // namespace microcad::core::commands
