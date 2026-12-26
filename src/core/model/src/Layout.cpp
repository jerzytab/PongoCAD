#include <pongocad/core/model/Layout.hpp>

#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <format>
#include <iterator>

namespace pongocad::core::model {

namespace geo = geometry;

geo::BoundingBox Layout::sheet() const noexcept {
    return {{0.0, 0.0}, {width, height}};
}

geo::BoundingBox Layout::printable() const noexcept {
    const double inset = std::min({margin, 0.4 * width, 0.4 * height});
    return {{inset, inset}, {width - inset, height - inset}};
}

const LayerLook* findLook(std::span<const LayerLook> looks, LayerId layer) noexcept {
    const auto it = std::ranges::lower_bound(looks, layer, {}, &LayerLook::layer);
    return it != looks.end() && it->layer == layer ? &*it : nullptr;
}

void SheetView::setLook(LayerLook look) {
    std::erase_if(looks, [&](const LayerLook& other) { return other.layer == look.layer; });
    if (look.isSet()) {
        looks.insert(std::ranges::lower_bound(looks, look.layer, {}, &LayerLook::layer), look);
    }
}

geo::Vec2 SheetView::toModel(const geo::Vec2& sheet) const noexcept {
    return viewCenter + (sheet - center) / scale;
}

geo::Vec2 SheetView::toSheet(const geo::Vec2& model) const noexcept {
    return center + (model - viewCenter) * scale;
}

geo::BoundingBox SheetView::boundingBox() const noexcept {
    const geo::Vec2 half{width / 2.0, height / 2.0};
    return {center - half, center + half};
}

geo::BoundingBox SheetView::modelBox() const noexcept {
    const auto frame = boundingBox();
    return {toModel(frame.min), toModel(frame.max)};
}

std::vector<geo::Vec2> SheetView::corners() const {
    if (!isClipped()) {
        const auto frame = boundingBox();
        return {frame.min, {frame.max.x, frame.min.y}, frame.max, {frame.min.x, frame.max.y}};
    }
    auto out = clip;
    std::ranges::for_each(out, [&](geo::Vec2& p) { p += center; });
    return out;
}

geo::Polyline SheetView::outline() const {
    geo::Polyline out;
    out.closed = true;
    for (const auto& p : corners()) {
        out.vertices.emplace_back(p, 0.0);
    }
    return out;
}

bool SheetView::contains(const geo::Vec2& sheet) const {
    return boundingBox().contains(sheet) && (!isClipped() || geo::isInsideOutline(corners(), sheet));
}

SheetView SheetView::clippedTo(const std::vector<geo::Vec2>& corners) const {
    const auto box = geo::BoundingBox::fromPoints(corners);
    auto out = *this;
    out.center = box.center();
    out.width = box.width();
    out.height = box.height();
    out.viewCenter = toModel(out.center);
    out.clip.clear();
    const auto atCorner = [&](const geo::Vec2& p) {
        return (geo::isClose(p.x, box.min.x) || geo::isClose(p.x, box.max.x)) && (geo::isClose(p.y, box.min.y) || geo::isClose(p.y, box.max.y));
    };
    if (corners.size() == 4 && std::ranges::all_of(corners, atCorner)) {
        return out; // a rectangle
    }
    for (const auto& p : corners) {
        out.clip.push_back(p - out.center);
    }
    return out;
}

void SheetView::resize(double newWidth, double newHeight) {
    for (auto& p : clip) {
        p = {p.x * newWidth / width, p.y * newHeight / height};
    }
    width = newWidth;
    height = newHeight;
}

std::vector<geo::Vec2> SheetView::gripPoints() const {
    auto out = corners();
    out.insert(out.begin(), center);
    return out;
}

SheetView SheetView::withGripMoved(std::size_t index, const geo::Vec2& position) const {
    auto moved = *this;
    if (index == 0) {
        moved.center = position;
        return moved;
    }
    auto frame = corners();
    if (index > frame.size()) {
        return moved;
    }
    if (isClipped()) {
        frame[index - 1] = position;
        return geo::isSimpleOutline(frame) ? clippedTo(frame) : moved;
    }
    const auto opposite = frame[(index + 1) % 4];
    if (geo::isZero(position.x - opposite.x) || geo::isZero(position.y - opposite.y)) {
        return moved;
    }
    const auto box = geo::BoundingBox::fromTwoPoints(position, opposite);
    return clippedTo({box.min, {box.max.x, box.min.y}, box.max, {box.min.x, box.max.y}});
}

SheetView SheetView::showing(const geo::BoundingBox& box) const {
    auto view = *this;
    if (!box.isValid()) {
        return view;
    }
    view.viewCenter = box.center();
    const double across = box.width() > geo::kDefaultEps ? width / box.width() : 0.0;
    const double up = box.height() > geo::kDefaultEps ? height / box.height() : 0.0;
    if (across <= 0.0 && up <= 0.0) {
        return view; // a single point has no size to fit
    }
    const double fits = across <= 0.0 ? up : (up <= 0.0 ? across : std::min(across, up));
    view.scale = fits;
    for (const double standard : standardScales()) {
        if (standard <= fits * (1.0 + 1e-9)) {
            view.scale = standard;
            break;
        }
    }
    return view;
}

std::vector<geo::BoundingBox> dividedFrame(const geo::BoundingBox& frame, std::size_t count, ViewArrangement arrangement) {
    constexpr double kGap = 5.0;
    const double gap = std::min(kGap, 0.05 * std::min(frame.width(), frame.height()));
    // From the left, or from the top when `down`.
    const auto split = [gap](const geo::BoundingBox& box, std::size_t parts, bool down) {
        const double whole = down ? box.height() : box.width();
        const double each = (whole - gap * static_cast<double>(parts - 1)) / static_cast<double>(parts);
        std::vector<geo::BoundingBox> out;
        for (std::size_t i = 0; i < parts; ++i) {
            const double from = static_cast<double>(i) * (each + gap);
            out.push_back(
                down ? geo::BoundingBox{{box.min.x, box.max.y - from - each}, {box.max.x, box.max.y - from}}
                     : geo::BoundingBox{{box.min.x + from, box.min.y}, {box.min.x + from + each, box.max.y}}
            );
        }
        return out;
    };
    switch (arrangement) {
        case ViewArrangement::Columns:
            return split(frame, count, false);
        case ViewArrangement::Rows:
            return split(frame, count, true);
        case ViewArrangement::Grid: {
            std::vector<geo::BoundingBox> out;
            for (const auto& row : split(frame, (count + 1) / 2, true)) {
                std::ranges::copy(split(row, 2, false), std::back_inserter(out));
            }
            return out;
        }
        default:
            break;
    }
    const bool above = arrangement == ViewArrangement::LargeTop || arrangement == ViewArrangement::LargeBottom;
    const bool first = arrangement == ViewArrangement::LargeLeft || arrangement == ViewArrangement::LargeTop;
    const auto halves = split(frame, 2, above);
    std::vector<geo::BoundingBox> out{first ? halves[0] : halves[1]};
    std::ranges::copy(split(first ? halves[1] : halves[0], count - 1, !above), std::back_inserter(out));
    return out;
}

geo::Vec2 SheetView::closestPoint(const geo::Vec2& point) const {
    const auto frame = corners();
    geo::Vec2 best = frame.front();
    for (std::size_t i = 0; i < frame.size(); ++i) {
        const auto candidate = geo::LineSegment{frame[i], frame[(i + 1) % frame.size()]}.closestPoint(point);
        if (candidate.distanceTo(point) < best.distanceTo(point)) {
            best = candidate;
        }
    }
    return best;
}

double SheetView::distanceToPoint(const geo::Vec2& point) const {
    return closestPoint(point).distanceTo(point);
}

std::span<const PaperSize> paperSizes() noexcept {
    static constexpr std::array kSizes{
        PaperSize{"A4", 210.0, 297.0}, PaperSize{"A3", 297.0, 420.0}, PaperSize{"A2", 420.0, 594.0},
        PaperSize{"A1", 594.0, 841.0}, PaperSize{"A0", 841.0, 1189.0},
    };
    return kSizes;
}

std::span<const double> standardScales() noexcept {
    static constexpr std::array kScales{
        10.0, 5.0, 2.0, 1.0, 1.0 / 2.0, 1.0 / 5.0, 1.0 / 10.0, 1.0 / 20.0, 1.0 / 25.0, 1.0 / 50.0, 1.0 / 100.0,
        1.0 / 200.0, 1.0 / 250.0, 1.0 / 500.0, 1.0 / 1000.0, 1.0 / 2000.0, 1.0 / 5000.0,
    };
    return kScales;
}

std::string scaleText(double scale) {
    const auto number = [](double value) {
        const double whole = std::round(value);
        auto text = geo::isClose(value, whole, 1e-6 * whole) ? std::format("{:.0f}", whole) : std::format("{:.4g}", value);
        std::ranges::replace(text, '.', ',');
        return text;
    };
    return scale >= 1.0 ? number(scale) + ":1" : "1:" + number(1.0 / scale);
}

std::optional<double> parseScale(std::string_view text) {
    const auto number = [](std::string_view part) -> std::optional<double> {
        std::string digits;
        for (const char c : part) {
            if (c != ' ') {
                digits += c == ',' ? '.' : c;
            }
        }
        double value = 0.0;
        const auto read = std::from_chars(digits.data(), digits.data() + digits.size(), value);
        if (read.ec != std::errc{} || read.ptr != digits.data() + digits.size() || !std::isfinite(value) || value <= 0.0) {
            return std::nullopt;
        }
        return value;
    };
    const auto colon = text.find(':');
    const auto paper = number(text.substr(0, colon));
    const auto model = colon == std::string_view::npos ? std::optional{1.0} : number(text.substr(colon + 1));
    if (!paper || !model) {
        return std::nullopt;
    }
    const double scale = *paper / *model;
    return scale >= 1e-9 && scale <= 1e9 ? std::optional{scale} : std::nullopt;
}

} // namespace pongocad::core::model
