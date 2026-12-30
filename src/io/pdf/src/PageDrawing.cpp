#include <pongocad/io/pdf/PageDrawing.hpp>

#include "PageShapes.hpp"
#include "PdfObjects.hpp"

#include <algorithm>
#include <array>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace pongocad::io::pdf {

namespace geo = core::geometry;
using geo::Vec2;

namespace {

constexpr std::size_t kMostShapes = 300'000;
constexpr std::size_t kMostSides = 1'000'000;   ///< of one path
constexpr std::size_t kMostRepeated = 3'000'000; ///< words of forms drawn again: one may draw others many times
constexpr std::size_t kMostStates = 1'000;
constexpr int kDeepestForm = 12;
constexpr int kDeepestPages = 40;

struct Matrix {
    double a{1.0}, b{0.0}, c{0.0}, d{1.0}, e{0.0}, f{0.0};

    [[nodiscard]] Vec2 operator()(const Vec2& p) const noexcept { return {a * p.x + c * p.y + e, b * p.x + d * p.y + f}; }
    /// This one first, then `next`.
    [[nodiscard]] Matrix then(const Matrix& next) const noexcept {
        return {
            a * next.a + b * next.c, a * next.b + b * next.d,
            c * next.a + d * next.c, c * next.b + d * next.d,
            e * next.a + f * next.c + next.e, e * next.b + f * next.d + next.f
        };
    }
};

template <std::size_t Count>
std::optional<std::array<double, Count>> numbers(std::span<const Value> values) {
    if (values.size() < Count) {
        return std::nullopt;
    }
    std::array<double, Count> out{};
    std::ranges::transform(values.last(Count), out.begin(), [](const Value& value) { return value.number(); });
    return out;
}

template <std::size_t Count>
std::optional<std::array<double, Count>> numbersOf(const PdfFile& file, const Value& value) {
    const auto* list = value.as<Value::List>();
    if (list == nullptr || list->size() != Count) {
        return std::nullopt;
    }
    std::array<double, Count> out{};
    std::ranges::transform(*list, out.begin(), [&](const Value& item) { return file.follow(item).number(); });
    return out;
}

std::optional<Matrix> matrixOf(const std::optional<std::array<double, 6>>& n) {
    return n ? std::optional{Matrix{(*n)[0], (*n)[1], (*n)[2], (*n)[3], (*n)[4], (*n)[5]}} : std::nullopt;
}

geo::BoundingBox common(const geo::BoundingBox& a, const geo::BoundingBox& b) {
    return {{std::max(a.min.x, b.min.x), std::max(a.min.y, b.min.y)}, {std::min(a.max.x, b.max.x), std::min(a.max.y, b.max.y)}};
}

/// Layers of the file that are off when it is opened.
class Layers {
public:
    explicit Layers(const PdfFile& file) : file_{file} {
        const auto& all = file.get(file.catalog(), "OCProperties");
        const auto& usual = file.get(all, "D");
        const auto each = [&](const Value& list, auto act) {
            if (const auto* refs = list.as<Value::List>()) {
                for (const auto& item : *refs) {
                    if (const auto* ref = item.as<Ref>()) {
                        act(ref->number);
                    }
                }
            }
        };
        if (usual.at("BaseState").isName("OFF")) {
            each(file.get(all, "OCGs"), [&](int number) { off_.insert(number); });
            each(file.get(usual, "ON"), [&](int number) { off_.erase(number); });
        }
        each(file.get(usual, "OFF"), [&](int number) { off_.insert(number); });
    }

    /// `layer` as it is written: a layer, or a set of them that is seen with any of them.
    [[nodiscard]] bool isHidden(const Value& layer) const {
        const auto isOff = [&](const Value& value) { return value.as<Ref>() != nullptr && off_.contains(value.as<Ref>()->number); };
        const auto& set = file_.follow(layer).at("OCGs");
        if (const auto* members = file_.follow(set).as<Value::List>()) {
            return !members->empty() && std::ranges::all_of(*members, isOff);
        }
        return isOff(layer) || isOff(set);
    }

private:
    const PdfFile& file_;
    std::unordered_set<int> off_;
};

struct State {
    Matrix matrix;
    geo::BoundingBox seen;
};

/// Follows the drawing of a page and collects its lines.
class Drawer {
public:
    Drawer(PdfFile& file, std::vector<PageShape>& out) : file_{file}, layers_{file}, out_{out} {}

    /// `isAgain`: the same form was drawn before.
    void draw(std::string_view content, const Value& resources, State state, int depth, bool isAgain = false) {
        Lexer lexer{content};
        std::vector<State> kept;
        std::vector<bool> marks; // whether each marked part is hidden
        Value::List operands;
        // Forms begin with no path of their own.
        Path path;
        std::swap(path, path_);
        while (repeated_ < kMostRepeated && out_.size() < kMostShapes) {
            auto value = lexer.next();
            if (!value) {
                break;
            }
            repeated_ += isAgain ? 1 : 0;
            const auto* word = value->as<Keyword>();
            if (word == nullptr) {
                constexpr std::size_t kMostOperands = 64;
                if (operands.size() < kMostOperands) {
                    operands.push_back(std::move(*value));
                }
                continue;
            }
            const auto& name = word->text;
            if (name == "q" && kept.size() < kMostStates) {
                kept.push_back(state);
            } else if (name == "Q" && !kept.empty()) {
                state = kept.back();
                kept.pop_back();
            } else if (name == "cm") {
                if (const auto matrix = matrixOf(numbers<6>(operands))) {
                    state.matrix = matrix->then(state.matrix);
                }
            } else if (name == "BDC" || name == "BMC") {
                const bool isLayer = operands.size() >= 2 && operands[0].isName("OC") && operands[1].as<Name>() != nullptr;
                marks.push_back(isLayer && layers_.isHidden(file_.get(resources, "Properties").at(operands[1].as<Name>()->text)));
            } else if (name == "EMC" && !marks.empty()) {
                marks.pop_back();
            } else if (name == "Do" && !operands.empty() && operands.back().as<Name>() != nullptr) {
                if (!std::ranges::contains(marks, true)) {
                    drawForm(file_.get(resources, "XObject").at(operands.back().as<Name>()->text), resources, state, depth);
                }
            } else if (name == "ID") {
                skipPicture(lexer, content);
            } else if (!build(name, operands, state.matrix)) {
                paint(name, state, !std::ranges::contains(marks, true));
            }
            operands.clear();
        }
        std::swap(path, path_);
    }

private:
    struct Path {
        std::vector<SubPath> parts;
        Vec2 start{};
        Vec2 at{};
        std::size_t sides{0};
        bool clips{false}; ///< with the next painting
    };

    void add(const Side& side) {
        if (path_.parts.empty()) {
            path_.parts.emplace_back();
        }
        if (path_.sides < kMostSides) {
            path_.parts.back().push_back(side);
            ++path_.sides;
        }
        path_.at = side.end();
    }

    void lineTo(const Vec2& to) { add({.curved = false, .points = {path_.at, to}}); }

    void moveTo(const Vec2& to) {
        if (path_.parts.empty() || !path_.parts.back().empty()) {
            path_.parts.emplace_back();
        }
        path_.start = to;
        path_.at = to;
    }

    void close() {
        if (path_.at.distanceTo(path_.start) > 0.0) {
            lineTo(path_.start);
        }
    }

    /// Whether the operator belongs to building a path.
    bool build(const std::string& name, const Value::List& operands, const Matrix& matrix) {
        if (name == "m" || name == "l") {
            if (const auto n = numbers<2>(operands)) {
                const auto to = matrix({(*n)[0], (*n)[1]});
                name == "m" ? moveTo(to) : lineTo(to);
            }
        } else if (name == "c") {
            if (const auto n = numbers<6>(operands)) {
                add({.curved = true, .points = {path_.at, matrix({(*n)[0], (*n)[1]}), matrix({(*n)[2], (*n)[3]}), matrix({(*n)[4], (*n)[5]})}});
            }
        } else if (name == "v" || name == "y") {
            if (const auto n = numbers<4>(operands)) {
                const auto control = matrix({(*n)[0], (*n)[1]});
                const auto to = matrix({(*n)[2], (*n)[3]});
                add({.curved = true, .points = {path_.at, name == "v" ? path_.at : control, name == "v" ? control : to, to}});
            }
        } else if (name == "re") {
            if (const auto n = numbers<4>(operands)) {
                const auto [x, y, wide, high] = *n;
                moveTo(matrix({x, y}));
                lineTo(matrix({x + wide, y}));
                lineTo(matrix({x + wide, y + high}));
                lineTo(matrix({x, y + high}));
                close();
            }
        } else if (name == "h") {
            close();
        } else if (name == "W" || name == "W*") {
            path_.clips = true;
        } else {
            return false;
        }
        return true;
    }

    void paint(const std::string& name, State& state, bool shown) {
        static constexpr std::array<std::string_view, 10> kPaints{"S", "s", "f", "F", "f*", "B", "B*", "b", "b*", "n"};
        if (!std::ranges::contains(kPaints, name)) {
            return;
        }
        if (name != "n" && shown) {
            const bool closes = name == "s" || name[0] == 'b';
            const bool fills = name != "S" && name != "s";
            if (closes) {
                close();
            }
            for (auto& part : path_.parts) {
                if (fills && !part.empty() && part.front().start().distanceTo(part.back().end()) > 0.0) {
                    part.push_back({.curved = false, .points = {part.back().end(), part.front().start()}});
                }
                addShapes(part, state.seen, out_);
            }
        }
        if (path_.clips) { // nearly always a rectangle: the frame of a view
            geo::BoundingBox box;
            for (const auto& part : path_.parts) {
                for (const auto& side : part) {
                    box.expandToInclude(geo::BoundingBox::fromPoints(std::span{side.points}.first(side.curved ? 4 : 2)));
                }
            }
            state.seen = common(state.seen, box);
        }
        path_ = {};
    }

    void drawForm(const Value& ref, const Value& resources, State state, int depth) {
        const auto* form = file_.object(ref);
        if (form == nullptr || depth >= kDeepestForm || !form->value.at("Subtype").isName("Form") || layers_.isHidden(form->value.at("OC"))) {
            return;
        }
        const int number = ref.as<Ref>()->number;
        if (std::ranges::contains(open_, number)) { // it would draw itself
            return;
        }
        auto content = forms_.find(number);
        const bool isAgain = content != forms_.end();
        if (!isAgain) {
            content = forms_.emplace(number, file_.unpacked(*form)).first;
        }
        if (const auto matrix = matrixOf(numbersOf<6>(file_, file_.get(form->value, "Matrix")))) {
            state.matrix = matrix->then(state.matrix);
        }
        if (const auto box = numbersOf<4>(file_, file_.get(form->value, "BBox"))) {
            const auto [x1, y1, x2, y2] = *box;
            const std::array corners{state.matrix({x1, y1}), state.matrix({x2, y1}), state.matrix({x2, y2}), state.matrix({x1, y2})};
            state.seen = common(state.seen, geo::BoundingBox::fromPoints(corners));
        }
        const auto& own = file_.get(form->value, "Resources");
        open_.push_back(number);
        draw(content->second, own.as<Value::Dictionary>() != nullptr ? own : resources, state, depth + 1, isAgain);
        open_.pop_back();
    }

    /// The bytes of a small picture written among the operators.
    static void skipPicture(Lexer& lexer, std::string_view content) {
        const auto isBreak = [&](std::size_t at) { return at >= content.size() || std::string_view{" \n\r\t"}.contains(content[at]); };
        auto at = lexer.position();
        while ((at = content.find("EI", at)) != std::string_view::npos && !(isBreak(at - 1) && isBreak(at + 2))) {
            at += 2;
        }
        lexer.moveTo(at == std::string_view::npos ? content.size() : at + 2);
    }

    PdfFile& file_;
    Layers layers_;
    std::vector<PageShape>& out_;
    std::unordered_map<int, std::string> forms_; ///< stays where it is while others are added
    Path path_;
    std::vector<int> open_; ///< forms being drawn, one in another
    std::size_t repeated_{0};
};

/// What a page may take from the ones above it in the tree.
struct Page {
    Value own;
    Value resources;
    Value paper;
    Value cut;
    Value turn;
};

class PageFinder {
public:
    PageFinder(const PdfFile& file, int page) : file_{file}, left_{page} {}

    std::optional<Page> find(const Value& node, Page above, int depth) {
        if (const auto* ref = node.as<Ref>(); depth > kDeepestPages || (ref != nullptr && !been_.insert(ref->number).second)) {
            return std::nullopt;
        }
        above.own = file_.follow(node);
        const auto take = [&](Value& into, std::string_view key) {
            if (const auto& value = file_.get(above.own, key); value.as<std::monostate>() == nullptr) {
                into = value;
            }
        };
        take(above.resources, "Resources");
        take(above.paper, "MediaBox");
        take(above.cut, "CropBox");
        take(above.turn, "Rotate");
        const auto* kids = file_.get(above.own, "Kids").as<Value::List>();
        if (kids == nullptr) {
            return above.own.as<Value::Dictionary>() != nullptr && --left_ == 0 ? std::optional{std::move(above)} : std::nullopt;
        }
        for (const auto& kid : *kids) {
            if (auto found = find(kid, above, depth + 1)) {
                return found;
            }
        }
        return std::nullopt;
    }

private:
    const PdfFile& file_;
    int left_;
    std::unordered_set<int> been_;
};

std::optional<geo::BoundingBox> boxOf(const PdfFile& file, const Value& value) {
    const auto n = numbersOf<4>(file, value);
    if (!n) {
        return std::nullopt;
    }
    const auto box = geo::BoundingBox::fromTwoPoints({(*n)[0], (*n)[1]}, {(*n)[2], (*n)[3]});
    return box.width() > 0.0 && box.height() > 0.0 ? std::optional{box} : std::nullopt;
}

/// The part of the paper that is seen.
geo::BoundingBox seenPart(const PdfFile& file, const Page& page) {
    constexpr geo::BoundingBox kLetter{{0.0, 0.0}, {612.0, 792.0}};
    const auto paper = boxOf(file, page.paper).value_or(kLetter);
    const auto cut = common(paper, boxOf(file, page.cut).value_or(paper));
    return cut.width() > 0.0 && cut.height() > 0.0 ? cut : paper;
}

/// Puts the lower left corner of the page, turned as it is seen, at 0,0.
Matrix upright(const geo::BoundingBox& box, int turn) {
    switch (((turn / 90) % 4 + 4) % 4) {
        case 1: return {0.0, -1.0, 1.0, 0.0, -box.min.y, box.max.x};
        case 2: return {-1.0, 0.0, 0.0, -1.0, box.max.x, box.max.y};
        case 3: return {0.0, 1.0, -1.0, 0.0, box.max.y, -box.min.x};
        default: return {1.0, 0.0, 0.0, 1.0, -box.min.x, -box.min.y};
    }
}

std::string contentOf(PdfFile& file, const Value& page) {
    std::string out;
    const auto add = [&](const Value& ref) {
        if (const auto* stream = file.object(ref)) {
            out += file.unpacked(*stream);
            out += '\n';
        }
    };
    const auto& contents = page.at("Contents");
    if (const auto* parts = file.follow(contents).as<Value::List>()) {
        std::ranges::for_each(*parts, add);
    } else {
        add(contents);
    }
    return out;
}

} // namespace

std::optional<PageDrawing> readPageDrawing(std::string_view content, int page) {
    PdfFile file{content};
    const auto found = page >= 1 ? PageFinder{file, page}.find(file.catalog().at("Pages"), {}, 0) : std::nullopt;
    if (!found) {
        return std::nullopt;
    }
    const auto seen = seenPart(file, *found);
    const auto matrix = upright(seen, file.follow(found->turn).integer());
    const std::array corners{matrix(seen.min), matrix(seen.max)};
    const auto box = geo::BoundingBox::fromPoints(corners);
    PageDrawing out{box.width(), box.height(), {}};
    Drawer{file, out.shapes}.draw(contentOf(file, found->own), found->resources, {matrix, box}, 0);
    return out;
}

} // namespace pongocad::io::pdf
