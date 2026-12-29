// SPLINEDIT: closes, reshapes and turns round a curve.

#include "BuiltinTools.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Spline.hpp>
#include <pongocad/core/model/PolylineEdit.hpp>

#include <optional>
#include <string_view>
#include <utility>
#include <vector>

namespace pongocad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// The points that shape the curve, as a polyline: those are added and removed the same way.
geo::Polyline frameOf(const geo::Spline& curve) {
    geo::Polyline out;
    for (const auto& p : curve.gripPoints()) {
        out.vertices.push_back({p});
    }
    out.closed = curve.closed;
    return out;
}

/// A curve of the same kind with other points.
std::optional<geo::Spline> shapedBy(const geo::Polyline& frame, const geo::Spline& like) {
    std::vector<geo::Vec2> points;
    for (const auto& vertex : frame.vertices) {
        points.push_back(vertex.position);
    }
    return like.fitPoints.empty() ? geo::Spline::fromControls(points, frame.closed)
                                  : geo::Spline::throughPoints(points, frame.closed, like.knotSpacing());
}

/// Drawn anew from its points it would be another curve, e.g. no longer an ellipse.
bool isOnlyMoved(const geo::Spline& curve) {
    return curve.fitPoints.empty() && !curve.weights.empty();
}

class SplineEditTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::SplineEdit; }

    [[nodiscard]] bool acquiresPoints() const noexcept override {
        return doing_ == Doing::Add || doing_ == Doing::Move || doing_ == Doing::Delete;
    }

    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return heldAt_; }

    void start(ToolHost& host) override {
        if (host.selection().size() == 1 && take(host, host.selection().front())) {
            return;
        }
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (doing_ == Doing::Choose) {
            if (const auto id = host.pickEntity(point); !id) {
                host.prompt("SPLINEDIT No object was selected. Click directly on an object:");
            } else if (!take(host, *id)) {
                host.prompt("SPLINEDIT This is not a spline.");
                ask(host);
            }
            return;
        }
        const auto* curve = current(host.document());
        if (curve == nullptr) {
            markFinished();
            return;
        }
        if (doing_ == Doing::Move && !held_) {
            const auto frame = frameOf(*curve);
            held_ = model::nearestVertex(frame, point);
            heldAt_ = frame.vertices[*held_].position;
            ask(host);
        } else if (doing_ == Doing::Menu) {
            ask(host);
        } else {
            auto changed = reshaped(*curve, point);
            letGo();
            change(host, std::move(changed), "SPLINEDIT The point cannot be there, or too few would be left.");
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (!heldAt_) {
            return false;
        }
        onPoint(host, pointTowards(*heldAt_, cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        const auto* curve = doing_ == Doing::Menu ? current(host.document()) : nullptr;
        if (curve == nullptr) {
            return false;
        }
        if (keyword == "C" || keyword == "O") {
            auto frame = frameOf(*curve);
            frame.closed = keyword == "C";
            change(
                host, isOnlyMoved(*curve) ? std::nullopt : shapedBy(frame, *curve),
                isOnlyMoved(*curve) ? kExact : "SPLINEDIT There is too little of it to close."
            );
        } else if (keyword == "R") {
            replace(host, curve->reversed());
            ask(host);
        } else if (keyword == "P") {
            replace(host, curve->toArcs());
            host.prompt("SPLINEDIT The curve is now a polyline of arcs.");
            Tool::finish(host);
        } else if (keyword == "U") {
            if (changes_ == 0) {
                host.prompt("SPLINEDIT There is nothing to undo.");
            } else {
                host.undoLast();
                --changes_;
            }
            ask(host);
        } else if (keyword != "M" && isOnlyMoved(*curve)) {
            host.prompt(kExact);
            ask(host);
        } else {
            doing_ = keyword == "A" ? Doing::Add : keyword == "M" ? Doing::Move : Doing::Delete;
            ask(host);
        }
        return true;
    }

    /// Enter goes back to the options first.
    void finish(ToolHost& host) override {
        if (doing_ == Doing::Choose || doing_ == Doing::Menu) {
            Tool::finish(host);
            return;
        }
        letGo();
        doing_ = Doing::Menu;
        ask(host);
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto* curve = acquiresPoints() ? current(document) : nullptr;
        if (curve == nullptr) {
            return out;
        }
        const auto frame = frameOf(*curve);
        out.shapes.push_back({frame, PreviewStyle::Guide});
        if (doing_ == Doing::Move && !held_) {
            addGuide(out, target, frame.vertices[model::nearestVertex(frame, target)].position);
            return out;
        }
        if (auto changed = reshaped(*curve, target)) {
            out.shapes.push_back({std::move(*changed), PreviewStyle::Rubber});
        }
        if (heldAt_) {
            addGuide(out, *heldAt_, target);
            addPolarFields(out, document, *heldAt_, target);
        }
        return out;
    }

private:
    enum class Doing { Choose, Menu, Add, Move, Delete };
    static constexpr const char* kExact =
        "SPLINEDIT This curve has an exact shape, e.g. of an ellipse. Its points can only be moved.";

    [[nodiscard]] const geo::Spline* current(const model::Document& document) const {
        const auto* entity = id_ ? document.findEntity(*id_) : nullptr;
        return entity != nullptr ? std::get_if<geo::Spline>(&entity->geometry) : nullptr;
    }

    /// What a click at `point` would make of it.
    [[nodiscard]] std::optional<geo::Spline> reshaped(const geo::Spline& curve, const geo::Vec2& point) const {
        if (doing_ == Doing::Move) {
            return curve.withGripMoved(held_.value_or(0), point);
        }
        const auto frame = frameOf(curve);
        const auto changed = doing_ == Doing::Add ? model::withVertexAt(frame, point)
                                                  : model::withoutVertex(frame, model::nearestVertex(frame, point));
        return changed ? shapedBy(*changed, curve) : std::nullopt;
    }

    /// False when the object is of another kind.
    bool take(ToolHost& host, model::EntityId id) {
        const auto* entity = host.document().findEntity(id);
        if (entity == nullptr || !std::holds_alternative<geo::Spline>(entity->geometry)) {
            return false;
        }
        id_ = id;
        doing_ = Doing::Menu;
        ask(host);
        return true;
    }

    void letGo() {
        held_.reset();
        heldAt_.reset();
    }

    void change(ToolHost& host, std::optional<geo::Spline> curve, const char* whyNot) {
        if (curve) {
            replace(host, std::move(*curve));
        } else {
            host.prompt(whyNot);
        }
        ask(host);
    }

    void replace(ToolHost& host, model::EntityGeometry geometry) {
        const auto* entity = host.document().findEntity(*id_);
        std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> added{
            core::commands::AddEntitiesCommand::NewEntitySpec::like(*entity, std::move(geometry))
        };
        added.front().keeps = *id_;
        host.execute(std::make_unique<core::commands::ReplaceEntitiesCommand>(std::vector{*id_}, std::move(added), "SPLINEDIT"));
        ++changes_;
    }

    void ask(ToolHost& host) const {
        switch (doing_) {
            case Doing::Choose: host.prompt("SPLINEDIT Select a spline:"); break;
            case Doing::Menu: {
                const auto* curve = current(host.document());
                host.prompt(
                    curve != nullptr && curve->closed
                        ? "SPLINEDIT Choose an option [Open (O)/Add point (A)/Move point (M)/Delete point (D)/Reverse (R)/Polyline (P)/Undo (U)] [Enter = done]:"
                        : "SPLINEDIT Choose an option [Close (C)/Add point (A)/Move point (M)/Delete point (D)/Reverse (R)/Polyline (P)/Undo (U)] [Enter = done]:"
                );
                break;
            }
            case Doing::Add: host.prompt("SPLINEDIT Specify the new point [Enter = back]:"); break;
            case Doing::Move:
                host.prompt(
                    held_ ? "SPLINEDIT Specify the new place of the point:"
                          : "SPLINEDIT Click near the point to move [Enter = back]:"
                );
                break;
            case Doing::Delete: host.prompt("SPLINEDIT Click near the point to delete [Enter = back]:"); break;
        }
    }

    Doing doing_{Doing::Choose};
    std::optional<model::EntityId> id_;
    std::optional<std::size_t> held_; ///< the point being moved
    std::optional<geo::Vec2> heldAt_;
    int changes_{0};
};

} // namespace

std::unique_ptr<Tool> makeSplineEditTool() {
    return std::make_unique<SplineEditTool>();
}

} // namespace pongocad::tools::detail
