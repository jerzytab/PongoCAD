// PRZYTNIJODNOŚNIK: shows only a part of an underlay or of another block.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Flatten.hpp>
#include <microcad/core/geometry/Outline.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/References.hpp>

#include <algorithm>
#include <format>
#include <optional>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

const model::Insert* insertOf(const model::Document& document, model::EntityId id) {
    const auto* entity = document.findEntity(id);
    const auto* insert = entity != nullptr ? std::get_if<model::Insert>(&entity->geometry) : nullptr;
    return insert != nullptr && insert->block ? insert : nullptr;
}

/// The corners of a closed shape, those of its curves close together.
std::vector<geo::Vec2> outlineOf(const model::EntityGeometry& geometry) {
    std::vector<geo::Vec2> out;
    const auto box = model::searchBounds(geometry);
    const double error = (box.width() + box.height()) / 2000.0;
    if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
        auto closed = *polyline;
        closed.closed = true;
        out = geo::flattened(closed, error);
    } else if (const auto* circle = std::get_if<geo::Circle>(&geometry)) {
        out = geo::flattened(geo::Arc{circle->center, circle->radius, {}, {}}, error, true);
    } else if (const auto* ellipse = std::get_if<geo::Ellipse>(&geometry); ellipse != nullptr && ellipse->isFull()) {
        out = geo::flattened(*ellipse, error);
    }
    const auto same = [](const geo::Vec2& a, const geo::Vec2& b) { return geo::areClose(a, b); };
    out.erase(std::ranges::unique(out, same).begin(), out.end());
    while (out.size() > 1 && same(out.front(), out.back())) {
        out.pop_back();
    }
    return out;
}

geo::Polyline closedLine(const std::vector<geo::Vec2>& corners) {
    geo::Polyline line;
    line.closed = true;
    for (const auto& p : corners) {
        line.vertices.emplace_back(p, 0.0);
    }
    return line;
}

std::vector<geo::Vec2> rectangle(const geo::Vec2& a, const geo::Vec2& b) {
    return {a, {b.x, a.y}, b, {a.x, b.y}};
}

class ClipTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::ClipInsert; }
    [[nodiscard]] bool acquiresPoints() const noexcept override {
        return stage_ == Stage::Rectangle || stage_ == Stage::Polygon;
    }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override {
        return stage_ == Stage::Polygon ? lastPoint() : std::nullopt;
    }

    void start(ToolHost& host) override {
        const auto wanted = std::exchange(host.settings().clipReference, {});
        const auto& document = host.document();
        std::vector<model::EntityId> chosen;
        if (wanted.empty()) {
            std::ranges::copy_if(host.selection(), std::back_inserter(chosen), [&](auto id) { return insertOf(document, id) != nullptr; });
        }
        if (chosen.empty()) { // a single underlay needs no pointing at
            for (const auto& entity : document.entities()) {
                const auto* insert = insertOf(document, entity.id);
                if (insert != nullptr && entity.space == document.currentSpace()
                    && (wanted.empty() ? model::isReference(*insert->block) : insert->block->name == wanted)) {
                    chosen.push_back(entity.id);
                }
            }
        }
        if (chosen.size() == 1) {
            take(host, chosen.front());
        } else {
            ask(host, Stage::Object);
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (stage_) {
            case Stage::Object:
                if (const auto id = host.pickEntityOnAnyLayer(point); id && insertOf(host.document(), *id) != nullptr) {
                    take(host, *id);
                } else {
                    host.prompt("PRZYTNIJODNOŚNIK Tu nie ma podkładu ani bloku.");
                    ask(host, Stage::Object);
                }
                break;
            case Stage::Outline: {
                const auto id = host.pickEntityOnAnyLayer(point);
                const auto* entity = id ? host.document().findEntity(*id) : nullptr;
                if (entity == nullptr || !clipTo(host, outlineOf(entity->geometry))) {
                    host.prompt("PRZYTNIJODNOŚNIK Granicą może być polilinia, okrąg albo elipsa, bez przecinających się boków.");
                    ask(host, Stage::Outline);
                }
                break;
            }
            case Stage::Rectangle:
                points_.push_back(point);
                if (points_.size() == 1) {
                    host.prompt("PRZYTNIJODNOŚNIK Wskaż przeciwległy narożnik:");
                } else if (!clipTo(host, rectangle(points_[0], points_[1]))) {
                    points_.pop_back();
                    host.prompt("PRZYTNIJODNOŚNIK Prostokąt musi mieć szerokość i wysokość. Wskaż przeciwległy narożnik:");
                }
                break;
            case Stage::Polygon:
                points_.push_back(point);
                askForCorner(host);
                break;
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        const auto is = [&](std::string_view letter, std::string_view word) { return keyword == letter || keyword == word; };
        if (stage_ == Stage::Polygon && is("C", "COFNIJ")) {
            if (!points_.empty()) {
                points_.pop_back();
            }
            askForCorner(host);
            return true;
        }
        const auto* insert = insertOf(host.document(), object_);
        if (stage_ != Stage::Rectangle || !points_.empty() || insert == nullptr) {
            return false;
        }
        const bool has = insert->clip.isSet();
        if (is("W", "WIELOBOK")) {
            ask(host, Stage::Polygon);
        } else if (is("O", "OBIEKT")) {
            ask(host, Stage::Outline);
        } else if (has && is("U", "USUŃ")) {
            change(host, {}, "Usunięto granicę, widać całość.");
        } else if (has && insert->clip.on && is("N", "NIE")) {
            change(host, {insert->clip.outline, false}, "Widać całość. Granica czeka: opcja Tak znów ją włączy.");
        } else if (has && !insert->clip.on && is("T", "TAK")) {
            change(host, {insert->clip.outline, true}, "Granica znów działa.");
        } else {
            return false;
        }
        return true;
    }

    void finish(ToolHost& host) override {
        if (stage_ != Stage::Polygon || points_.empty()) {
            Tool::finish(host);
        } else if (!clipTo(host, points_)) {
            host.prompt("PRZYTNIJODNOŚNIK Wielobok musi mieć co najmniej 3 wierzchołki, a jego boki nie mogą się przecinać.");
            askForCorner(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (const auto* insert = stage_ != Stage::Object ? insertOf(document, object_) : nullptr; insert != nullptr && insert->clip.isSet()) {
            out.shapes.push_back({closedLine(insert->clipOutline()), PreviewStyle::Guide});
        }
        if (!points_.empty()) {
            auto corners = points_;
            corners.push_back(target);
            out.shapes.push_back({closedLine(stage_ == Stage::Rectangle ? rectangle(points_[0], target) : corners)});
        }
        return out;
    }

private:
    enum class Stage { Object, Rectangle, Polygon, Outline };

    void take(ToolHost& host, model::EntityId id) {
        object_ = id;
        ask(host, Stage::Rectangle);
    }

    /// False when the corners make no outline.
    bool clipTo(ToolHost& host, std::vector<geo::Vec2> corners) {
        const auto* insert = insertOf(host.document(), object_);
        if (insert == nullptr) { // taken away by undo
            ask(host, Stage::Object);
            return true;
        }
        std::ranges::transform(corners, corners.begin(), [&](const geo::Vec2& p) { return insert->toBlock(p); });
        if (!geo::isSimpleOutline(corners)) {
            return false;
        }
        change(host, {std::move(corners), true}, std::format("Przycięto „{}”.", insert->blockName()));
        return true;
    }

    void change(ToolHost& host, model::InsertClip clip, const std::string& done) {
        const auto before = *host.document().findEntity(object_);
        auto after = before;
        std::get<model::Insert>(after.geometry).clip = std::move(clip);
        host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(
            std::vector{before}, std::vector{std::move(after)}, "PRZYTNIJODNOŚNIK"
        ));
        host.prompt("PRZYTNIJODNOŚNIK " + done);
        markFinished();
    }

    void askForCorner(ToolHost& host) const {
        host.prompt(
            points_.empty()       ? "PRZYTNIJODNOŚNIK Wskaż pierwszy wierzchołek wieloboku:"
            : points_.size() < 3 ? "PRZYTNIJODNOŚNIK Wskaż następny wierzchołek lub [Cofnij (C)]:"
                                 : "PRZYTNIJODNOŚNIK Wskaż następny wierzchołek lub [Cofnij (C)], Enter kończy:"
        );
    }

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        points_.clear();
        if (stage == Stage::Object) {
            host.prompt("PRZYTNIJODNOŚNIK Wybierz podkład lub blok:");
        } else if (stage == Stage::Outline) {
            host.prompt("PRZYTNIJODNOŚNIK Wybierz polilinię, okrąg lub elipsę:");
        } else if (stage == Stage::Polygon) {
            askForCorner(host);
        } else {
            const auto& insert = *insertOf(host.document(), object_);
            host.prompt(std::format(
                "PRZYTNIJODNOŚNIK „{}”: wskaż pierwszy narożnik widocznej części lub [Wielobok (W)/Obiekt (O){}]:", insert.blockName(),
                !insert.clip.isSet() ? "" : insert.clip.on ? "/Nie przycinaj (N)/Usuń granicę (U)" : "/Tak, przycinaj (T)/Usuń granicę (U)"
            ));
        }
    }

    Stage stage_{Stage::Object};
    model::EntityId object_{};
};

} // namespace

std::unique_ptr<Tool> makeClipTool() {
    return std::make_unique<ClipTool>();
}

} // namespace microcad::tools::detail
