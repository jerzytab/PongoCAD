#include <microcad/tools/ArrayForm.hpp>

#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

namespace microcad::tools {

namespace geo = core::geometry;
namespace model = core::model;
using core::commands::AddEntitiesCommand;

namespace {

bool isFull(double degrees) {
    return geo::isZero(std::abs(degrees) - 360.0);
}

} // namespace

model::EntityGeometry ArrayPlacement::of(const model::EntityGeometry& geometry) const {
    const auto turned = turn.radians() == 0.0 ? geometry : model::rotateGeometry(geometry, centre, turn);
    return model::translateGeometry(turned, delta);
}

std::unique_ptr<core::commands::Command> arrayCommand(
    const model::Document& document, std::span<const model::EntityId> objects, std::span<const ArrayPlacement> placements
) {
    std::vector<AddEntitiesCommand::NewEntitySpec> specs;
    const auto ids = model::inDrawOrder(document, objects);
    for (const auto& placement : placements) {
        for (const auto id : ids) {
            if (const auto* entity = document.findEntity(id)) {
                specs.push_back(AddEntitiesCommand::NewEntitySpec::like(*entity, placement.of(entity->geometry)));
            }
        }
    }
    return specs.empty() ? nullptr : std::make_unique<AddEntitiesCommand>(std::move(specs), "ARRAY");
}

ArrayForm ArrayForm::completed() const {
    auto out = *this;
    switch (method) {
        case Method::CountAndFill:
            // A full circle has no last item on top of the first.
            out.step = count > 1 ? fill / (isFull(fill) ? count : count - 1) : 0.0;
            break;
        case Method::CountAndStep:
            out.fill = isFull(step * count) ? step * count : step * (count - 1);
            break;
        case Method::FillAndStep: {
            out.step = std::copysign(step, fill);
            const double steps = geo::isZero(step) ? 0.0 : std::floor(std::abs(fill / step) + 1e-6);
            const bool closes = isFull(fill) && geo::isZero(steps * std::abs(step) - 360.0);
            out.count = static_cast<int>(std::min(steps, static_cast<double>(kMostArrayed) + 1.0)) + (closes ? 0 : 1);
            break;
        }
    }
    return out;
}

const char* ArrayForm::problem(std::size_t objects) const {
    if (objects == 0) {
        return "Select the objects to array.";
    }
    const auto whole = completed();
    if (!polar && ((columns > 1 && geo::isZero(columnSpacing)) || (rows > 1 && geo::isZero(rowSpacing)))) {
        return "The spacing cannot be zero, the copies would lie on each other.";
    }
    if (polar && (geo::isZero(whole.step) || (method != Method::CountAndStep && geo::isZero(fill))) && whole.count > 1) {
        return "The angle cannot be zero, the copies would lie on each other.";
    }
    const auto items = polar ? static_cast<std::size_t>(std::max(whole.count, 0))
                             : static_cast<std::size_t>(rows) * static_cast<std::size_t>(columns);
    if (items < 2) {
        return "An array needs at least 2 items.";
    }
    return items - 1 > kMostArrayed / objects ? "Too many objects for one array." : nullptr;
}

std::vector<ArrayPlacement> ArrayForm::placements(const model::Ucs& ucs, const geo::Vec2& middle) const {
    std::vector<ArrayPlacement> out;
    if (!polar) {
        const auto turn = geo::Angle::fromDegrees(angle);
        for (int row = 0; row < rows; ++row) {
            for (int column = 0; column < columns; ++column) {
                if (row > 0 || column > 0) {
                    const geo::Vec2 offset{column * columnSpacing, row * rowSpacing};
                    out.push_back({{}, {}, ucs.directionToWorld(offset.rotated(turn))});
                }
            }
        }
        return out;
    }
    const auto whole = completed();
    const auto held = base.value_or(middle);
    for (int i = 1; i < whole.count; ++i) {
        const auto turn = geo::Angle::fromDegrees(whole.step * i);
        out.push_back(turnItems ? ArrayPlacement{centre, turn, {}} : ArrayPlacement{{}, {}, held.rotatedAround(centre, turn) - held});
    }
    return out;
}

geo::Vec2 middleOf(const model::Document& document, std::span<const model::EntityId> objects) {
    geo::BoundingBox box;
    std::optional<geo::Vec2> grip;
    for (const auto id : objects) {
        if (const auto* entity = document.findEntity(id)) {
            box.expandToInclude(entity->boundingBox());
            if (const auto grips = model::computeGripPoints(entity->geometry); !grip && !grips.empty()) {
                grip = grips.front(); // construction lines have no box
            }
        }
    }
    return box.isValid() ? box.center() : grip.value_or(geo::Vec2{});
}

std::size_t pointsFor(ArrayPick pick) noexcept {
    switch (pick) {
        case ArrayPick::Objects:
        case ArrayPick::Preview:
            return 0;
        case ArrayPick::Centre:
        case ArrayPick::Base:
            return 1;
        default:
            return 2;
    }
}

void takePoints(ArrayForm& form, ArrayPick pick, std::span<const geo::Vec2> points, const model::Ucs& ucs) {
    if (points.empty() || points.size() < pointsFor(pick)) {
        return;
    }
    const auto across = points.back() - points.front();
    const auto offset = ucs.directionFromWorld(across).rotated(geo::Angle::fromDegrees(-form.angle));
    /// Of the smaller turn from the first point to the second, seen from the centre.
    const auto turned = [&] {
        const auto from = points.front() - form.centre;
        const auto to = points.back() - form.centre;
        return geo::Angle::fromRadians(std::atan2(from.cross(to), from.dot(to))).degrees();
    };
    switch (pick) {
        case ArrayPick::Spacings:
            form.columnSpacing = offset.x;
            form.rowSpacing = offset.y;
            break;
        case ArrayPick::RowSpacing:
            form.rowSpacing = std::copysign(offset.length(), offset.y);
            break;
        case ArrayPick::ColumnSpacing:
            form.columnSpacing = std::copysign(offset.length(), offset.x);
            break;
        case ArrayPick::Angle:
            form.angle = ucs.directionFromWorld(across).angle().degrees();
            break;
        case ArrayPick::Centre:
            form.centre = points.front();
            break;
        case ArrayPick::Fill:
            form.fill = turned();
            break;
        case ArrayPick::Step:
            form.step = turned();
            break;
        case ArrayPick::Base:
            form.base = points.front();
            break;
        case ArrayPick::Objects:
        case ArrayPick::Preview:
            break;
    }
}

} // namespace microcad::tools
