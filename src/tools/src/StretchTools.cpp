// ROZCIĄGNIJ and DOPASUJ.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>

#include <format>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

bool isEditable(const model::Document& document, const model::Entity& entity) {
    const auto* layer = document.findLayer(entity.layerId);
    return layer == nullptr || (layer->visible && !layer->frozen && !layer->locked);
}

/// Two corners of a window, then a displacement. What lies in the window
/// moves, and lines that leave it stretch.
class StretchTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::Stretch; }
    /// The corners of the window are free: no snapping to what it should cut.
    [[nodiscard]] bool acquiresPoints() const noexcept override {
        return stage_ == Stage::Base || stage_ == Stage::Target;
    }

    void start(ToolHost& host) override {
        host.prompt("ROZCIĄGNIJ Określ pierwszy narożnik okna obejmującego punkty do przesunięcia:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (stage_) {
            case Stage::FirstCorner:
                corner_ = point;
                stage_ = Stage::SecondCorner;
                host.prompt("ROZCIĄGNIJ Określ przeciwległy narożnik:");
                break;
            case Stage::SecondCorner: {
                window_ = geo::BoundingBox::fromTwoPoints(corner_, point);
                const auto count = affected(host.document()).size();
                if (count == 0) {
                    stage_ = Stage::FirstCorner;
                    host.prompt("ROZCIĄGNIJ W oknie nie ma żadnego punktu obiektu. Określ pierwszy narożnik:");
                    return;
                }
                stage_ = Stage::Base;
                host.prompt(std::format("ROZCIĄGNIJ Obiektów: {}. Określ punkt bazowy:", count));
                break;
            }
            case Stage::Base:
                points_.push_back(point);
                stage_ = Stage::Target;
                host.prompt("ROZCIĄGNIJ Określ drugi punkt lub wpisz odległość:");
                break;
            case Stage::Target:
                apply(host, point - points_.front());
                break;
        }
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& cursor) override {
        if (stage_ != Stage::Target || value <= geo::kDefaultEps) {
            return false;
        }
        onPoint(host, pointTowards(points_.front(), cursor, value));
        return true;
    }

    [[nodiscard]] bool treatsPairAsRelative() const noexcept override { return stage_ == Stage::Target; }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (stage_ == Stage::FirstCorner) {
            return out;
        }
        addFrame(out, stage_ == Stage::SecondCorner ? geo::BoundingBox::fromTwoPoints(corner_, target) : window_);
        if (stage_ != Stage::Target) {
            return out;
        }
        const auto delta = target - points_.front();
        std::vector<model::EntityId> ids;
        for (const auto* entity : affected(document)) {
            ids.push_back(entity->id);
        }
        if (ids.size() > kMaxGhosts) {
            ids.resize(kMaxGhosts);
        }
        addChanged(out, document, ids, [&](const model::Entity& entity) {
            return model::stretchGeometry(entity.geometry, window_, delta).value_or(entity.geometry);
        });
        addGuide(out, points_.front(), target);
        out.labels.push_back(
            PreviewLabel{geo::midpoint(points_.front(), target), 10.0, -24.0, shownLength(document, delta.length()), true}
        );
        return out;
    }

private:
    enum class Stage { FirstCorner, SecondCorner, Base, Target };

    [[nodiscard]] std::vector<const model::Entity*> affected(const model::Document& document) const {
        std::vector<const model::Entity*> out;
        for (const auto* entity : document.queryEntities(window_)) {
            if (isEditable(document, *entity) && model::stretchGeometry(entity->geometry, window_, {})) {
                out.push_back(entity);
            }
        }
        return out;
    }

    void apply(ToolHost& host, const geo::Vec2& delta) {
        std::vector<model::Entity> before;
        std::vector<model::Entity> after;
        for (const auto* entity : affected(host.document())) {
            if (auto geometry = model::stretchGeometry(entity->geometry, window_, delta)) {
                before.push_back(*entity);
                after.push_back(*entity);
                after.back().geometry = std::move(*geometry);
            }
        }
        const auto count = after.size();
        if (count > 0) {
            host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(
                std::move(before), std::move(after), "ROZCIĄGNIJ"
            ));
        }
        host.prompt(std::format("ROZCIĄGNIJ Rozciągnięto obiektów: {}", count));
        markFinished();
    }

    Stage stage_{Stage::FirstCorner};
    geo::Vec2 corner_{};
    geo::BoundingBox window_{};
};

/// The look of the source, and for objects of the same kind also their style.
model::Entity matched(const model::Entity& source, model::Entity target) {
    target.layerId = source.layerId;
    target.color = source.color;
    target.linetype = source.linetype;
    target.lineweight = source.lineweight;
    target.linetypeScale = source.linetypeScale;
    if (const auto* from = std::get_if<geo::Text>(&source.geometry)) {
        if (auto* to = std::get_if<geo::Text>(&target.geometry)) {
            to->style = from->style;
            to->height = from->height;
            to->widthFactor = from->widthFactor;
            to->oblique = from->oblique;
        }
    } else if (const auto* dimension = std::get_if<geo::Dimension>(&source.geometry)) {
        if (auto* to = std::get_if<geo::Dimension>(&target.geometry)) {
            to->style = dimension->style;
        }
    } else if (const auto* leader = std::get_if<geo::Leader>(&source.geometry)) {
        if (auto* to = std::get_if<geo::Leader>(&target.geometry)) {
            to->style = leader->style;
        }
    } else if (const auto* table = std::get_if<geo::Table>(&source.geometry)) {
        if (auto* to = std::get_if<geo::Table>(&target.geometry)) {
            to->style = table->style;
            to->scale = table->scale;
            to->align = table->align;
        }
    } else if (const auto* hatch = std::get_if<geo::Hatch>(&source.geometry)) {
        if (auto* to = std::get_if<geo::Hatch>(&target.geometry)) {
            to->pattern = hatch->pattern;
            to->scale = hatch->scale;
            to->rotation = hatch->rotation;
            to->gradient = hatch->gradient;
        }
    }
    return target;
}

/// One selected object is the source, and others are picked one by one. When
/// several are selected they are the targets and the source is picked.
class MatchTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::MatchProperties; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }

    void start(ToolHost& host) override {
        const auto selection = host.selection();
        if (selection.size() == 1) {
            setSource(host, selection.front());
            return;
        }
        targets_.assign(selection.begin(), selection.end());
        host.prompt(
            targets_.empty() ? std::string{"DOPASUJ Wskaż obiekt wzorcowy:"}
                             : std::format("DOPASUJ Zaznaczonych: {}. Wskaż dla nich obiekt wzorcowy:", targets_.size())
        );
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        const auto picked = host.pickEntity(point);
        if (!picked) {
            host.prompt("DOPASUJ Nie wskazano obiektu. Kliknij bezpośrednio w obiekt [Enter kończy]:");
            return;
        }
        if (source_) {
            apply(host, {*picked});
            host.prompt("DOPASUJ Wskaż obiekty docelowe [Enter kończy]:");
            return;
        }
        if (targets_.empty()) {
            setSource(host, *picked);
            return;
        }
        source_ = *picked;
        const auto count = apply(host, targets_);
        host.prompt(std::format("DOPASUJ Zmieniono obiektów: {}", count));
        markFinished();
    }

private:
    void setSource(ToolHost& host, model::EntityId id) {
        source_ = id;
        host.clearSelection();
        host.prompt("DOPASUJ Wzorzec wybrany. Wskaż obiekty docelowe [Enter kończy]:");
    }

    std::size_t apply(ToolHost& host, const std::vector<model::EntityId>& ids) {
        const auto* source = host.document().findEntity(*source_);
        if (source == nullptr) {
            return 0;
        }
        std::vector<model::Entity> before;
        std::vector<model::Entity> after;
        for (const auto id : ids) {
            const auto* target = host.document().findEntity(id);
            if (target != nullptr && id != *source_) {
                before.push_back(*target);
                after.push_back(matched(*source, *target));
            }
        }
        const auto count = after.size();
        if (count > 0) {
            host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(
                std::move(before), std::move(after), "DOPASUJ"
            ));
        }
        return count;
    }

    std::optional<model::EntityId> source_{};
    std::vector<model::EntityId> targets_{};
};

} // namespace

std::unique_ptr<Tool> makeStretchTool() {
    return std::make_unique<StretchTool>();
}

std::unique_ptr<Tool> makeMatchTool() {
    return std::make_unique<MatchTool>();
}

} // namespace microcad::tools::detail
