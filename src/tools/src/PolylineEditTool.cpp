// PEDIT: closes, joins, reshapes and turns round polylines, one or many.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/geometry/WidePolyline.hpp>
#include <microcad/core/model/EditGeometry.hpp>
#include <microcad/core/model/PolylineEdit.hpp>

#include <algorithm>
#include <array>
#include <functional>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

class PolylineEditTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::PolylineEdit; }

    [[nodiscard]] bool acquiresPoints() const noexcept override {
        return doing_ == Doing::AddVertex || doing_ == Doing::MoveVertex || doing_ == Doing::DeleteVertex;
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return heldAt_; }

    [[nodiscard]] bool wantsMoreObjects() const noexcept override { return doing_ == Doing::Select && !isFinished(); }

    /// Called once more when many objects are selected.
    void start(ToolHost& host) override {
        std::vector<model::EntityId> ids;
        for (const auto id : host.selection()) {
            if (const auto* entity = host.document().findEntity(id); entity != nullptr && model::polylineOf(entity->geometry)) {
                ids.push_back(id);
            }
        }
        if (ids.size() == 1 && take(host, ids.front())) {
            return;
        }
        if (ids.size() > 1) {
            ids_ = std::move(ids);
            doing_ = Doing::Menu;
        } else if (doing_ == Doing::Select) {
            host.prompt("PEDIT There is no polyline, line or arc among these objects.");
            doing_ = Doing::Choose;
        }
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (doing_ == Doing::Choose) {
            if (const auto id = host.pickEntity(point); !id) {
                host.prompt("PEDIT No object was selected. Click directly on an object:");
            } else if (!take(host, *id)) {
                host.prompt("PEDIT This is not a polyline, a line or an arc.");
                ask(host);
            }
            return;
        }
        const auto line = current(host.document());
        if (!line) {
            if (ids_.size() < 2) {
                markFinished();
            }
            return;
        }
        switch (doing_) {
            case Doing::Join:
                join(host, *line, point);
                break;
            case Doing::AddVertex:
            case Doing::DeleteVertex:
                change(host, reshaped(*line, point), "PEDIT The vertex cannot be there, or too few would be left.");
                break;
            case Doing::MoveVertex:
                if (held_) {
                    auto moved = reshaped(*line, point);
                    held_.reset();
                    heldAt_.reset();
                    change(host, std::move(moved), "");
                } else {
                    held_ = model::nearestVertex(*line, point);
                    heldAt_ = line->vertices[*held_].position;
                    ask(host);
                }
                break;
            case Doing::Segment: {
                segment_ = model::nearestSegment(*line, point);
                const auto& from = line->vertices[segment_];
                start_ = from.startWidth;
                end_ = from.endWidth;
                doing_ = Doing::StartWidth;
                ask(host);
                break;
            }
            default:
                ask(host);
                break;
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (doing_ == Doing::Width || doing_ == Doing::Join || isSegmentWidth()) {
            return takeSize(host, value);
        }
        if (!heldAt_) {
            return false;
        }
        onPoint(host, pointTowards(*heldAt_, cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (doing_ == Doing::Choose && keyword == "M") {
            doing_ = Doing::Select;
            host.clearSelection();
            ask(host);
            return true;
        }
        if (doing_ != Doing::Menu) {
            return false;
        }
        if (keyword == "C") {
            change(host, model::closedPolyline, "PEDIT There is too little of it to close.");
        } else if (keyword == "O") {
            change(host, model::openedPolyline, "");
        } else if (keyword == "F") {
            change(host, model::fittedWithArcs, "PEDIT Arcs need at least three vertices.");
        } else if (keyword == "S") {
            change(host, model::straightenedPolyline, "");
        } else if (keyword == "R") {
            change(host, model::reversedPolyline, "");
        } else if (keyword == "P") {
            turnIntoSplines(host);
        } else if (keyword == "U") {
            if (before_.empty()) {
                host.prompt("PEDIT There is nothing to undo.");
            } else {
                host.undoLast();
                ids_ = std::move(before_.back());
                before_.pop_back();
            }
            ask(host);
        } else if (keyword == "J" || keyword == "W") {
            doing_ = keyword == "J" ? Doing::Join : Doing::Width;
            ask(host);
        } else if (ids_.size() == 1) {
            doing_ = keyword == "A" ? Doing::AddVertex
                : keyword == "M"    ? Doing::MoveVertex
                : keyword == "E"    ? Doing::Segment
                                    : Doing::DeleteVertex;
            ask(host);
        } else {
            return false;
        }
        return true;
    }

    /// Enter goes back to the options first.
    void finish(ToolHost& host) override {
        if (doing_ == Doing::Choose || doing_ == Doing::Menu) {
            Tool::finish(host);
            return;
        }
        if (isSegmentWidth()) {
            takeSize(host, doing_ == Doing::StartWidth ? start_ : end_);
            return;
        }
        if (doing_ == Doing::Join && ids_.size() > 1) {
            takeSize(host, host.settings().joinGap);
            return;
        }
        held_.reset();
        heldAt_.reset();
        doing_ = Doing::Menu;
        ask(host);
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const bool isSegment = doing_ == Doing::Segment || isSegmentWidth();
        const auto line = acquiresPoints() || isSegment ? current(document) : std::nullopt;
        if (!line) {
            return out;
        }
        if (isSegment) {
            out.shapes.push_back({segmentShown(*line, target), PreviewStyle::Rubber});
            return out;
        }
        if (doing_ == Doing::MoveVertex && !held_) {
            addGuide(out, target, line->vertices[model::nearestVertex(*line, target)].position);
            return out;
        }
        if (auto changed = reshaped(*line, target)) {
            out.shapes.push_back({std::move(*changed), PreviewStyle::Rubber});
        }
        if (heldAt_) {
            addGuide(out, *heldAt_, target);
            addPolarFields(out, document, *heldAt_, target);
        }
        return out;
    }

private:
    enum class Doing { Choose, Select, Menu, Join, AddVertex, MoveVertex, DeleteVertex, Width, Segment, StartWidth, EndWidth };

    [[nodiscard]] bool isSegmentWidth() const noexcept { return doing_ == Doing::StartWidth || doing_ == Doing::EndWidth; }

    /// nullopt while there are many.
    [[nodiscard]] std::optional<geo::Polyline> current(const model::Document& document) const {
        return ids_.size() == 1 ? lineOf(document, ids_.front()) : std::nullopt;
    }

    [[nodiscard]] static std::optional<geo::Polyline> lineOf(const model::Document& document, model::EntityId id) {
        const auto* entity = document.findEntity(id);
        return entity != nullptr ? model::polylineOf(entity->geometry) : std::nullopt;
    }

    /// What a click at `point` would make of it.
    [[nodiscard]] std::optional<geo::Polyline> reshaped(const geo::Polyline& line, const geo::Vec2& point) const {
        if (doing_ == Doing::AddVertex) {
            return model::withVertexAt(line, point);
        }
        if (doing_ == Doing::DeleteVertex) {
            return model::withoutVertex(line, model::nearestVertex(line, point));
        }
        auto moved = line;
        moved.vertices.at(held_.value_or(0)).position = point;
        return moved;
    }

    /// The one a click would choose, or the chosen one with the width typed so far.
    [[nodiscard]] geo::Polyline segmentShown(const geo::Polyline& line, const geo::Vec2& target) const {
        const std::size_t at = doing_ == Doing::Segment ? model::nearestSegment(line, target) : segment_;
        geo::Polyline out;
        out.vertices = {line.vertices[at], {line.vertices[(at + 1) % line.vertices.size()].position}};
        if (doing_ != Doing::Segment) {
            out.vertices.front().startWidth = start_;
            out.vertices.front().endWidth = end_;
        }
        return out;
    }

    /// A width, or a gap when joining.
    bool takeSize(ToolHost& host, double value) {
        if (value < 0.0) {
            return false;
        }
        if (doing_ == Doing::Join) {
            host.settings().joinGap = value;
            if (ids_.size() > 1) {
                joinAll(host, value);
            } else {
                ask(host);
            }
        } else if (doing_ == Doing::Width) {
            doing_ = Doing::Menu;
            change(host, [value](geo::Polyline line) {
                geo::setWidth(line, value);
                return line;
            }, "");
        } else if (doing_ == Doing::StartWidth) {
            // A segment as wide at both ends usually stays so.
            end_ = start_ == end_ ? value : end_;
            start_ = value;
            doing_ = Doing::EndWidth;
            ask(host);
        } else {
            end_ = value;
            doing_ = Doing::Segment;
            change(host, [this](geo::Polyline line) {
                line.vertices[segment_].startWidth = start_;
                line.vertices[segment_].endWidth = end_;
                return line;
            }, "");
        }
        return true;
    }

    /// False when the object is of another kind.
    bool take(ToolHost& host, model::EntityId id) {
        const auto* entity = host.document().findEntity(id);
        const auto line = entity != nullptr ? model::polylineOf(entity->geometry) : std::nullopt;
        if (!line) {
            return false;
        }
        ids_ = {id};
        doing_ = Doing::Menu;
        if (std::holds_alternative<geo::Polyline>(entity->geometry)) {
            ask(host);
        } else {
            host.prompt("PEDIT The object was turned into a polyline.");
            replace(host, *line, {id});
            ask(host);
        }
        return true;
    }

    void join(ToolHost& host, const geo::Polyline& line, const geo::Vec2& point) {
        const auto id = host.pickEntity(point);
        const auto* other = id && *id != ids_.front() ? host.document().findEntity(*id) : nullptr;
        if (other == nullptr) {
            host.prompt("PEDIT Select another object:");
            return;
        }
        const auto piece = model::polylineOf(other->geometry);
        const auto joined = piece ? model::joinedPolylines(std::array{line, *piece}, host.settings().joinGap)
                                  : std::vector<model::JoinedPolyline>{};
        if (joined.empty()) {
            host.prompt(
                piece ? "PEDIT The ends of these objects do not meet." : "PEDIT This is not a polyline, a line or an arc."
            );
            ask(host);
            return;
        }
        replace(host, joined.front().line, {ids_.front(), *id});
        ask(host);
    }

    void joinAll(ToolHost& host, double gap) {
        std::vector<geo::Polyline> lines;
        for (const auto id : ids_) {
            lines.push_back(lineOf(host.document(), id).value_or(geo::Polyline{}));
        }
        const auto chains = model::joinedPolylines(lines, gap);
        std::vector<NewEntity> added;
        std::vector<model::EntityId> removed;
        for (const auto& chain : chains) {
            added.push_back(inPlaceOf(host, ids_[chain.sources.front()], chain.line));
            std::ranges::transform(chain.sources, std::back_inserter(removed), [this](std::size_t i) { return ids_[i]; });
        }
        doing_ = Doing::Menu;
        if (chains.empty()) {
            host.prompt("PEDIT The ends of these objects do not meet.");
        } else {
            const std::size_t count = removed.size();
            execute(host, std::move(removed), std::move(added));
            std::erase_if(ids_, [&](auto id) { return host.document().findEntity(id) == nullptr; });
            host.prompt(msg("PEDIT Joined objects: {}.", count));
        }
        ask(host);
    }

    using Change = std::function<std::optional<model::EntityGeometry>(geo::Polyline)>;

    /// Those that cannot be changed this way stay as they are.
    bool changeAll(ToolHost& host, const Change& changed) {
        std::vector<NewEntity> added;
        std::vector<model::EntityId> removed;
        for (const auto id : ids_) {
            const auto line = lineOf(host.document(), id);
            if (auto geometry = line ? changed(*line) : std::nullopt) {
                added.push_back(inPlaceOf(host, id, std::move(*geometry)));
                removed.push_back(id);
            }
        }
        if (added.empty()) {
            return false;
        }
        execute(host, std::move(removed), std::move(added));
        return true;
    }

    void change(ToolHost& host, const Change& changed, const char* whyNot) {
        if (!changeAll(host, changed)) {
            host.prompt(whyNot);
        }
        ask(host);
    }

    void change(ToolHost& host, std::optional<geo::Polyline> line, const char* whyNot) {
        change(host, [&line](const geo::Polyline&) { return line; }, whyNot);
    }

    void turnIntoSplines(ToolHost& host) {
        if (!changeAll(host, model::splineOf)) {
            host.prompt("PEDIT A spline needs at least three vertices.");
            ask(host);
            return;
        }
        host.prompt("Command: <PEDIT the polylines are now splines>");
        markFinished();
    }

    using NewEntity = core::commands::AddEntitiesCommand::NewEntitySpec;

    [[nodiscard]] static NewEntity inPlaceOf(const ToolHost& host, model::EntityId id, model::EntityGeometry geometry) {
        auto out = NewEntity::like(*host.document().findEntity(id), std::move(geometry));
        out.keeps = id;
        return out;
    }

    void replace(ToolHost& host, geo::Polyline line, std::vector<model::EntityId> removed) {
        std::vector<NewEntity> added{inPlaceOf(host, ids_.front(), std::move(line))};
        execute(host, std::move(removed), std::move(added));
    }

    void execute(ToolHost& host, std::vector<model::EntityId> removed, std::vector<NewEntity> added) {
        before_.push_back(ids_);
        host.execute(std::make_unique<core::commands::ReplaceEntitiesCommand>(std::move(removed), std::move(added), "PEDIT"));
    }

    void ask(ToolHost& host) const {
        switch (doing_) {
            case Doing::Choose:
                host.prompt("PEDIT Select a polyline, a line or an arc or [Many (M)]:");
                break;
            case Doing::Select:
                host.prompt("PEDIT Select polylines, lines and arcs [Enter = done]:");
                break;
            case Doing::Menu: {
                if (ids_.size() > 1) {
                    host.prompt(msg(
                        "PEDIT Objects: {}. Choose an option [Close (C)/Open (O)/Join (J)/Width (W)/Fit arcs (F)/Spline (P)/Straighten (S)/Reverse (R)/Undo (U)] [Enter = done]:",
                        ids_.size()
                    ));
                    break;
                }
                const auto line = current(host.document());
                host.prompt(
                    line && line->closed
                        ? "PEDIT Choose an option [Open (O)/Join (J)/Width (W)/Segment width (E)/Add vertex (A)/Move vertex (M)/Delete vertex (D)/Fit arcs (F)/Spline (P)/Straighten (S)/Reverse (R)/Undo (U)] [Enter = done]:"
                        : "PEDIT Choose an option [Close (C)/Join (J)/Width (W)/Segment width (E)/Add vertex (A)/Move vertex (M)/Delete vertex (D)/Fit arcs (F)/Spline (P)/Straighten (S)/Reverse (R)/Undo (U)] [Enter = done]:"
                );
                break;
            }
            case Doing::Join:
                if (ids_.size() > 1) {
                    host.prompt(msg("PEDIT Type the largest gap to close <{}>:", shownLength(host.document(), host.settings().joinGap)));
                } else {
                    host.prompt(msg(
                        "PEDIT Select the next line, arc or polyline to join, or type the largest gap to close <{}> [Enter = back]:",
                        shownLength(host.document(), host.settings().joinGap)
                    ));
                }
                break;
            case Doing::AddVertex:
                host.prompt("PEDIT Specify the new vertex [Enter = back]:");
                break;
            case Doing::MoveVertex:
                host.prompt(held_ ? "PEDIT Specify the new place of the vertex:" : "PEDIT Click near the vertex to move [Enter = back]:");
                break;
            case Doing::DeleteVertex:
                host.prompt("PEDIT Click near the vertex to delete [Enter = back]:");
                break;
            case Doing::Segment:
                host.prompt("PEDIT Click the segment to change the width of [Enter = back]:");
                break;
            case Doing::StartWidth:
                host.prompt(msg("PEDIT Type the width at the start of the segment <{}>:", shownLength(host.document(), start_)));
                break;
            case Doing::EndWidth:
                host.prompt(msg("PEDIT Type the width at the end of the segment <{}>:", shownLength(host.document(), end_)));
                break;
            case Doing::Width:
                host.prompt("PEDIT Type the width of all segments, 0 = a thin line [Enter = back]:");
                break;
        }
    }

    Doing doing_{Doing::Choose};
    std::vector<model::EntityId> ids_;
    std::vector<std::vector<model::EntityId>> before_; ///< `ids_` before each change
    std::size_t segment_{0}; ///< whose width is being typed
    double start_{0.0};
    double end_{0.0};
    std::optional<std::size_t> held_; ///< the vertex being moved
    std::optional<geo::Vec2> heldAt_;
};

} // namespace

std::unique_ptr<Tool> makePolylineEditTool() {
    return std::make_unique<PolylineEditTool>();
}

} // namespace microcad::tools::detail
