// BPARAMETER and BACTION: lengths that each insert of a block can have of its
// own, made while the block is edited.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/BlockCommands.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/BlockLengths.hpp>

#include <algorithm>
#include <limits>
#include <string>
#include <string_view>
#include <utility>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// "Length 1", or the first number that is free.
std::string freeName(const model::BlockLengths& lengths) {
    for (std::size_t i = 1;; ++i) {
        auto name = msg("Length {}", i).shown();
        if (!std::ranges::contains(lengths, name, &model::BlockLength::name)) {
            return name;
        }
    }
}

std::string_view trimmed(std::string_view text) {
    const auto first = text.find_first_not_of(" \t");
    return first == std::string_view::npos ? std::string_view{} : text.substr(first, text.find_last_not_of(" \t") - first + 1);
}

/// BPARAMETER: two points, then the name.
class BlockLengthTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::BlockLength; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return points_.size() < 2; }
    [[nodiscard]] bool wantsText() const noexcept override { return points_.size() == 2; }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return points_.size() == 1 ? lastPoint() : std::nullopt;
    }
    [[nodiscard]] bool treatsPairAsRelative() const noexcept override { return points_.size() == 1; }

    void start(ToolHost& host) override {
        if (host.document().blockLengths() == nullptr) {
            host.prompt("BPARAMETER Works while a block is edited: open one with BEDIT.");
            markFinished();
            return;
        }
        host.prompt("BPARAMETER Specify the point the length starts from:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.empty()) {
            points_.push_back(point);
            host.prompt("BPARAMETER Specify the end that will be pulled:");
        } else if (points_.size() == 1) {
            if (geo::areClose(points_[0], point)) {
                host.prompt("BPARAMETER The length cannot be zero. Specify the end that will be pulled:");
                return;
            }
            points_.push_back(point);
            askForName(host);
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (points_.size() != 1 || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(points_[0], cursor, value));
        return true;
    }

    void onText(ToolHost& host, std::string_view line) override {
        auto lengths = *host.document().blockLengths();
        const auto typed = trimmed(line);
        std::string name = typed.empty() ? freeName(lengths) : std::string{typed};
        if (std::ranges::contains(lengths, name, &model::BlockLength::name)) {
            host.prompt(msg("BPARAMETER There already is “{}”.", name));
            askForName(host);
            return;
        }
        lengths.push_back({name, points_[0], points_[1]});
        host.execute(std::make_unique<core::commands::SetBlockLengthsCommand>(std::move(lengths), "BPARAMETER"));
        host.prompt(msg("BPARAMETER “{}” added. Choose with BACTION what it stretches.", name));
        markFinished();
    }

    void finish(ToolHost& host) override {
        if (wantsText()) {
            onText(host, {});
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (!points_.empty()) {
            const auto end = points_.size() > 1 ? points_[1] : target;
            out.shapes.push_back({geo::LineSegment{points_[0], end}, PreviewStyle::Rubber});
            if (points_.size() == 1) {
                addPolarFields(out, document, points_[0], target);
            }
        }
        return out;
    }

private:
    static void askForName(ToolHost& host) {
        host.prompt(msg("BPARAMETER Specify the name <{}>:", freeName(*host.document().blockLengths())));
    }
};

/// BACTION: the length, a frame around what moves with its end, and its share.
class BlockStretchTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::BlockStretch; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        const auto* lengths = host.document().blockLengths();
        if (lengths == nullptr) {
            host.prompt("BACTION Works while a block is edited: open one with BEDIT.");
            markFinished();
        } else if (lengths->empty()) {
            host.prompt("BACTION The block has no length yet: add one with BPARAMETER.");
            markFinished();
        } else if (lengths->size() == 1) {
            choose(host, 0);
        } else {
            host.prompt("BACTION Click the length that stretches:");
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (stage_) {
            case Stage::Length:
                choose(host, nearest(*host.document().blockLengths(), point));
                break;
            case Stage::FirstCorner:
                points_.push_back(point);
                stage_ = Stage::SecondCorner;
                host.prompt("BACTION Specify the opposite corner:");
                break;
            case Stage::SecondCorner: {
                frame_ = geo::BoundingBox::fromTwoPoints(points_.front(), point);
                const auto objects = host.document().queryEntities(frame_);
                if (std::ranges::none_of(objects, [&](const auto* e) { return model::stretchGeometry(e->geometry, frame_, {}).has_value(); })) {
                    points_.clear();
                    stage_ = Stage::FirstCorner;
                    host.prompt("BACTION There is no point of an object in the frame. Specify the first corner:");
                    return;
                }
                stage_ = Stage::Factor;
                host.prompt("BACTION Specify the share of the change they move by, 0.5 keeps the middle <1>:");
                break;
            }
            case Stage::Factor:
                break;
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (stage_ != Stage::Factor) {
            return false;
        }
        if (geo::isZero(value)) {
            host.prompt("BACTION The share cannot be zero:");
            return true;
        }
        add(host, value);
        return true;
    }

    [[nodiscard]] NumberKind numberKind() const noexcept override { return NumberKind::Length; }

    void finish(ToolHost& host) override {
        if (stage_ == Stage::Factor) {
            add(host, 1.0);
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto* lengths = document.blockLengths();
        if (lengths == nullptr || lengths->empty()) {
            return out;
        }
        const auto at = stage_ == Stage::Length ? nearest(*lengths, target) : length_;
        if (at < lengths->size()) {
            out.shapes.push_back({geo::LineSegment{(*lengths)[at].start, (*lengths)[at].end}, PreviewStyle::Rubber});
        }
        if (stage_ == Stage::SecondCorner) {
            addFrame(out, geo::BoundingBox::fromTwoPoints(points_.front(), target));
        } else if (stage_ == Stage::Factor) {
            addFrame(out, frame_);
        }
        return out;
    }

private:
    enum class Stage { Length, FirstCorner, SecondCorner, Factor };

    static std::size_t nearest(const model::BlockLengths& lengths, const geo::Vec2& point) {
        std::size_t best = 0;
        double distance = std::numeric_limits<double>::infinity();
        for (std::size_t i = 0; i < lengths.size(); ++i) {
            const double d = geo::LineSegment{lengths[i].start, lengths[i].end}.distanceToPoint(point);
            if (d < distance) {
                distance = d;
                best = i;
            }
        }
        return best;
    }

    void choose(ToolHost& host, std::size_t at) {
        length_ = at;
        stage_ = Stage::FirstCorner;
        host.prompt(msg(
            "BACTION “{}”: specify the first corner of a frame around the points that move:", (*host.document().blockLengths())[at].name
        ));
    }

    void add(ToolHost& host, double factor) {
        auto lengths = *host.document().blockLengths();
        if (length_ >= lengths.size()) { // undone meanwhile
            Tool::finish(host);
            return;
        }
        auto& length = lengths[length_];
        length.stretches.push_back({frame_, factor, false});
        length.settle();
        const auto name = length.name;
        host.execute(std::make_unique<core::commands::SetBlockLengthsCommand>(std::move(lengths), "BACTION"));
        host.prompt(msg("BACTION What is in the frame moves with “{}”.", name));
        markFinished();
    }

    Stage stage_{Stage::Length};
    std::size_t length_{0};
    geo::BoundingBox frame_{};
};

} // namespace

std::unique_ptr<Tool> makeBlockLengthTool() {
    return std::make_unique<BlockLengthTool>();
}

std::unique_ptr<Tool> makeBlockStretchTool() {
    return std::make_unique<BlockStretchTool>();
}

} // namespace microcad::tools::detail
