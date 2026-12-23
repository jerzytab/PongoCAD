// PRZYTNIJODNOŚNIK, PRZYTNIJOBRAZ: shows only a part of an underlay, of another
// block or of a picture.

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

/// What can be clipped: a block or a picture.
class Clipped {
public:
    Clipped(const model::Document& document, model::EntityId id) {
        const auto* entity = document.findEntity(id);
        insert_ = entity != nullptr ? std::get_if<model::Insert>(&entity->geometry) : nullptr;
        image_ = entity != nullptr ? std::get_if<model::RasterImage>(&entity->geometry) : nullptr;
        if (insert_ != nullptr && !insert_->block) {
            insert_ = nullptr;
        }
    }

    explicit operator bool() const noexcept { return insert_ != nullptr || image_ != nullptr; }
    [[nodiscard]] bool isImage() const noexcept { return image_ != nullptr; }
    [[nodiscard]] bool isUnderlay() const noexcept { return image_ != nullptr || (insert_ != nullptr && model::isReference(*insert_->block)); }
    [[nodiscard]] const model::InsertClip& clip() const noexcept { return image_ != nullptr ? image_->clip : insert_->clip; }
    [[nodiscard]] std::vector<geo::Vec2> outline() const { return image_ != nullptr ? image_->clipOutline() : insert_->clipOutline(); }
    [[nodiscard]] geo::Vec2 inside(const geo::Vec2& p) const { return image_ != nullptr ? image_->toImage(p) : insert_->toBlock(p); }
    [[nodiscard]] std::string name() const { return image_ != nullptr ? image_->fileName() : insert_->blockName(); }
    /// ToolSettings::clipReference
    [[nodiscard]] const std::string& key() const { return image_ != nullptr ? image_->file : insert_->blockName(); }

private:
    const model::Insert* insert_{nullptr};
    const model::RasterImage* image_{nullptr};
};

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
    explicit ClipTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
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
            std::ranges::copy_if(host.selection(), std::back_inserter(chosen), [&](auto id) { return takes({document, id}); });
        }
        if (chosen.empty()) { // a single underlay needs no pointing at
            for (const auto& entity : document.entities()) {
                const Clipped one{document, entity.id};
                if (takes(one) && entity.space == document.currentSpace() && (wanted.empty() ? one.isUnderlay() : one.key() == wanted)) {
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
                if (const auto id = host.pickEntityOnAnyLayer(point); id && takes({host.document(), *id})) {
                    take(host, *id);
                } else {
                    say(host, kind_ == ToolKind::ClipImage ? "There is no image here." : "There is no underlay or block here.");
                    ask(host, Stage::Object);
                }
                break;
            case Stage::Outline: {
                const auto id = host.pickEntityOnAnyLayer(point);
                const auto* entity = id ? host.document().findEntity(*id) : nullptr;
                if (entity == nullptr || !clipTo(host, outlineOf(entity->geometry))) {
                    say(host, "The boundary can be a polyline, circle or ellipse whose sides do not cross.");
                    ask(host, Stage::Outline);
                }
                break;
            }
            case Stage::Rectangle:
                points_.push_back(point);
                if (points_.size() == 1) {
                    say(host, "Specify the opposite corner:");
                } else if (!clipTo(host, rectangle(points_[0], points_[1]))) {
                    points_.pop_back();
                    say(host, "The rectangle needs a width and a height. Specify the opposite corner:");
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
        const Clipped object{host.document(), object_};
        if (stage_ != Stage::Rectangle || !points_.empty() || !object) {
            return false;
        }
        const auto clip = object.clip();
        const bool has = clip.isSet();
        if (is("W", "WIELOBOK")) {
            ask(host, Stage::Polygon);
        } else if (is("O", "OBIEKT")) {
            ask(host, Stage::Outline);
        } else if (has && is("U", "USUŃ")) {
            change(host, {}, "Boundary removed, everything is visible.");
        } else if (has && clip.on && is("N", "NIE")) {
            change(host, {clip.outline, false}, "Everything is visible. The boundary is kept: the option Yes turns it on again.");
        } else if (has && !clip.on && is("T", "TAK")) {
            change(host, {clip.outline, true}, "The boundary works again.");
        } else {
            return false;
        }
        return true;
    }

    void finish(ToolHost& host) override {
        if (stage_ != Stage::Polygon || points_.empty()) {
            Tool::finish(host);
        } else if (!clipTo(host, points_)) {
            say(host, "The polygon needs at least 3 vertices and its sides must not cross.");
            askForCorner(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (const Clipped object{document, object_}; stage_ != Stage::Object && object && object.clip().isSet()) {
            out.shapes.push_back({closedLine(object.outline()), PreviewStyle::Guide});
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

    [[nodiscard]] bool takes(const Clipped& object) const { return object && (kind_ == ToolKind::ClipInsert || object.isImage()); }

    void say(ToolHost& host, const Message& text) const {
        host.prompt(msg("{} {}", kind_ == ToolKind::ClipImage ? "PRZYTNIJOBRAZ" : "PRZYTNIJODNOŚNIK", text));
    }

    void take(ToolHost& host, model::EntityId id) {
        object_ = id;
        ask(host, Stage::Rectangle);
    }

    /// False when the corners make no outline.
    bool clipTo(ToolHost& host, std::vector<geo::Vec2> corners) {
        const Clipped object{host.document(), object_};
        if (!object) { // taken away by undo
            ask(host, Stage::Object);
            return true;
        }
        std::ranges::transform(corners, corners.begin(), [&](const geo::Vec2& p) { return object.inside(p); });
        if (!geo::isSimpleOutline(corners)) {
            return false;
        }
        change(host, {std::move(corners), true}, msg("Clipped “{}”.", object.name()));
        return true;
    }

    void change(ToolHost& host, model::InsertClip clip, const Message& done) {
        const auto before = *host.document().findEntity(object_);
        auto after = before;
        if (auto* image = std::get_if<model::RasterImage>(&after.geometry)) {
            image->clip = std::move(clip);
        } else {
            std::get<model::Insert>(after.geometry).clip = std::move(clip);
        }
        host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(
            std::vector{before}, std::vector{std::move(after)}, "PRZYTNIJODNOŚNIK"
        ));
        say(host, done);
        markFinished();
    }

    void askForCorner(ToolHost& host) const {
        say(
            host, points_.empty() ? "Specify the first vertex of the polygon:"
            : points_.size() < 3 ? "Specify the next vertex or [Undo (U)]:"
                                 : "Specify the next vertex or [Undo (U)], Enter finishes:"
        );
    }

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        points_.clear();
        if (stage == Stage::Object) {
            say(host, kind_ == ToolKind::ClipImage ? "Select the frame of an image:" : "Select an underlay, a block or the frame of an image:");
        } else if (stage == Stage::Outline) {
            say(host, "Select a polyline, circle or ellipse:");
        } else if (stage == Stage::Polygon) {
            askForCorner(host);
        } else {
            const Clipped object{host.document(), object_};
            const auto& clip = object.clip();
            say(host, msg(
                "“{}”: specify the first corner of the visible part or [Polygon (P)/Object (O){}]:", object.name(),
                !clip.isSet() ? "" : clip.on ? "/No clipping (N)/Delete boundary (D)" : "/Yes, clip (Y)/Delete boundary (D)"
            ));
        }
    }

    ToolKind kind_;
    Stage stage_{Stage::Object};
    model::EntityId object_{};
};

} // namespace

std::unique_ptr<Tool> makeClipTool(ToolKind kind) {
    return std::make_unique<ClipTool>(kind);
}

} // namespace microcad::tools::detail
