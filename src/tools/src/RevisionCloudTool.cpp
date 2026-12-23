// CHMURKA: a revision cloud round a rectangle, a polygon or an object.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/RevisionCloud.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/HatchBoundary.hpp>

#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using core::commands::AddEntitiesCommand;

geo::Polyline outlineThrough(const std::vector<geo::Vec2>& points) {
    geo::Polyline out;
    out.closed = points.size() > 2;
    for (const auto& point : points) {
        out.vertices.emplace_back(point);
    }
    return out;
}

class RevisionCloudTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::RevisionCloud; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return !byObject_; }

    void start(ToolHost& host) override {
        arcLength_ = host.settings().cloudArcLength;
        inward_ = host.settings().cloudInward;
        polygon_ = host.settings().cloudPolygon;
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        awaitingLength_ = false;
        if (byObject_) {
            replaceObject(host, point);
            return;
        }
        if (const auto last = lastPoint(); last && geo::areClose(*last, point)) {
            return;
        }
        if (polygon_ || points_.empty()) {
            points_.push_back(point);
            ask(host);
            return;
        }
        add(host, geo::Polyline::makeRectangle(points_.front(), point));
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (value < 0.0) {
            return false;
        }
        if (awaitingLength_) {
            awaitingLength_ = false;
            arcLength_ = host.settings().cloudArcLength = value;
            ask(host);
            return true;
        }
        const auto last = lastPoint();
        if (!polygon_ || !last || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(*last, cursor, value));
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (keyword == "D") {
            awaitingLength_ = true;
            host.prompt(msg("CHMURKA Podaj długość łuku (0 = dobierz do wielkości) <{}>:", lengthName(host)));
            return true;
        }
        if (keyword == "S") {
            inward_ = host.settings().cloudInward = !inward_;
        } else if (keyword == "C" && polygon_ && !points_.empty()) {
            points_.pop_back();
        } else if (keyword == "Z" && polygon_ && points_.size() >= 3) {
            finish(host);
            return true;
        } else if (points_.empty() && (keyword == "P" || keyword == "W")) {
            polygon_ = host.settings().cloudPolygon = keyword == "W";
            byObject_ = false;
        } else if (points_.empty() && keyword == "O") {
            byObject_ = true;
        } else {
            return false;
        }
        awaitingLength_ = false;
        ask(host);
        return true;
    }

    /// Enter keeps the length asked for, or closes the polygon.
    void finish(ToolHost& host) override {
        if (awaitingLength_) {
            awaitingLength_ = false;
            ask(host);
        } else if (polygon_ && points_.size() >= 3) {
            add(host, outlineThrough(points_));
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] bool treatsPairAsRelative() const noexcept override { return !polygon_ && !points_.empty(); }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return polygon_ ? lastPoint() : std::nullopt;
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& /*document*/, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (points_.empty()) {
            return out;
        }
        geo::Polyline outline;
        if (polygon_) {
            auto points = points_;
            if (!geo::areClose(points.back(), target)) {
                points.push_back(target);
            }
            outline = outlineThrough(points);
        } else {
            outline = geo::Polyline::makeRectangle(points_.front(), target);
        }
        auto cloud = geo::makeRevisionCloud(outline, arcLength_, inward_);
        if (!cloud.vertices.empty()) {
            out.shapes.push_back(PreviewShape{std::move(cloud), PreviewStyle::Rubber});
            out.shapes.push_back(PreviewShape{std::move(outline), PreviewStyle::Guide});
        }
        return out;
    }

private:
    void add(ToolHost& host, const geo::Polyline& outline) {
        auto cloud = geo::makeRevisionCloud(outline, arcLength_, inward_);
        if (!cloud.vertices.empty()) {
            host.execute(std::make_unique<core::commands::AddEntityCommand>(std::move(cloud), "CHMURKA"));
        }
        host.prompt("Polecenie:");
        markFinished();
    }

    /// The cloud takes the place of the object, on its layer.
    void replaceObject(ToolHost& host, const geo::Vec2& point) {
        const auto id = host.pickEntity(point);
        const auto* entity = id ? host.document().findEntity(*id) : nullptr;
        const auto outline = entity != nullptr ? model::boundaryCurve(entity->geometry) : std::nullopt;
        auto cloud = outline ? geo::makeRevisionCloud(*outline, arcLength_, inward_) : geo::Polyline{};
        if (cloud.vertices.empty()) {
            host.prompt("CHMURKA Wskaż linię, polilinię, łuk, okrąg, elipsę lub splajn:");
            return;
        }
        std::vector<AddEntitiesCommand::NewEntitySpec> specs{
            AddEntitiesCommand::NewEntitySpec::like(*entity, std::move(cloud))
        };
        specs.front().keeps = entity->id;
        host.execute(std::make_unique<core::commands::ReplaceEntitiesCommand>(
            std::vector{entity->id}, std::move(specs), "CHMURKA"
        ));
        host.prompt("Polecenie:");
        markFinished();
    }

    [[nodiscard]] Message lengthName(const ToolHost& host) const {
        return arcLength_ > geo::kDefaultEps ? Message::verbatim(shownLength(host.document(), arcLength_)) : Message{"auto"};
    }

    void ask(ToolHost& host) const {
        const char* common = "Długość łuku (D)/Strona łuków (S)";
        const auto say = [&](const Message& question) {
            host.prompt(msg("CHMURKA (łuk = {}{}) {}", lengthName(host), inward_ ? ", do środka" : "", question));
        };
        if (byObject_) {
            say(msg("Wskaż obiekt lub [Prostokątna (P)/Wielokątna (W)/{}]:", common));
        } else if (points_.empty()) {
            say(msg(
                "{} lub [Obiekt (O)/{}{}]:", polygon_ ? "Określ pierwszy punkt" : "Określ pierwszy narożnik",
                polygon_ ? "Prostokątna (P)/" : "Wielokątna (W)/", common
            ));
        } else if (polygon_) {
            say(msg("Określ następny punkt lub [Cofnij (C)/{}] [Enter = zamknij]:", common));
        } else {
            say("Określ drugi narożnik lub wpisz [szerokość,wysokość]:");
        }
    }

    double arcLength_{0.0};
    bool inward_{false};
    bool polygon_{false};
    bool byObject_{false};
    bool awaitingLength_{false};
};

} // namespace

std::unique_ptr<Tool> makeRevisionCloudTool() {
    return std::make_unique<RevisionCloudTool>();
}

} // namespace microcad::tools::detail
