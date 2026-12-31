#include <pongocad/io/geo/PlacedMap.hpp>

#include "SamePoint.hpp"

#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Region.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <tuple>
#include <utility>

namespace pongocad::io::geo {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using geo::BoundingBox;
using geo::Vec2;
using Kind = Feature::Kind;

/// Calls visit(line) for every piece of a line or an outline.
template <typename Visit>
void eachPiece(const Feature& feature, Visit visit) {
    if (feature.kind == Kind::Points) {
        return;
    }
    for (const auto& part : feature.parts) {
        for (std::size_t i = 1; i < part.size(); ++i) {
            visit(geo::LineSegment{part[i - 1], part[i]});
        }
        if (feature.kind == Kind::Areas) {
            visit(geo::LineSegment{part.back(), part.front()});
        }
    }
}

double distanceTo(const Feature& feature, const Vec2& point) {
    double out = std::numeric_limits<double>::infinity();
    if (feature.kind == Kind::Points) {
        for (const auto& part : feature.parts) {
            out = std::min(out, part.front().distanceTo(point));
        }
        return out;
    }
    eachPiece(feature, [&](const geo::LineSegment& line) { out = std::min(out, line.distanceToPoint(point)); });
    return out;
}

bool contains(const Feature& feature, const Vec2& point) {
    if (feature.kind != Kind::Areas) {
        return false;
    }
    return std::ranges::count_if(feature.parts, [&](const auto& ring) { return geo::isInsideOutline(ring, point); }) % 2 == 1;
}

bool crosses(const BoundingBox& box, const geo::LineSegment& line) {
    // Cuts off what is outside of each side in turn.
    double from = 0.0;
    double to = 1.0;
    const auto way = line.end - line.start;
    for (const auto& [step, room] : {
             std::pair{-way.x, line.start.x - box.min.x}, std::pair{way.x, box.max.x - line.start.x},
             std::pair{-way.y, line.start.y - box.min.y}, std::pair{way.y, box.max.y - line.start.y},
         }) {
        if (step < 0.0) {
            from = std::max(from, room / step);
        } else if (step > 0.0) {
            to = std::min(to, room / step);
        } else if (room < 0.0) {
            return false;
        }
    }
    return from <= to;
}

double ringArea(const std::vector<Vec2>& ring) noexcept {
    double twice = 0.0;
    for (std::size_t i = 0; i < ring.size(); ++i) { // from the first point: coordinates of maps are large
        twice += (ring[i] - ring.front()).cross(ring[(i + 1) % ring.size()] - ring.front());
    }
    return twice / 2.0;
}

/// Cells about as large as the features.
double cellFor(const std::vector<Feature>& features) {
    double sum = 0.0;
    double farthest = 0.0;
    for (const auto& feature : features) {
        const auto box = feature.boundingBox();
        sum += std::max(box.width(), box.height());
        farthest = std::max({farthest, std::abs(box.min.x), std::abs(box.min.y), std::abs(box.max.x), std::abs(box.max.y)});
    }
    const double usual = features.empty() ? 0.0 : 2.0 * sum / static_cast<double>(features.size());
    constexpr double kMostCells = 1e9; // from the origin, so that their numbers stay exact
    return std::max(usual > 1e-6 ? usual : core::index::SpatialIndex::kDefaultCellSize, farthest / kMostCells);
}

FeatureSet placed(FeatureSet file, const PlacedMap::Place& place) {
    const auto lost = std::erase_if(file.features, [&](Feature& feature) {
        for (auto& part : feature.parts) {
            for (auto& p : part) {
                const auto there = place(p);
                if (!there || !isOnMap(*there)) {
                    return true;
                }
                p = *there;
            }
        }
        return false;
    });
    file.leftOut += lost;
    return file;
}

} // namespace

PlacedMap::PlacedMap(FeatureSet file, const Place& place) : file_{placed(std::move(file), place)}, index_{cellFor(file_.features)} {
    for (std::size_t i = 0; i < file_.features.size(); ++i) {
        const auto box = file_.features[i].boundingBox();
        index_.insert(i, box);
        box_.expandToInclude(box);
    }
}

std::vector<std::size_t> PlacedMap::within(const BoundingBox& area) const {
    const auto keys = index_.query(area);
    return {keys.begin(), keys.end()};
}

std::vector<std::size_t> PlacedMap::at(const Vec2& point, double reach) const {
    const Vec2 around{reach, reach};
    auto out = within({point - around, point + around});
    std::erase_if(out, [&](std::size_t i) { return !contains(features()[i], point) && distanceTo(features()[i], point) > reach; });
    std::ranges::stable_sort(out, {}, [&](std::size_t i) { return std::tuple{features()[i].kind, areaOf(features()[i])}; });
    return out;
}

std::vector<std::size_t> PlacedMap::touching(const BoundingBox& area) const {
    auto out = within(area);
    std::erase_if(out, [&](std::size_t i) {
        const auto& feature = features()[i];
        if (feature.kind == Kind::Points) {
            return std::ranges::none_of(feature.parts, [&](const auto& part) { return area.contains(part.front()); });
        }
        bool touched = contains(feature, area.center());
        eachPiece(feature, [&](const geo::LineSegment& line) { touched = touched || crosses(area, line); });
        return !touched;
    });
    return out;
}

std::vector<model::EntityGeometry> PlacedMap::near(const Vec2& point, double reach) const {
    std::vector<std::pair<double, model::EntityGeometry>> found;
    const Vec2 around{reach, reach};
    const BoundingBox area{point - around, point + around};
    for (const auto i : within(area)) {
        const auto& feature = features()[i];
        if (feature.kind == Kind::Points) {
            for (const auto& part : feature.parts) {
                if (const double distance = part.front().distanceTo(point); distance <= reach) {
                    found.emplace_back(distance, geo::Point{part.front()});
                }
            }
        }
        eachPiece(feature, [&](const geo::LineSegment& line) {
            if (const double distance = line.distanceToPoint(point); distance <= reach) {
                found.emplace_back(distance, line);
            }
        });
    }
    constexpr std::size_t kMost = 64;
    std::ranges::stable_sort(found, {}, [](const auto& one) { return one.first; });
    found.resize(std::min(found.size(), kMost), {0.0, geo::Point{}});
    std::vector<model::EntityGeometry> out;
    out.reserve(found.size());
    for (auto& [distance, geometry] : found) {
        out.push_back(std::move(geometry));
    }
    return out;
}

double areaOf(const Feature& feature) noexcept {
    if (feature.kind != Kind::Areas) {
        return 0.0;
    }
    double out = 0.0;
    for (const auto& ring : feature.parts) {
        const auto around = std::ranges::count_if(feature.parts, [&](const auto& other) {
            return &other != &ring && geo::isInsideOutline(other, ring.front());
        });
        out += (around % 2 == 0 ? 1.0 : -1.0) * std::abs(ringArea(ring));
    }
    return out;
}

std::vector<model::EntityGeometry> objectsOf(const Feature& feature) {
    std::vector<model::EntityGeometry> out;
    std::vector<geo::Polyline> lines;
    for (const auto& part : feature.parts) {
        if (feature.kind == Kind::Points) {
            out.emplace_back(geo::Point{part.front()});
            continue;
        }
        geo::Polyline line;
        line.closed = feature.kind == Kind::Areas;
        for (const auto& p : part) {
            line.vertices.push_back({p, 0.0});
        }
        lines.push_back(std::move(line));
    }
    if (feature.kind == Kind::Areas && lines.size() > 1) { // one object, as its data are told once
        for (std::size_t i = 0; i < lines.size(); ++i) { // holes the other way round, as a region has them
            const auto& ring = feature.parts[i];
            const auto around = std::ranges::count_if(feature.parts, [&](const auto& other) {
                return &other != &ring && geo::isInsideOutline(other, ring.front());
            });
            if ((ringArea(ring) > 0.0) != (around % 2 == 0)) {
                std::ranges::reverse(lines[i].vertices);
            }
        }
        out.emplace_back(geo::Region{std::move(lines)});
        return out;
    }
    std::ranges::move(lines, std::back_inserter(out));
    return out;
}

} // namespace pongocad::io::geo
