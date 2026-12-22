// KRESKOWANIE and GRADIENT: fill closed areas, found around picked points or
// bounded by picked objects.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/HatchBoundary.hpp>

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string>
#include <utility>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

class HatchTool final : public Tool {
public:
    explicit HatchTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ == Stage::Pattern; }
    /// An inner point need not be precise, and snapping would move it onto
    /// the very edge it should stay away from.
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        readSettings(host);
        if (!host.selection().empty()) {
            const std::vector<model::EntityId> chosen{host.selection().begin(), host.selection().end()};
            if (fill(host, model::outlinesOf(host.document(), chosen))) {
                host.clearSelection();
                Tool::finish(host);
                return;
            }
        }
        ask(host, Stage::Point);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ != Stage::Point && stage_ != Stage::Objects) {
            return false;
        }
        if (keyword == "O" || keyword == "OBIEKTY") {
            ask(host, Stage::Objects);
        } else if (keyword == "P" || keyword == "PUNKT") {
            ask(host, Stage::Point);
        } else if (!isGradient() && (keyword == "W" || keyword == "WZÓR")) {
            ask(host, Stage::Pattern);
        } else if (!isGradient() && (keyword == "S" || keyword == "SKALA")) {
            ask(host, Stage::Scale);
        } else if (keyword == "K" || keyword == "KĄT") {
            ask(host, Stage::Rotation);
        } else {
            return false;
        }
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (stage_ == Stage::Point) {
            const auto* loops = regionAt(host.document(), point, kNoLimit);
            if (loops == nullptr) {
                host.prompt(std::format("{} Nie znaleziono zamkniętego obszaru wokół tego punktu.", name()));
            } else {
                fill(host, std::vector{*loops});
            }
            ask(host, Stage::Point);
        } else if (stage_ == Stage::Objects) {
            if (const auto id = host.pickEntity(point)) {
                if (std::erase(objects_, *id) == 0) {
                    objects_.push_back(*id);
                }
            }
            ask(host, Stage::Objects);
        }
    }

    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return stage_ == Stage::Rotation ? NumberKind::Direction : NumberKind::Length;
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (stage_ == Stage::Scale) {
            if (value <= geo::kDefaultEps) {
                host.prompt("KRESKOWANIE Skala musi być większa od zera:");
                return false;
            }
            host.settings().hatchScale = value;
        } else if (stage_ == Stage::Rotation) {
            rotationSetting(host) = value;
        } else {
            return false;
        }
        readSettings(host);
        ask(host, asked_);
        return true;
    }

    void onText(ToolHost& host, std::string_view line) override {
        if (const auto* pattern = geo::findHatchPattern(line)) {
            host.settings().hatchPattern = pattern->name;
            readSettings(host);
        } else if (!line.empty()) {
            host.prompt(std::format("KRESKOWANIE Nie ma wzoru \"{}\".", line));
            ask(host, Stage::Pattern);
            return;
        }
        ask(host, asked_);
    }

    void finish(ToolHost& host) override {
        switch (stage_) {
            case Stage::Pattern:
            case Stage::Scale:
            case Stage::Rotation:
                ask(host, asked_); // keep the offered value
                break;
            case Stage::Objects:
                if (!objects_.empty() && !fill(host, model::outlinesOf(host.document(), objects_))) {
                    objects_.clear();
                    ask(host, Stage::Objects);
                    break;
                }
                Tool::finish(host);
                break;
            case Stage::Point:
                Tool::finish(host);
                break;
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document,
        std::span<const model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (stage_ == Stage::Point) {
            if (const auto* loops = regionAt(document, target, kHoverObjects)) {
                out.shapes.push_back(PreviewShape{makeHatch(*loops), PreviewStyle::Rubber});
            }
        } else if (asked_ == Stage::Objects) {
            for (const auto id : objects_) {
                if (const auto* entity = document.findEntity(id)) {
                    out.shapes.push_back(PreviewShape{entity->geometry, PreviewStyle::Ghost});
                }
            }
            if (auto loops = model::outlinesOf(document, objects_); !loops.empty()) {
                out.shapes.push_back(PreviewShape{makeHatch(std::move(loops)), PreviewStyle::Rubber});
            }
        }
        return out;
    }

private:
    enum class Stage { Point, Objects, Pattern, Scale, Rotation };

    /// The preview follows the mouse, so it gives up where a click would not.
    static constexpr std::size_t kHoverObjects = 2'000;
    static constexpr std::size_t kNoLimit = std::numeric_limits<std::size_t>::max();

    [[nodiscard]] bool isGradient() const noexcept { return kind_ == ToolKind::Gradient; }
    [[nodiscard]] const char* name() const noexcept { return isGradient() ? "GRADIENT" : "KRESKOWANIE"; }
    [[nodiscard]] double& rotationSetting(ToolHost& host) const {
        return isGradient() ? host.settings().gradientRotation : host.settings().hatchRotation;
    }

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        switch (stage) {
            case Stage::Point:
                asked_ = stage;
                host.prompt(std::format(
                    "{} Wskaż punkt wewnętrzny lub [Obiekty (O)/{}Kąt (K)]:", name(), isGradient() ? "" : "Wzór (W)/Skala (S)/"
                ));
                break;
            case Stage::Objects:
                asked_ = stage;
                host.prompt(std::format(
                    "{} Wybierz obiekty (wybrano {}, Enter wypełnia) lub [Punkt (P)/{}Kąt (K)]:",
                    name(), objects_.size(), isGradient() ? "" : "Wzór (W)/Skala (S)/"
                ));
                break;
            case Stage::Pattern: {
                std::string names;
                for (const auto& pattern : geo::hatchPatterns()) {
                    names += (names.empty() ? "" : ", ") + pattern.name;
                }
                host.prompt(std::format("Wzory: {}", names));
                host.prompt(std::format("KRESKOWANIE Podaj nazwę wzoru <{}>:", style_.pattern.name));
                break;
            }
            case Stage::Scale:
                host.prompt(std::format("KRESKOWANIE Określ skalę wzoru <{}>:", style_.scale));
                break;
            case Stage::Rotation:
                host.prompt(std::format(
                    "{} Określ kąt <{}>:", name(),
                    model::formatDirection(host.document().units(), geo::Angle::fromDegrees(rotationSetting(host)).radians())
                ));
                break;
        }
    }

    void readSettings(ToolHost& host) {
        const auto& settings = host.settings();
        if (isGradient()) {
            style_.gradient = settings.gradient;
            style_.rotation = geo::Angle::fromDegrees(settings.gradientRotation).normalizedTwoPi();
            return;
        }
        if (const auto* pattern = geo::findHatchPattern(settings.hatchPattern)) {
            style_.pattern = *pattern;
        }
        style_.scale = settings.hatchScale;
        style_.rotation = geo::Angle::fromDegrees(settings.hatchRotation).normalizedTwoPi();
    }

    [[nodiscard]] geo::Hatch makeHatch(std::vector<geo::Polyline> loops) const {
        auto hatch = style_;
        hatch.loops = std::move(loops);
        return hatch;
    }

    /// Adds the hatch; false, with the reason on the command line, when there
    /// is nothing to fill or the scale does not suit the area.
    bool fill(ToolHost& host, std::vector<geo::Polyline> loops) {
        if (loops.empty()) {
            host.prompt(std::format("{} Wybrane obiekty nie zamykają żadnego obszaru.", name()));
            return false;
        }
        auto hatch = makeHatch(std::move(loops));
        constexpr std::size_t kMostLines = 100'000;
        const auto lines = hatch.patternLines(kMostLines);
        if (!lines) {
            host.prompt("KRESKOWANIE Wzór jest za gęsty dla tego obszaru: zwiększ skalę (S).");
            return false;
        }
        if (lines->empty() && !hatch.pattern.isSolid()) {
            host.prompt("KRESKOWANIE Wzór jest za rzadki dla tego obszaru: zmniejsz skalę (S).");
            return false;
        }
        const bool current = boundaryRevision_ == host.document().revision();
        host.execute(std::make_unique<core::commands::AddEntityCommand>(std::move(hatch), name()));
        if (current) {
            boundaryRevision_ = host.document().revision(); // a hatch bounds nothing
        }
        return true;
    }

    /// The area around the point, remembered while the cursor stays in it.
    [[nodiscard]] const std::vector<geo::Polyline>* regionAt(
        const model::Document& document, const geo::Vec2& p, std::size_t mostObjects
    ) const {
        if (!boundary_ || boundaryRevision_ != document.revision()) {
            boundary_.emplace(document);
            boundaryRevision_ = document.revision();
            region_.reset();
        }
        if (!region_ || !geo::isInsideLoops(*region_, p)) {
            region_ = boundary_->around(p, mostObjects);
        }
        return region_ ? &*region_ : nullptr;
    }

    ToolKind kind_;
    Stage stage_{Stage::Point};
    Stage asked_{Stage::Point}; ///< where to return from the settings
    geo::Hatch style_{};        ///< pattern or gradient, scale and angle; no loops
    std::vector<model::EntityId> objects_;

    mutable std::optional<model::HatchBoundary> boundary_;
    mutable std::uint64_t boundaryRevision_{0};
    mutable std::optional<std::vector<geo::Polyline>> region_;
};

} // namespace

std::unique_ptr<Tool> makeHatchTool(ToolKind kind) {
    return std::make_unique<HatchTool>(kind);
}

} // namespace microcad::tools::detail
