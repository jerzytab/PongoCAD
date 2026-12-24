// Tools that create new geometry: LINE, PLINE, RECTANG, POLYGON, CIRCLE,
// ARC, POINT, ELLIPSE, ELA, SPLINE.

#include "BuiltinTools.hpp"

#include <microcad/core/snap/TouchingCircle.hpp>
#include <microcad/core/commands/Command.hpp>
#include <microcad/core/commands/LineText.hpp>
#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/commands/Signs.hpp>
#include <microcad/core/commands/WidePipes.hpp>
#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/geometry/Spline.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/geometry/WidePolyline.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <memory>
#include <array>
#include <numbers>
#include <optional>
#include <string>
#include <utility>

namespace microcad::tools::detail {

namespace geo = core::geometry;

geo::Vec2 pointTowards(const geo::Vec2& base, const geo::Vec2& cursor, double distance) noexcept {
    auto dir = (cursor - base).normalized();
    if (geo::isZero(dir.lengthSquared())) {
        dir = geo::Vec2{1.0, 0.0};
    }
    return base + dir * distance;
}

void addPolarFields(
    ToolPreview& out, const core::model::Document& document, const geo::Vec2& base, const geo::Vec2& target
) {
    out.fieldBase = base;
    out.labels.push_back({
        geo::midpoint(base, target), 10.0, -24.0, shownLength(document, base.distanceTo(target)), true, PreviewField::Length
    });
    out.labels.push_back({
        target, 18.0, -24.0, core::model::formatDirection(document, (target - base).angle().radians()), false,
        PreviewField::Angle
    });
}

namespace {

void addEntity(ToolHost& host, core::model::EntityGeometry geometry, const char* description) {
    host.execute(std::make_unique<core::commands::AddEntityCommand>(std::move(geometry), description));
}

geo::Polyline polylineThrough(std::span<const geo::Vec2> points, bool closed) {
    geo::Polyline poly;
    poly.closed = closed;
    poly.vertices.reserve(points.size());
    for (const auto& pt : points) {
        poly.vertices.emplace_back(pt, 0.0);
    }
    return poly;
}

/// Shared ending of the one-shot tools (rectangle, circle, ...).
class SingleShotTool : public Tool {
protected:
    void done(ToolHost& host) {
        host.prompt("Command:");
        markFinished();
    }
};

class LineTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Line; }
    [[nodiscard]] TouchUse touchUse() const noexcept override { return points_.empty() ? TouchUse::LineEnd : TouchUse::None; }

    void onTouch(ToolHost& host, const core::snap::Touch& touch) override {
        if (first_) {
            drawFromTouch(host, touch);
        } else {
            first_ = touch;
            ask(host);
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (first_) {
            drawFromTouch(host, point);
            return;
        }
        std::optional<core::model::EntityId> segment;
        if (const auto last = lastPoint(); last && !geo::areClose(*last, point)) {
            addEntity(host, geo::LineSegment{*last, point}, "LINE");
            segment = host.document().entities().back().id;
        }
        points_.push_back(point);
        segments_.push_back(segment);
        ask(host);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword == "C" && points_.size() >= 3) {
            onPoint(host, points_.front());
            finish(host);
            return true;
        }
        if (keyword == "U" && first_) {
            first_.reset();
            ask(host);
            return true;
        }
        if (keyword != "U" || points_.empty()) {
            return false;
        }
        // Gone already when the user took it back with Ctrl+Z.
        const auto& entities = host.document().entities();
        if (const auto segment = segments_.back(); segment && !entities.empty() && entities.back().id == *segment) {
            host.undoLast();
        }
        points_.pop_back();
        segments_.pop_back();
        ask(host);
        return true;
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        const auto last = lastPoint();
        if (!last || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(*last, cursor, value));
        return true;
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (first_) {
            if (const auto line = pointedTouch() ? touchingLine(*first_, *pointedTouch()) : touchingLine(*first_, target)) {
                out.shapes.push_back(PreviewShape{*line, PreviewStyle::Rubber});
            }
            return out;
        }
        const auto last = lastPoint();
        if (!last) {
            return out;
        }
        out.shapes.push_back(PreviewShape{geo::LineSegment{*last, target}, PreviewStyle::Rubber});
        addPolarFields(out, document, *last, target);

        return out;
    }

private:
    /// The first line, now that both of its ends can be found.
    void drawFromTouch(ToolHost& host, const std::variant<geo::Vec2, core::snap::Touch>& to) {
        const auto line = touchingLine(*first_, to);
        if (!line) {
            host.prompt("LINE There is no such line from the chosen object.");
            return;
        }
        first_.reset();
        onPoint(host, line->start);
        onPoint(host, line->end);
    }

    void ask(ToolHost& host) const {
        host.prompt(
            points_.empty() && !first_ ? "LINE Specify the first point:"
            : points_.size() < 3 ? "LINE Specify the next point or [Undo (U)]:"
                                  : "LINE Specify the next point or [Close (C)/Undo (U)]:"
        );
    }

    std::optional<core::snap::Touch> first_{}; ///< instead of the first point
    std::vector<std::optional<core::model::EntityId>> segments_{}; ///< drawn to each of the points
};

class PolylineTool : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Polyline; }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (asked_ != Asked::Point) {
            askNext(host);
            return;
        }
        if (points_.empty() && canBeWide()) {
            start_ = end_ = host.settings().polylineWidth;
        }
        if (!points_.empty()) {
            widths_.emplace_back(start_, end_);
            start_ = end_; // a tapered segment is one; the next goes on from its end
        }
        points_.push_back(point);
        askNext(host);
    }

    [[nodiscard]] bool acquiresPoints() const noexcept override { return asked_ == Asked::Point; }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (asked_ != Asked::Point) {
            return takeWidth(host, value);
        }
        const auto last = lastPoint();
        if (!last || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(*last, cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (asked_ != Asked::Point) {
            return false;
        }
        if (keyword == "W" && canBeWide() && !points_.empty()) {
            asked_ = Asked::StartWidth;
            askNext(host);
            return true;
        }
        if (keyword != "C" || points_.size() < 3) {
            return false;
        }
        place(host, drawn(true));
        return true;
    }

    void finish(ToolHost& host) override {
        if (asked_ != Asked::Point) {
            takeWidth(host, asked_ == Asked::StartWidth ? start_ : end_);
            return;
        }
        if (points_.size() < 2) {
            Tool::finish(host);
            return;
        }
        place(host, drawn(false));
    }

    /// Esc keeps what was drawn so far, like Enter.
    void cancel(ToolHost& host) override {
        asked_ = Asked::Point;
        if (points_.size() >= 2) {
            finish(host);
        } else {
            Tool::cancel(host);
        }
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto last = lastPoint();
        if (!last) {
            return out;
        }
        auto line = drawn(false);
        if (asked_ == Asked::Point) {
            line.vertices.emplace_back(target);
        }
        if (geo::isWide(line)) {
            out.shapes.push_back(PreviewShape{std::move(line), PreviewStyle::Rubber});
        } else {
            for (std::size_t i = 0; i + 1 < line.vertices.size(); ++i) {
                out.shapes.push_back(
                    PreviewShape{geo::LineSegment{line.vertices[i].position, line.vertices[i + 1].position}, PreviewStyle::Rubber}
                );
            }
        }
        if (asked_ == Asked::Point) {
            addPolarFields(out, document, *last, target);
        }
        return out;
    }

protected:
    /// Signs have looks of their own.
    [[nodiscard]] virtual bool canBeWide() const noexcept { return true; }

    virtual void place(ToolHost& host, geo::Polyline line) {
        const bool closed = line.closed;
        addEntity(host, std::move(line), "PLINE");
        host.prompt(closed ? "Command: <PLINE closed>" : "Command: <PLINE finished>");
        markFinished();
    }

private:
    enum class Asked { Point, StartWidth, EndWidth };

    /// The last vertex has the width of the segment to come.
    [[nodiscard]] geo::Polyline drawn(bool closed) const {
        auto line = polylineThrough(points_, closed);
        for (std::size_t i = 0; i < line.vertices.size(); ++i) {
            const auto [start, end] = i < widths_.size() ? widths_[i] : std::pair{start_, end_};
            line.vertices[i].startWidth = start;
            line.vertices[i].endWidth = end;
        }
        return line;
    }

    bool takeWidth(ToolHost& host, double value) {
        if (value < 0.0) {
            return false;
        }
        if (asked_ == Asked::StartWidth) {
            start_ = end_ = value; // offered as the end
            asked_ = Asked::EndWidth;
        } else {
            end_ = value;
            host.settings().polylineWidth = value;
            asked_ = Asked::Point;
        }
        askNext(host);
        return true;
    }

    void askNext(ToolHost& host) const {
        if (asked_ == Asked::StartWidth) {
            host.prompt(msg("PLINE Type the width at the start of the segment <{}>:", shownLength(host.document(), start_)));
        } else if (asked_ == Asked::EndWidth) {
            host.prompt(msg("PLINE Type the width at the end of the segment <{}>:", shownLength(host.document(), end_)));
        } else if (!canBeWide()) {
            host.prompt("Specify the next point or [Close (C)/Finish (Enter)]:");
        } else if (start_ > 0.0 || end_ > 0.0) {
            host.prompt(msg(
                "PLINE Width {}. Specify the next point or [Width (W)/Close (C)/Finish (Enter)]:", shownLength(host.document(), end_)
            ));
        } else {
            host.prompt("PLINE Specify the next point or [Width (W)/Close (C)/Finish (Enter)]:");
        }
    }

    Asked asked_{Asked::Point};
    double start_{0.0}; ///< width of the segment to come
    double end_{0.0};
    std::vector<std::pair<double, double>> widths_; ///< of the segments drawn
};

/// Draws lines or outlines that look like a sign of the Library, one after another.
class SignTool final : public PolylineTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::DrawSign; }
    [[nodiscard]] bool wantsText() const noexcept override { return typing_ != Typing::Nothing; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return typing_ == Typing::Nothing; }

    void start(ToolHost& host) override {
        source_ = host.settings().insertSource;
        const auto block = source_ ? core::commands::signBlock(*source_->drawing) : nullptr;
        if (!block) {
            markFinished();
            return;
        }
        outline_ = block->traits.sign != core::model::SignKind::Line;
        ask(host, *block);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (typing_ == Typing::Nothing) {
            PolylineTool::onPoint(host, point);
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        const auto text = core::commands::signTextOf(*source_->drawing);
        if (points_.empty() && text && keyword == "L") {
            typing_ = Typing::Text;
            host.prompt(msg("SIGN Type the label <{}>:", *text));
            return true;
        }
        if (points_.empty() && takesSize() && keyword == "D") {
            typing_ = Typing::Size;
            host.prompt("SIGN Type the diameter in millimetres or the height/width of the channel, 0 removes it <no change>:");
            return true;
        }
        return PolylineTool::onKeyword(host, keyword);
    }

    /// The signs that follow get this text as well.
    void onText(ToolHost& host, std::string_view line) override {
        const std::string text{line.substr(std::min(line.find_first_not_of(' '), line.size()))};
        if (typing_ == Typing::Size) {
            onSize(host, text);
            return;
        }
        if (!text.empty() && !core::commands::isValidLineText(text)) {
            host.prompt("SIGN The label can have at most 100 characters. Type the label:");
            return;
        }
        if (!text.empty()) {
            setText(text);
        }
        typing_ = Typing::Nothing;
        ask(host, *core::commands::signBlock(*source_->drawing));
    }

    void finish(ToolHost& host) override {
        if (typing_ != Typing::Nothing) {
            onText(host, {}); // no change
        } else if (outline_ && points_.size() == 2) {
            host.prompt("SIGN An outline needs at least three points. Specify the next point:");
        } else if (outline_ && points_.size() > 2) {
            place(host, polylineThrough(points_, true));
        } else {
            PolylineTool::finish(host);
        }
    }

    void cancel(ToolHost& host) override {
        typing_ = Typing::Nothing;
        if (outline_ && points_.size() == 2) {
            points_.clear();
        }
        PolylineTool::cancel(host);
        markFinished();
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> selection,
        const geo::Vec2& target
    ) const override {
        auto out = PolylineTool::preview(document, selection, target);
        if (outline_ && points_.size() > 1) {
            out.shapes.push_back(PreviewShape{geo::LineSegment{target, points_.front()}, PreviewStyle::Guide});
        }
        if (isWide() && !points_.empty()) {
            auto path = points_;
            path.push_back(target);
            for (auto& edge : core::commands::pipeEdges(polylineThrough(path, false), width_)) {
                out.shapes.push_back(PreviewShape{std::move(edge), PreviewStyle::Rubber});
            }
        }
        return out;
    }

private:
    [[nodiscard]] bool canBeWide() const noexcept override { return false; }

    void place(ToolHost& host, geo::Polyline line) override {
        auto objects = isWide()
            ? core::commands::widePipeAlong(*source_->drawing, line, width_, source_->scale, host.document())
            : core::commands::signAlong(*source_->drawing, line, source_->scale, host.document());
        if (!objects) {
            host.prompt(msg("SIGN {}", Message::ofProgram(objects.error())));
        } else {
            host.execute(std::make_unique<core::commands::PasteCommand>(
                std::make_shared<const core::model::Document>(std::move(*objects)), geo::Vec2{}, "ZNAK"
            ));
        }
        points_.clear(); // signs come in numbers; Enter ends
        ask(host, *core::commands::signBlock(*source_->drawing));
    }

    void setText(const std::string& text) {
        source_->drawing = std::make_shared<const core::model::Document>(core::commands::signWithText(*source_->drawing, text));
    }

    [[nodiscard]] bool takesSize() const {
        return source_->unitMillimetres > 0.0 && core::commands::widePipeFrom(*source_->drawing);
    }

    /// Drawn by its edges and not by its axis?
    [[nodiscard]] bool isWide() const {
        return width_ > 0.0 && width_ >= *core::commands::widePipeFrom(*source_->drawing) * source_->scale - geo::kDefaultEps;
    }

    /// The pipes that follow are this wide.
    void onSize(ToolHost& host, const std::string& line) {
        if (!line.empty()) {
            const auto size = core::commands::parsePipeSize(line);
            const auto text = size ? core::commands::withPipeSize(*core::commands::signTextOf(*source_->drawing), *size) : std::string{};
            if (!core::commands::isValidLineText(text)) {
                host.prompt("SIGN Enter a whole number such as 1000, or two such as 800/1200:");
                return;
            }
            setText(text);
            width_ = size->width / source_->unitMillimetres;
            if (width_ > 0.0) {
                host.prompt(isWide() ? "SIGN Both edges of the pipe will be drawn." :
                    "SIGN At this map scale the axis of the pipe will be drawn.");
            }
        }
        typing_ = Typing::Nothing;
        ask(host, *core::commands::signBlock(*source_->drawing));
    }

    void ask(ToolHost& host, const core::model::BlockDefinition& block) const {
        host.prompt(msg(
            "SIGN \"{}\": specify the start point of the {}{} <done>:", block.name, outline_ ? "outline (Enter closes it)" : "line",
            takesSize() ? " or [Label (L)/Diameter (D)]" : core::commands::signTextOf(*source_->drawing) ? " or [Label (L)]" : ""
        ));
    }

    std::optional<InsertSource> source_;
    bool outline_{false};
    enum class Typing { Nothing, Text, Size };
    Typing typing_{Typing::Nothing};
    double width_{0.0}; ///< of a pipe, in drawing units; 0: not given
};

class SplineTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Spline; }

    void start(ToolHost& host) override {
        byFit_ = host.settings().splineByFit;
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (const auto last = lastPoint(); !last || !geo::areClose(*last, point)) {
            points_.push_back(point);
        }
        ask(host);
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        const auto last = lastPoint();
        if (!last || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(*last, cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword == "F" || keyword == "V") {
            byFit_ = keyword == "F";
            host.settings().splineByFit = byFit_;
            ask(host);
            return true;
        }
        if (keyword == "U" && !points_.empty()) {
            points_.pop_back();
            ask(host);
            return true;
        }
        if (keyword == "C") {
            if (auto spline = through(points_, true)) {
                add(host, std::move(*spline));
                return true;
            }
        }
        return false;
    }

    void finish(ToolHost& host) override {
        if (auto spline = through(points_, false)) {
            add(host, std::move(*spline));
        } else {
            Tool::finish(host);
        }
    }

    /// Esc keeps what was drawn so far, like Enter.
    void cancel(ToolHost& host) override {
        if (points_.size() >= 2) {
            finish(host);
        } else {
            Tool::cancel(host);
        }
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        auto points = points_;
        points.push_back(target);
        if (auto spline = through(points, false)) {
            out.shapes.push_back(PreviewShape{std::move(*spline), PreviewStyle::Rubber});
        }
        if (!byFit_) {
            out.shapes.push_back(PreviewShape{polylineThrough(points, false), PreviewStyle::Guide});
        }
        return out;
    }

private:
    [[nodiscard]] std::optional<geo::Spline> through(std::span<const geo::Vec2> points, bool closed) const {
        return byFit_ ? geo::Spline::throughPoints(points, closed) : geo::Spline::fromControls(points, closed);
    }

    void add(ToolHost& host, geo::Spline spline) {
        addEntity(host, std::move(spline), "SPLINE");
        host.prompt("Command:");
        markFinished();
    }

    void ask(ToolHost& host) const {
        const char* which = byFit_ ? "fit point" : "control vertex";
        const char* method = byFit_ ? "Control vertices (V)" : "Fit (F)";
        if (points_.empty()) {
            host.prompt(msg("SPLINE Specify the first {} or [{}]:", which, method));
        } else {
            host.prompt(msg(
                "SPLINE Specify the next {} or [{}Undo (U)/{}] [Enter = done]:", which, points_.size() >= 3 ? "Close (C)/" : "", method
            ));
        }
    }

    bool byFit_{true};
};

class RectangleTool final : public SingleShotTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Rectangle; }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.empty()) {
            points_.push_back(point);
            host.prompt("Specify the other corner or type the size [width,height]:");
            return;
        }
        const auto cornerA = points_.front();
        if (!geo::areClose(cornerA, point)) {
            addEntity(host, host.document().ucs().rectangle(cornerA, point), "RECTANG");
        }
        done(host);
    }

    /// "w,h" after the first corner means the opposite corner's offset.
    [[nodiscard]] bool treatsPairAsRelative() const noexcept override { return !points_.empty(); }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        const auto ucs = document.ucs();
        const auto base = points_.front();
        out.fieldBase = base;
        out.shapes.push_back(PreviewShape{ucs.rectangle(base, target), PreviewStyle::Rubber});
        addGuide(out, base, target);
        const auto p1 = ucs.fromWorld(base);
        const auto p2 = ucs.fromWorld(target);
        out.labels.push_back(PreviewLabel{
            ucs.toWorld({(p1.x + p2.x) * 0.5, std::max(p1.y, p2.y)}),
            -28.0, -24.0, shownLength(document, std::abs(p2.x - p1.x)), true, PreviewField::Width
        });
        out.labels.push_back(PreviewLabel{
            ucs.toWorld({std::max(p1.x, p2.x), (p1.y + p2.y) * 0.5}),
            8.0, -10.0, shownLength(document, std::abs(p2.y - p1.y)), false, PreviewField::Height
        });
        return out;
    }
};

/// By the centre and a circle, or by one edge.
class PolygonTool final : public SingleShotTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Polygon; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return stage_ != Stage::Sides && stage_ != Stage::Kind; }

    void start(ToolHost& host) override { ask(host, Stage::Sides); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (stage_) {
            case Stage::Sides:
            case Stage::Kind:
                ask(host, stage_);
                break;
            case Stage::Centre:
                points_.push_back(point);
                ask(host, Stage::Kind);
                break;
            case Stage::EdgeStart:
                points_.push_back(point);
                ask(host, Stage::EdgeEnd);
                break;
            case Stage::Radius:
            case Stage::EdgeEnd:
                if (const auto polygon = polygonTo(point)) {
                    commit(host, *polygon);
                } else {
                    ask(host, stage_);
                }
                break;
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (stage_ == Stage::Sides) {
            if (value < kFewestSides || value > kMostSides || value != std::floor(value)) {
                host.prompt(msg("POLYGON Enter a whole number from {} to {}.", kFewestSides, kMostSides));
                ask(host, stage_);
                return true;
            }
            sides_ = host.settings().polygonSides = static_cast<int>(value);
            ask(host, Stage::Centre);
            return true;
        }
        if ((stage_ != Stage::Radius && stage_ != Stage::EdgeEnd) || value <= geo::kDefaultEps) {
            return false;
        }
        if (stage_ == Stage::EdgeEnd) {
            onPoint(host, pointTowards(points_.front(), cursor, value));
            return true;
        }
        // As in AutoCAD, a typed radius puts the polygon on a level edge.
        const auto down = host.document().ucs().directionToWorld({0.0, -1.0}).angle();
        commit(host, around(points_.front(), value, geo::Angle::fromRadians(down.radians() + geo::kPi / sides_)));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ == Stage::Centre && keyword == "E") {
            ask(host, Stage::EdgeStart);
            return true;
        }
        if (stage_ == Stage::Kind && (keyword == "I" || keyword == "C")) {
            inscribed_ = host.settings().polygonInscribed = keyword == "I";
            ask(host, Stage::Radius);
            return true;
        }
        return false;
    }

    /// Enter takes the value offered.
    void finish(ToolHost& host) override {
        if (stage_ == Stage::Sides) {
            onNumber(host, host.settings().polygonSides, {});
        } else if (stage_ == Stage::Kind) {
            onKeyword(host, host.settings().polygonInscribed ? "I" : "C");
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto polygon = polygonTo(target);
        if (!polygon) {
            return out;
        }
        const auto first = points_.front();
        const std::string length = shownLength(document, first.distanceTo(target));
        out.shapes.push_back(PreviewShape{*polygon, PreviewStyle::Rubber});
        if (stage_ == Stage::Radius) {
            addGuide(out, first, target);
        }
        out.labels.push_back(PreviewLabel{geo::midpoint(first, target), 8.0, -22.0, stage_ == Stage::Radius ? "R = " + length : length, true});
        return out;
    }

private:
    enum class Stage { Sides, Centre, Kind, Radius, EdgeStart, EdgeEnd };

    static constexpr int kFewestSides = 3;
    static constexpr int kMostSides = 1024;

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        switch (stage) {
            case Stage::Sides:
                host.prompt(msg("POLYGON Enter the number of sides <{}>:", host.settings().polygonSides));
                break;
            case Stage::Centre:
                host.prompt("POLYGON Specify the center of the polygon or [Edge (E)]:");
                break;
            case Stage::Kind:
                host.prompt(
                    host.settings().polygonInscribed
                        ? "POLYGON Place it relative to the circle [Inscribed (I)/Circumscribed (C)] <I>:"
                        : "POLYGON Place it relative to the circle [Inscribed (I)/Circumscribed (C)] <C>:"
                );
                break;
            case Stage::Radius:
                host.prompt("POLYGON Specify the radius of the circle:");
                break;
            case Stage::EdgeStart:
                host.prompt("POLYGON Specify the first endpoint of the edge:");
                break;
            case Stage::EdgeEnd:
                host.prompt("POLYGON Specify the second endpoint of the edge:");
                break;
        }
    }

    [[nodiscard]] geo::Polyline around(const geo::Vec2& centre, double radius, geo::Angle firstVertex) const {
        return geo::Polyline::makeRegularPolygon(centre, radius, sides_, firstVertex, inscribed_);
    }

    /// With a vertex, or the middle of an edge, at the point; or counterclockwise from the edge up to it.
    [[nodiscard]] std::optional<geo::Polyline> polygonTo(const geo::Vec2& point) const {
        if ((stage_ != Stage::Radius && stage_ != Stage::EdgeEnd) || points_.front().distanceTo(point) <= geo::kDefaultEps) {
            return std::nullopt;
        }
        const auto first = points_.front();
        const auto reach = point - first;
        const double half = geo::kPi / sides_;
        if (stage_ == Stage::Radius) {
            return around(first, reach.length(), geo::Angle::fromRadians(reach.angle().radians() + (inscribed_ ? 0.0 : half)));
        }
        const auto centre = geo::midpoint(first, point) + geo::Vec2{-reach.y, reach.x} * (0.5 / std::tan(half));
        return geo::Polyline::makeRegularPolygon(centre, centre.distanceTo(first), sides_, (first - centre).angle());
    }

    void commit(ToolHost& host, geo::Polyline polygon) {
        addEntity(host, std::move(polygon), "POLYGON");
        done(host);
    }

    Stage stage_{Stage::Sides};
    int sides_{0};
    bool inscribed_{true};
};

/// From the center, through points, or touching other objects.
class CircleTool final : public SingleShotTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Circle; }
    [[nodiscard]] TouchUse touchUse() const noexcept override {
        return touched_.size() < touchCount() ? TouchUse::Objects : TouchUse::None;
    }

    void start(ToolHost& host) override {
        way_ = std::exchange(host.settings().circleWay, CircleWay::CenterRadius);
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (touchUse() == TouchUse::Objects) { // typed; an object is wanted
            ask(host);
            return;
        }
        if (points_.size() + 1 < pointCount()) {
            points_.push_back(point);
            ask(host);
        } else if (const auto circle = circleTo(point)) {
            place(host, *circle);
        } else {
            refuse(host);
        }
    }

    void onTouch(ToolHost& host, const core::snap::Touch& touch) override {
        touched_.push_back(touch.curve);
        if (way_ != CircleWay::ThreeTangents || touched_.size() < touchCount()) {
            ask(host);
        } else if (const auto circle = touchingCircle(touched_[0], touched_[1], touched_[2])) {
            place(host, *circle);
        } else {
            touched_.pop_back();
            refuse(host);
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (value <= geo::kDefaultEps) {
            return false;
        }
        if (isFromCenter() && !points_.empty()) {
            place(host, {points_.front(), way_ == CircleWay::CenterDiameter ? 0.5 * value : value});
            return true;
        }
        if (way_ != CircleWay::TwoTangents || touchUse() == TouchUse::Objects) {
            return false;
        }
        placeBetween(host, value);
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (isFromCenter() && points_.empty()) {
            way_ = keyword == "2P" ? CircleWay::TwoPoints
                : keyword == "3P"  ? CircleWay::ThreePoints
                : keyword == "TTR" ? CircleWay::TwoTangents
                                   : CircleWay::ThreeTangents;
        } else if (way_ == CircleWay::CenterRadius && keyword == "D") {
            way_ = CircleWay::CenterDiameter;
        } else {
            return false;
        }
        ask(host);
        return true;
    }

    /// Enter takes the radius used before.
    void finish(ToolHost& host) override {
        const double before = host.settings().circleRadius;
        if (way_ == CircleWay::TwoTangents && touchUse() == TouchUse::None && points_.empty() && before > 0.0) {
            placeBetween(host, before);
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        std::optional<geo::Circle> circle;
        if (touchUse() == TouchUse::Objects) {
            if (way_ == CircleWay::ThreeTangents && touched_.size() == 2 && pointedTouch()) {
                circle = touchingCircle(touched_[0], touched_[1], pointedTouch()->curve);
            }
        } else if (points_.size() + 1 == pointCount()) {
            circle = circleTo(target);
        }
        if (circle) {
            out.shapes.push_back(PreviewShape{*circle, PreviewStyle::Rubber});
        }
        if (points_.empty()) {
            return out;
        }
        const auto last = points_.back();
        if (points_.size() == 2) {
            addGuide(out, points_.front(), last);
        }
        addGuide(out, last, target);
        if (const double shown = last.distanceTo(target); circle && way_ != CircleWay::ThreePoints) {
            out.labels.push_back(PreviewLabel{geo::midpoint(last, target), 8.0, -22.0, shownLength(document, shown), true});
        }
        return out;
    }

private:
    [[nodiscard]] bool isFromCenter() const noexcept {
        return way_ == CircleWay::CenterRadius || way_ == CircleWay::CenterDiameter;
    }
    [[nodiscard]] std::size_t touchCount() const noexcept {
        return way_ == CircleWay::TwoTangents ? 2 : way_ == CircleWay::ThreeTangents ? 3 : 0;
    }
    /// With two tangents, the distance of two points is the radius.
    [[nodiscard]] std::size_t pointCount() const noexcept { return way_ == CircleWay::ThreePoints ? 3 : 2; }

    /// The circle that the last of the points gives.
    [[nodiscard]] std::optional<geo::Circle> circleTo(const geo::Vec2& point) const {
        const double distance = points_.back().distanceTo(point);
        if (distance <= geo::kDefaultEps) {
            return std::nullopt;
        }
        switch (way_) {
            case CircleWay::CenterRadius:
                return geo::Circle{points_.front(), distance};
            case CircleWay::CenterDiameter:
                return geo::Circle{points_.front(), 0.5 * distance};
            case CircleWay::TwoPoints:
                return geo::Circle{geo::midpoint(points_.front(), point), 0.5 * distance};
            case CircleWay::ThreePoints:
                if (const auto arc = geo::Arc::fromThreePoints(points_[0], points_[1], point)) {
                    return geo::Circle{arc->center, arc->radius};
                }
                return std::nullopt;
            case CircleWay::TwoTangents:
                return touchingCircle(touched_[0], touched_[1], distance);
            case CircleWay::ThreeTangents:
                break;
        }
        return std::nullopt;
    }

    void place(ToolHost& host, const geo::Circle& circle) {
        host.settings().circleRadius = circle.radius;
        addEntity(host, circle, "CIRCLE");
        done(host);
    }

    void placeBetween(ToolHost& host, double radius) {
        if (const auto circle = touchingCircle(touched_[0], touched_[1], radius)) {
            place(host, *circle);
        } else {
            refuse(host);
        }
    }

    void refuse(ToolHost& host) const {
        host.prompt("CIRCLE There is no such circle.");
        ask(host);
    }

    void ask(ToolHost& host) const {
        const auto at = points_.size();
        if (touchUse() == TouchUse::Objects) {
            host.prompt(
                touched_.empty()       ? "CIRCLE Click the first line, circle or arc to touch:"
                : touched_.size() == 1 ? "CIRCLE Click the second line, circle or arc to touch:"
                                       : "CIRCLE Click the third line, circle or arc to touch:"
            );
        } else if (way_ == CircleWay::TwoTangents) {
            const double before = host.settings().circleRadius;
            if (at > 0) {
                host.prompt("CIRCLE Specify the second point, as far as the radius:");
            } else if (before > 0.0) {
                host.prompt(msg("CIRCLE Specify the radius of the circle <{}>:", shownLength(host.document(), before)));
            } else {
                host.prompt("CIRCLE Specify the radius of the circle:");
            }
        } else if (!isFromCenter()) {
            host.prompt(
                way_ == CircleWay::TwoPoints
                    ? (at == 0 ? "CIRCLE Specify the first end of the diameter:" : "CIRCLE Specify the second end of the diameter:")
                    : at == 0 ? "CIRCLE Specify the first point on the circle:"
                    : at == 1 ? "CIRCLE Specify the second point on the circle:"
                              : "CIRCLE Specify the third point on the circle:"
            );
        } else if (at == 0) {
            host.prompt("CIRCLE Specify the center of the circle or [3 points (3P)/2 points (2P)/Tan tan radius (TTR)/Tan tan tan (TTT)]:");
        } else {
            host.prompt(
                way_ == CircleWay::CenterRadius ? "CIRCLE Specify the radius of the circle or [Diameter (D)]:"
                                                : "CIRCLE Specify the diameter of the circle:"
            );
        }
    }

    CircleWay way_{CircleWay::CenterRadius};
    std::vector<core::snap::HeldCurve> touched_{};
};

/// Through three points, or from two of: start, end and center, and one more
/// value. All but the first go counterclockwise from the start.
class ArcTool final : public SingleShotTool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Arc; }

    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return asked() == Part::Angle ? NumberKind::Turn
            : asked() == Part::Direction ? NumberKind::Direction
                                         : NumberKind::Length;
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return points_.empty() ? std::nullopt : std::optional{base()};
    }

    void start(ToolHost& host) override {
        parts_ = partsOf(std::exchange(host.settings().arcWay, ArcWay::ThreePoints));
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (points_.size() < 2) {
            if (!points_.empty() && geo::areClose(points_.front(), point)) {
                refuse(host);
                return;
            }
            points_.push_back(point);
            ask(host);
            return;
        }
        place(host, arcTo(point, host.document().ucs().angle));
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        switch (asked()) {
            case Part::Angle:
                place(host, bySweep(geo::Angle::fromDegrees(value).radians()));
                return true;
            case Part::ChordLength:
                place(host, byChord(value));
                return true;
            case Part::Direction:
                place(host, byDirection(geo::Vec2::fromPolar(1.0, geo::Angle::fromDegrees(value))));
                return true;
            case Part::Radius:
                place(host, byRadius(value));
                return true;
            default:
                return false;
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        using enum Part;
        const auto given = points_.size();
        if (given == 0 && asked() == Start && keyword == "C") {
            parts_ = {Center, Start, End};
        } else if (asked() == Second && keyword == "C") {
            parts_ = {Start, Center, End};
        } else if (asked() == Second && keyword == "E") {
            parts_ = {Start, End, Center};
        } else if (given == 2 && asked() == End && (keyword == "A" || keyword == "L")) {
            parts_[2] = keyword == "A" ? Angle : ChordLength;
        } else if (given == 2 && asked() == Center) {
            parts_[2] = keyword == "A" ? Angle : keyword == "D" ? Direction : Radius;
        } else {
            return false;
        }
        ask(host);
        return true;
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        if (points_.size() == 2) {
            const auto arc = arcTo(target, document.ucs().angle);
            if (arc) {
                out.shapes.push_back(PreviewShape{*arc, PreviewStyle::Rubber});
            } else if (asked() == Part::End && !center()) { // three points on one line
                out.shapes.push_back(PreviewShape{geo::LineSegment{points_[1], target}, PreviewStyle::Rubber});
            }
            addGuide(out, points_[0], points_[1]);
            if (arc && (center() || asked() != Part::End)) {
                const auto shown = asked() == Part::Radius || asked() == Part::Center ? shownLength(document, arc->radius)
                    : asked() == Part::ChordLength ? shownLength(document, start().distanceTo(target))
                                                   : core::model::formatSpan(document.units(), arc->sweepAngle().radians());
                out.labels.push_back(PreviewLabel{geo::midpoint(base(), target), 8.0, -22.0, shown, true});
            }
        }
        if (asked() != Part::End || center() || points_.size() == 1) {
            addGuide(out, base(), target);
        }
        return out;
    }

private:
    enum class Part { Start, Second, Center, End, Angle, ChordLength, Direction, Radius };
    using Parts = std::array<Part, 3>;

    [[nodiscard]] static Parts partsOf(ArcWay way) noexcept {
        using enum Part;
        switch (way) {
            case ArcWay::ThreePoints:
                break;
            case ArcWay::StartCenterEnd:
                return {Start, Center, End};
            case ArcWay::StartCenterAngle:
                return {Start, Center, Angle};
            case ArcWay::StartCenterLength:
                return {Start, Center, ChordLength};
            case ArcWay::StartEndAngle:
                return {Start, End, Angle};
            case ArcWay::StartEndDirection:
                return {Start, End, Direction};
            case ArcWay::StartEndRadius:
                return {Start, End, Radius};
            case ArcWay::CenterStartEnd:
                return {Center, Start, End};
        }
        return {Start, Second, End};
    }

    /// What the next point or number is.
    [[nodiscard]] Part asked() const noexcept { return parts_[std::min<std::size_t>(points_.size(), 2)]; }
    [[nodiscard]] std::optional<geo::Vec2> given(Part part) const noexcept {
        for (std::size_t i = 0; i < points_.size() && i < 2; ++i) {
            if (parts_[i] == part) {
                return points_[i];
            }
        }
        return std::nullopt;
    }
    [[nodiscard]] std::optional<geo::Vec2> center() const noexcept { return given(Part::Center); }
    [[nodiscard]] geo::Vec2 start() const noexcept { return given(Part::Start).value_or(geo::Vec2{}); }
    [[nodiscard]] geo::Vec2 end() const noexcept { return given(Part::End).value_or(geo::Vec2{}); }

    /// What the value being asked for is measured from.
    [[nodiscard]] geo::Vec2 base() const noexcept {
        switch (asked()) {
            case Part::Angle:
                return center().value_or(start());
            case Part::ChordLength:
            case Part::Direction:
                return start();
            case Part::End:
                return center().value_or(points_.back());
            default:
                return points_.back();
        }
    }

    [[nodiscard]] std::optional<geo::Arc> arcTo(const geo::Vec2& point, geo::Angle zero) const {
        const auto from = point - base();
        if (geo::isZero(from.length())) {
            return std::nullopt;
        }
        switch (asked()) {
            case Part::End:
                return center() ? around(*center(), point) : geo::Arc::fromThreePoints(points_[0], points_[1], point);
            case Part::Center:
                return around(point, end());
            case Part::Angle:
                return center() ? around(*center(), point) : bySweep((from.angle() - zero).normalizedTwoPi().radians());
            case Part::ChordLength:
                return byChord(from.length());
            case Part::Direction:
                return byDirection(from);
            case Part::Radius:
                return byRadius(from.length());
            case Part::Start:
            case Part::Second:
                break;
        }
        return std::nullopt;
    }

    /// From the start to the direction of `towards`.
    [[nodiscard]] std::optional<geo::Arc> around(const geo::Vec2& middle, const geo::Vec2& towards) const {
        const auto first = start() - middle;
        const auto last = towards - middle;
        if (geo::isZero(first.length()) || geo::isZero(last.length())) {
            return std::nullopt;
        }
        return swept(middle, (last.angle() - first.angle()).normalizedTwoPi().radians());
    }

    /// `sweep` in radians; a negative one goes clockwise.
    [[nodiscard]] std::optional<geo::Arc> swept(const geo::Vec2& middle, double sweep) const {
        const auto first = start() - middle;
        if (!isSweep(sweep) || geo::isZero(first.length())) {
            return std::nullopt;
        }
        const auto from = first.angle();
        const auto to = geo::Angle::fromRadians(from.radians() + sweep);
        return geo::Arc{
            middle, first.length(), (sweep > 0.0 ? from : to).normalizedTwoPi(), (sweep > 0.0 ? to : from).normalizedTwoPi()
        };
    }

    [[nodiscard]] static bool isSweep(double radians) noexcept {
        constexpr double kLeast = 1e-6;
        return std::abs(radians) > kLeast && std::abs(radians) < 2.0 * std::numbers::pi - kLeast;
    }

    [[nodiscard]] std::optional<geo::Arc> bySweep(double sweep) const {
        if (center()) {
            return swept(*center(), sweep);
        }
        return isSweep(sweep) ? geo::bulgeToArc(start(), end(), std::tan(sweep / 4.0)) : std::nullopt;
    }

    /// A negative length takes the longer of the two arcs, as does a negative radius.
    [[nodiscard]] std::optional<geo::Arc> byChord(double length) const {
        const double half = 0.5 * std::abs(length) / start().distanceTo(*center());
        const auto sweep = sweepOf(half);
        return sweep ? swept(*center(), length > 0.0 ? *sweep : 2.0 * std::numbers::pi - *sweep) : std::nullopt;
    }

    [[nodiscard]] std::optional<geo::Arc> byRadius(double radius) const {
        if (geo::isZero(radius)) {
            return std::nullopt;
        }
        const auto sweep = sweepOf(0.5 * start().distanceTo(end()) / std::abs(radius));
        return sweep ? bySweep(radius > 0.0 ? *sweep : 2.0 * std::numbers::pi - *sweep) : std::nullopt;
    }

    /// Of an arc whose half chord is so many times its radius.
    [[nodiscard]] static std::optional<double> sweepOf(double halfChord) {
        return halfChord <= 1.0 + 1e-9 ? std::optional{2.0 * std::asin(std::min(halfChord, 1.0))} : std::nullopt;
    }

    /// `direction` is where the arc sets off from the start.
    [[nodiscard]] std::optional<geo::Arc> byDirection(const geo::Vec2& direction) const {
        // Between a tangent and a chord there is half of the arc.
        return bySweep(2.0 * ((end() - start()).angle() - direction.angle()).normalizedSymmetric().radians());
    }

    void place(ToolHost& host, const std::optional<geo::Arc>& arc) {
        if (!arc) {
            refuse(host);
            return;
        }
        addEntity(host, *arc, "ARC");
        done(host);
    }

    void refuse(ToolHost& host) const {
        host.prompt("ARC There is no such arc.");
        ask(host);
    }

    void ask(ToolHost& host) const {
        const bool isFree = points_.size() == 2; // the last value can be of another kind
        switch (asked()) {
            case Part::Start:
                host.prompt(
                    parts_[1] == Part::Second ? "ARC Specify the start point of the arc or [Center (C)]:"
                                              : "ARC Specify the start point of the arc:"
                );
                break;
            case Part::Second:
                host.prompt("ARC Specify the second point of the arc or [Center (C)/End (E)]:");
                break;
            case Part::Center:
                host.prompt(
                    isFree ? "ARC Specify the center of the arc or [Angle (A)/Direction (D)/Radius (R)]:"
                           : "ARC Specify the center of the arc:"
                );
                break;
            case Part::End:
                host.prompt(
                    isFree && center() ? "ARC Specify the end point of the arc or [Angle (A)/chord Length (L)]:"
                                       : "ARC Specify the end point of the arc:"
                );
                break;
            case Part::Angle:
                host.prompt("ARC Specify the angle of the arc, negative = clockwise:");
                break;
            case Part::ChordLength:
                host.prompt("ARC Specify the length of the chord, negative = the longer arc:");
                break;
            case Part::Direction:
                host.prompt("ARC Specify the direction the arc sets off in:");
                break;
            case Part::Radius:
                host.prompt("ARC Specify the radius of the arc, negative = the longer arc:");
                break;
        }
    }

    Parts parts_{Part::Start, Part::Second, Part::End};
};

class PointTool final : public SingleShotTool {
public:
    explicit PointTool(bool multiple) : multiple_{multiple} {}

    [[nodiscard]] ToolKind kind() const noexcept override {
        return multiple_ ? ToolKind::PointMultiple : ToolKind::Point;
    }

    void start(ToolHost& host) override { host.prompt(prompt()); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        addEntity(host, geo::Point{point}, "POINT");
        points_.push_back(point);
        if (multiple_) {
            host.prompt(prompt());
        } else {
            done(host);
        }
    }

private:
    [[nodiscard]] const char* prompt() const noexcept {
        return multiple_ ? "POINT Specify a point [Enter/Esc to finish]:" : "POINT Specify a point:";
    }

    bool multiple_;
};

/// ELLIPSE: the two ends of one axis (or the centre and one end), then the
/// other half-axis. ELA goes on to ask for the start and end angle.
class EllipseTool final : public SingleShotTool {
public:
    explicit EllipseTool(ToolKind kind) : kind_{kind}, byCenter_{kind == ToolKind::EllipseCenter} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }

    void start(ToolHost& host) override {
        host.prompt(byCenter_ ? "ELLIPSE Specify the center of the ellipse:"
                              : "ELLIPSE Specify the axis endpoint of the ellipse or [Center (C)]:");
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (byCenter_ || !points_.empty() || keyword != "C") {
            return false;
        }
        byCenter_ = true;
        start(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (stage_ == Stage::Axis) {
            if (points_.empty()) {
                points_.push_back(point);
                host.prompt(byCenter_ ? "ELLIPSE Specify the endpoint of the axis:" : "ELLIPSE Specify the other endpoint of the axis:");
                return;
            }
            if (geo::areClose(points_[0], point)) {
                host.prompt("ELLIPSE The axis must have a length. Specify the endpoint of the axis:");
                return;
            }
            points_.push_back(point);
            ellipse_ = axisTo(point);
            stage_ = Stage::Other;
            host.prompt("ELLIPSE Specify the distance to the other axis:");
            return;
        }
        if (stage_ == Stage::Other) {
            setOther(host, ellipse_.center.distanceTo(point));
            return;
        }
        setAngle(host, ellipse_.paramTowards(point));
    }

    [[nodiscard]] NumberKind numberKind() const noexcept override {
        const bool angle = stage_ == Stage::StartAngle || stage_ == Stage::EndAngle;
        return angle ? NumberKind::Turn : NumberKind::Length;
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        switch (stage_) {
            case Stage::Axis:
                if (points_.empty() || value <= geo::kDefaultEps) {
                    return false;
                }
                onPoint(host, pointTowards(points_[0], cursor, value));
                return true;
            case Stage::Other:
                if (value <= geo::kDefaultEps) {
                    return false;
                }
                setOther(host, value);
                return true;
            case Stage::StartAngle:
            case Stage::EndAngle:
                // Degrees from the major axis, seen from the centre.
                setAngle(host, ellipse_.paramTowards(
                    ellipse_.center + ellipse_.majorAxis.rotated(geo::Angle::fromDegrees(value))
                ));
                return true;
        }
        return false;
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return stage_ == Stage::Axis ? lastPoint() : std::optional{ellipse_.center};
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        if (stage_ == Stage::Axis) {
            addGuide(out, points_[0], target);
            out.labels.push_back(PreviewLabel{
                geo::midpoint(points_[0], target), 10.0, -24.0, shownLength(document, points_[0].distanceTo(target)), true
            });
            return out;
        }
        addGuide(out, ellipse_.center, target);
        auto shape = ellipse_;
        if (stage_ == Stage::Other) {
            const double other = ellipse_.center.distanceTo(target);
            if (other <= geo::kDefaultEps) {
                return out;
            }
            shape.ratio = other / ellipse_.majorRadius();
            shape = shape.normalized();
            out.labels.push_back(
                PreviewLabel{geo::midpoint(ellipse_.center, target), 10.0, -24.0, shownLength(document, other), true}
            );
        } else if (stage_ == Stage::EndAngle) {
            shape.endParam = ellipse_.paramTowards(target);
        }
        out.shapes.push_back(PreviewShape{shape, PreviewStyle::Rubber});
        return out;
    }

private:
    enum class Stage { Axis, Other, StartAngle, EndAngle };

    [[nodiscard]] geo::Ellipse axisTo(const geo::Vec2& end) const {
        geo::Ellipse out;
        out.center = byCenter_ ? points_[0] : geo::midpoint(points_[0], end);
        out.majorAxis = end - out.center;
        return out;
    }

    void setOther(ToolHost& host, double radius) {
        if (radius <= geo::kDefaultEps) {
            host.prompt("ELLIPSE The other axis must have a length. Specify the distance to the other axis:");
            return;
        }
        ellipse_.ratio = radius / ellipse_.majorRadius();
        ellipse_ = ellipse_.normalized();
        if (kind_ != ToolKind::EllipseArc) {
            addEntity(host, ellipse_, "ELLIPSE");
            done(host);
            return;
        }
        stage_ = Stage::StartAngle;
        host.prompt("ELA Specify the start angle:");
    }

    void setAngle(ToolHost& host, geo::Angle param) {
        if (stage_ == Stage::StartAngle) {
            ellipse_.startParam = ellipse_.endParam = param;
            stage_ = Stage::EndAngle;
            host.prompt("ELA Specify the end angle:");
            return;
        }
        ellipse_.endParam = param;
        addEntity(host, ellipse_, "ELA");
        done(host);
    }

    ToolKind kind_;
    bool byCenter_;
    Stage stage_{Stage::Axis};
    geo::Ellipse ellipse_{};
};

} // namespace

std::unique_ptr<Tool> makeDrawTool(ToolKind kind) {
    switch (kind) {
        case ToolKind::Line:
            return std::make_unique<LineTool>();
        case ToolKind::Polyline:
            return std::make_unique<PolylineTool>();
        case ToolKind::DrawSign:
            return std::make_unique<SignTool>();
        case ToolKind::Rectangle:
            return std::make_unique<RectangleTool>();
        case ToolKind::Polygon:
            return std::make_unique<PolygonTool>();
        case ToolKind::Circle:
            return std::make_unique<CircleTool>();
        case ToolKind::Arc:
            return std::make_unique<ArcTool>();
        case ToolKind::Point:
            return std::make_unique<PointTool>(false);
        case ToolKind::PointMultiple:
            return std::make_unique<PointTool>(true);
        case ToolKind::Ellipse:
        case ToolKind::EllipseCenter:
        case ToolKind::EllipseArc:
            return std::make_unique<EllipseTool>(kind);
        case ToolKind::Spline:
            return std::make_unique<SplineTool>();
        default:
            return nullptr;
    }
}

} // namespace microcad::tools::detail
