// PODZIEL and ZMIERZ: points or blocks at even distances along a curve.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Measure.hpp>

#include <cmath>
#include <format>
#include <optional>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// As in AutoCAD.
constexpr int kMostParts = 32'767;

class DivideTool final : public Tool {
public:
    explicit DivideTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    /// The distance for ZMIERZ can be shown with two points.
    [[nodiscard]] bool acquiresPoints() const noexcept override { return stage_ == Stage::Value && !divides(); }
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ == Stage::Block; }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    void start(ToolHost& host) override { ask(host, Stage::Object); }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (stage_ == Stage::Object) {
            const auto id = host.pickEntity(point);
            if (id && model::curveLength(host.document().findEntity(*id)->geometry)) {
                object_ = *id;
                picked_ = point;
                ask(host, Stage::Value);
            } else {
                host.prompt(std::format("{} {}", name(), id ? "Tego obiektu nie można podzielić." : "Nie wskazano obiektu."));
                ask(host, Stage::Object);
            }
        } else if (acquiresPoints()) {
            points_.push_back(point);
            if (points_.size() == 1) {
                host.prompt("ZMIERZ Określ drugi punkt odległości:");
            } else {
                const double distance = points_[0].distanceTo(points_[1]);
                points_.clear();
                onNumber(host, distance, point);
            }
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (stage_ != Stage::Value) {
            return false;
        }
        const auto* entity = host.document().findEntity(object_);
        const auto length = entity != nullptr ? model::curveLength(entity->geometry) : std::nullopt;
        if (!length) { // taken away by undo
            ask(host, Stage::Object);
            return true;
        }
        if (divides()) {
            if (value < 2.0 || value > kMostParts || !geo::isClose(value, std::round(value))) {
                host.prompt(std::format("PODZIEL Podaj liczbę całkowitą od 2 do {}:", kMostParts));
                return false;
            }
        } else if (value <= geo::kDefaultEps || value > *length * (1.0 + 1e-9)) {
            host.prompt(std::format(
                "ZMIERZ Podaj odległość większą od zera i nie większą niż długość obiektu ({}):",
                shownLength(host.document(), *length)
            ));
            return false;
        } else if (*length / value > kMostParts) {
            host.prompt(std::format("ZMIERZ Wyszłoby ponad {} punktów. Podaj większą odległość:", kMostParts));
            return false;
        }
        place(host, *entity, value);
        return true;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ == Stage::Value && (keyword == "B" || keyword == "BLOK")) {
            ask(host, Stage::Block);
        } else if (stage_ == Stage::Align && (keyword == "T" || keyword == "TAK" || keyword == "N" || keyword == "NIE")) {
            align_ = keyword.front() == 'T';
            ask(host, Stage::Value);
        } else {
            return false;
        }
        return true;
    }

    void onText(ToolHost& host, std::string_view line) override {
        const std::string wanted{line.empty() ? std::string_view{host.settings().insertBlock} : line};
        if (auto block = host.document().findBlock(wanted)) {
            block_ = std::move(block);
            ask(host, Stage::Align);
        } else {
            host.prompt(std::format("{} Nie ma bloku \"{}\".", name(), wanted));
            ask(host, Stage::Block);
        }
    }

    void finish(ToolHost& host) override {
        if (stage_ == Stage::Align) {
            ask(host, Stage::Value); // as offered
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (const auto* entity = stage_ != Stage::Object ? document.findEntity(object_) : nullptr) {
            out.shapes.push_back({entity->geometry, PreviewStyle::Ghost});
        }
        if (!points_.empty()) {
            addGuide(out, points_.front(), target);
            out.labels.push_back({target, 18.0, -24.0, shownLength(document, points_.front().distanceTo(target)), true});
        }
        return out;
    }

private:
    enum class Stage { Object, Value, Block, Align };

    [[nodiscard]] bool divides() const noexcept { return kind_ == ToolKind::Divide; }
    [[nodiscard]] const char* name() const noexcept { return divides() ? "PODZIEL" : "ZMIERZ"; }

    void place(ToolHost& host, const model::Entity& entity, double value) {
        const auto places = divides() ? model::dividedAt(entity.geometry, static_cast<int>(std::lround(value)))
                                      : model::measuredAt(entity.geometry, value, picked_);
        std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> specs;
        for (const auto& [point, direction] : places) {
            if (block_) {
                const auto turned = align_ ? direction.angle().normalizedTwoPi() : geo::Angle{};
                specs.push_back({.geometry = model::Insert{block_, point, 1.0, 1.0, turned, {}}});
            } else {
                specs.push_back({.geometry = geo::Point{point}});
            }
        }
        const auto count = specs.size();
        host.execute(std::make_unique<core::commands::AddEntitiesCommand>(std::move(specs), name()));
        host.prompt(std::format("{} Wstawiono {}: {}", name(), block_ ? "bloków" : "punktów", count));
        markFinished();
    }

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        switch (stage) {
            case Stage::Object:
                host.prompt(divides() ? "PODZIEL Wybierz obiekt do podziału:" : "ZMIERZ Wybierz obiekt do odmierzenia:");
                break;
            case Stage::Value:
                host.prompt(std::format(
                    "{} {}{}:", name(), divides() ? "Podaj liczbę części" : "Podaj długość odcinka lub wskaż ją dwoma punktami",
                    block_ ? "" : " lub [Blok (B)]"
                ));
                break;
            case Stage::Block: {
                const auto& offered = host.settings().insertBlock;
                host.prompt(std::format(
                    "{} Podaj nazwę bloku{}:", name(), offered.empty() ? std::string{} : " <" + offered + ">"
                ));
                break;
            }
            case Stage::Align:
                host.prompt(std::format("{} Czy obrócić blok zgodnie z obiektem? [Tak (T)/Nie (N)] <Tak>:", name()));
                break;
        }
    }

    ToolKind kind_;
    Stage stage_{Stage::Object};
    model::EntityId object_{};
    geo::Vec2 picked_{};
    model::BlockPtr block_{}; ///< in place of points
    bool align_{true};
};

} // namespace

std::unique_ptr<Tool> makeDivideTool(ToolKind kind) {
    return std::make_unique<DivideTool>(kind);
}

} // namespace microcad::tools::detail
