// PEDIT: closes, joins, reshapes and turns round a polyline.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/geometry/WidePolyline.hpp>
#include <microcad/core/model/EditGeometry.hpp>
#include <microcad/core/model/PolylineEdit.hpp>

#include <array>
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

    void start(ToolHost& host) override {
        if (host.selection().size() == 1 && take(host, host.selection().front())) {
            return;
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
            markFinished();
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
            default:
                ask(host);
                break;
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        const auto line = doing_ == Doing::Width && value >= 0.0 ? current(host.document()) : std::nullopt;
        if (line) {
            auto wide = *line;
            geo::setWidth(wide, value);
            doing_ = Doing::Menu;
            replace(host, std::move(wide), {*id_});
            return true;
        }
        if (!heldAt_) {
            return false;
        }
        onPoint(host, pointTowards(*heldAt_, cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        const auto line = doing_ == Doing::Menu ? current(host.document()) : std::nullopt;
        if (!line) {
            return false;
        }
        if (keyword == "C") {
            change(host, model::closedPolyline(*line), "PEDIT There is too little of it to close.");
        } else if (keyword == "O") {
            change(host, model::openedPolyline(*line), "");
        } else if (keyword == "F") {
            change(host, model::fittedWithArcs(*line), "PEDIT Arcs need at least three vertices.");
        } else if (keyword == "S") {
            change(host, model::straightenedPolyline(*line), "");
        } else if (keyword == "R") {
            change(host, model::reversedPolyline(*line), "");
        } else if (keyword == "U") {
            if (changes_ == 0) {
                host.prompt("PEDIT There is nothing to undo.");
            } else {
                host.undoLast();
                --changes_;
            }
            ask(host);
        } else {
            doing_ = keyword == "J" ? Doing::Join
                : keyword == "A"    ? Doing::AddVertex
                : keyword == "M"    ? Doing::MoveVertex
                : keyword == "W"    ? Doing::Width
                                    : Doing::DeleteVertex;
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
        held_.reset();
        heldAt_.reset();
        doing_ = Doing::Menu;
        ask(host);
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto line = acquiresPoints() ? current(document) : std::nullopt;
        if (!line) {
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
    enum class Doing { Choose, Menu, Join, AddVertex, MoveVertex, DeleteVertex, Width };

    [[nodiscard]] std::optional<geo::Polyline> current(const model::Document& document) const {
        const auto* entity = id_ ? document.findEntity(*id_) : nullptr;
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

    /// False when the object is of another kind.
    bool take(ToolHost& host, model::EntityId id) {
        const auto* entity = host.document().findEntity(id);
        const auto line = entity != nullptr ? model::polylineOf(entity->geometry) : std::nullopt;
        if (!line) {
            return false;
        }
        id_ = id;
        doing_ = Doing::Menu;
        if (std::holds_alternative<geo::Polyline>(entity->geometry)) {
            ask(host);
        } else {
            host.prompt("PEDIT The object was turned into a polyline.");
            replace(host, *line, {id});
        }
        return true;
    }

    void join(ToolHost& host, const geo::Polyline& line, const geo::Vec2& point) {
        const auto id = host.pickEntity(point);
        const auto* other = id && *id != id_ ? host.document().findEntity(*id) : nullptr;
        if (other == nullptr) {
            host.prompt("PEDIT Select another object:");
            return;
        }
        const auto piece = model::polylineOf(other->geometry);
        const auto chains = piece ? model::joinGeometries(std::array<model::EntityGeometry, 2>{line, *piece})
                                  : std::vector<model::JoinedChain>{};
        const auto joined = chains.empty() ? std::nullopt : model::polylineOf(chains.front().geometry);
        if (!joined) {
            host.prompt(
                piece ? "PEDIT The ends of these objects do not meet." : "PEDIT This is not a polyline, a line or an arc."
            );
            ask(host);
            return;
        }
        replace(host, *joined, {*id_, *id});
    }

    void change(ToolHost& host, std::optional<geo::Polyline> line, const char* whyNot) {
        if (line) {
            replace(host, std::move(*line), {*id_});
        } else {
            host.prompt(whyNot);
            ask(host);
        }
    }

    void replace(ToolHost& host, geo::Polyline line, std::vector<model::EntityId> removed) {
        const auto* entity = host.document().findEntity(*id_);
        std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> added{
            core::commands::AddEntitiesCommand::NewEntitySpec::like(*entity, std::move(line))
        };
        added.front().keeps = *id_;
        host.execute(std::make_unique<core::commands::ReplaceEntitiesCommand>(std::move(removed), std::move(added), "PEDIT"));
        ++changes_;
        ask(host);
    }

    void ask(ToolHost& host) const {
        switch (doing_) {
            case Doing::Choose:
                host.prompt("PEDIT Select a polyline, a line or an arc:");
                break;
            case Doing::Menu: {
                const auto line = current(host.document());
                host.prompt(
                    line && line->closed
                        ? "PEDIT Choose an option [Open (O)/Join (J)/Width (W)/Add vertex (A)/Move vertex (M)/Delete vertex (D)/Fit arcs (F)/Straighten (S)/Reverse (R)/Undo (U)] [Enter = done]:"
                        : "PEDIT Choose an option [Close (C)/Join (J)/Width (W)/Add vertex (A)/Move vertex (M)/Delete vertex (D)/Fit arcs (F)/Straighten (S)/Reverse (R)/Undo (U)] [Enter = done]:"
                );
                break;
            }
            case Doing::Join:
                host.prompt("PEDIT Select the next line, arc or polyline to join [Enter = back]:");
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
            case Doing::Width:
                host.prompt("PEDIT Type the width of all segments, 0 = a thin line [Enter = back]:");
                break;
        }
    }

    Doing doing_{Doing::Choose};
    std::optional<model::EntityId> id_;
    std::optional<std::size_t> held_; ///< the vertex being moved
    std::optional<geo::Vec2> heldAt_;
    int changes_{0};
};

} // namespace

std::unique_ptr<Tool> makePolylineEditTool() {
    return std::make_unique<PolylineEditTool>();
}

} // namespace microcad::tools::detail
