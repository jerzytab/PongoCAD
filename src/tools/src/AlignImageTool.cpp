// DOPASUJOBRAZ: two places known both on a picture and in the drawing put the
// picture where it belongs, with its scale and rotation.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <array>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

const model::RasterImage* imageOf(const model::Document& document, model::EntityId id) {
    const auto* entity = document.findEntity(id);
    return entity != nullptr ? std::get_if<model::RasterImage>(&entity->geometry) : nullptr;
}

/// points: from, to, from, to. With one pair the picture only moves.
model::RasterImage aligned(const model::RasterImage& image, const std::vector<geo::Vec2>& points) {
    geo::Vec2 turn{1.0, 0.0}; // the rotation and the scale together
    if (points.size() >= 4) {
        const auto from = points[2] - points[0];
        const auto to = points[3] - points[1];
        turn = geo::Vec2{from.dot(to), from.cross(to)} / from.lengthSquared();
    }
    return image.withPointsMoved([&](const geo::Vec2& p) {
        const auto d = p - points[0];
        return points[1] + geo::Vec2{d.x * turn.x - d.y * turn.y, d.x * turn.y + d.y * turn.x};
    });
}

class AlignImageTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::AlignImage; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return image_.isValid(); }

    void start(ToolHost& host) override {
        const auto& document = host.document();
        std::vector<model::EntityId> chosen;
        for (const auto id : host.selection()) {
            if (imageOf(document, id) != nullptr) {
                chosen.push_back(id);
            }
        }
        if (chosen.empty()) { // the only one needs no pointing at
            for (const auto& entity : document.entities()) {
                if (entity.space == document.currentSpace() && imageOf(document, entity.id) != nullptr) {
                    chosen.push_back(entity.id);
                }
            }
        }
        if (chosen.empty()) {
            host.prompt("DOPASUJOBRAZ Na rysunku nie ma obrazu. Wstawisz go poleceniem DOŁĄCZOBRAZ.");
            markFinished();
            return;
        }
        if (chosen.size() == 1) {
            image_ = chosen.front();
        }
        ask(host);
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (!image_.isValid()) {
            if (const auto id = host.pickEntityOnAnyLayer(point); id && imageOf(host.document(), *id) != nullptr) {
                image_ = *id;
            } else {
                host.prompt("DOPASUJOBRAZ Tu nie ma obrazu.");
            }
            ask(host);
            return;
        }
        const bool second = points_.size() >= 2;
        if (second && geo::areClose(point, points_[points_.size() - 2])) {
            host.prompt("DOPASUJOBRAZ Drugi punkt musi leżeć gdzie indziej niż pierwszy.");
            return;
        }
        points_.push_back(point);
        if (points_.size() == 4) {
            apply(host);
        } else {
            ask(host);
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if ((keyword != "C" && keyword != "COFNIJ") || points_.empty()) {
            return false;
        }
        points_.pop_back();
        ask(host);
        return true;
    }

    void finish(ToolHost& host) override {
        if (points_.size() == 2) {
            apply(host);
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document, std::span<const model::EntityId> /*selection*/, const geo::Vec2& target
    ) const override {
        ToolPreview out;
        const auto* image = imageOf(document, image_);
        if (image == nullptr || points_.empty()) {
            return out;
        }
        auto points = points_;
        if (points.size() % 2 == 1) {
            points.push_back(target);
        }
        for (std::size_t i = 0; i + 1 < points.size(); i += 2) {
            out.shapes.push_back({geo::LineSegment{points[i], points[i + 1]}, PreviewStyle::Guide});
        }
        if (points.size() < 4 || !geo::areClose(points[1], points[3])) {
            out.shapes.push_back({aligned(*image, points), PreviewStyle::Ghost});
        }
        return out;
    }

private:
    void apply(ToolHost& host) {
        const auto* entity = host.document().findEntity(image_);
        if (entity == nullptr || imageOf(host.document(), image_) == nullptr) { // taken away by undo
            markFinished();
            return;
        }
        auto after = *entity;
        const auto before = std::get<model::RasterImage>(entity->geometry);
        const auto image = aligned(before, points_);
        after.geometry = image;
        host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(std::vector{*entity}, std::vector{std::move(after)}, "DOPASUJOBRAZ"));
        if (points_.size() == 4) {
            const auto turn = image.rotation() - before.rotation();
            host.prompt(std::format(
                "DOPASUJOBRAZ Obraz dopasowany: skala {:.6g}, obrót {:.4f}°, szerokość {}.", image.width() / before.width(),
                geo::Angle::fromRadians(std::remainder(turn.radians(), geo::kTwoPi)).degrees(), shownLength(host.document(), image.width())
            ));
        } else {
            host.prompt("DOPASUJOBRAZ Obraz przesunięty.");
        }
        markFinished();
    }

    void ask(ToolHost& host) const {
        static constexpr std::array kQuestions{
            "DOPASUJOBRAZ Wskaż na obrazie pierwszy znany punkt:",
            "DOPASUJOBRAZ Wskaż na rysunku, gdzie ten punkt ma leżeć, albo wpisz jego współrzędne:",
            "DOPASUJOBRAZ Wskaż na obrazie drugi znany punkt, najlepiej daleko od pierwszego, lub [Cofnij (C)], Enter tylko przesuwa:",
            "DOPASUJOBRAZ Wskaż na rysunku, gdzie drugi punkt ma leżeć, albo wpisz jego współrzędne:",
        };
        host.prompt(image_.isValid() ? kQuestions[points_.size()] : "DOPASUJOBRAZ Wybierz ramkę obrazu:");
    }

    model::EntityId image_{};
};

} // namespace

std::unique_ptr<Tool> makeAlignImageTool() {
    return std::make_unique<AlignImageTool>();
}

} // namespace microcad::tools::detail
