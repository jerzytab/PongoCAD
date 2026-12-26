#include <pongocad/core/geometry/Dimension.hpp>

#include <pongocad/core/geometry/Intersections.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <cmath>
#include <format>
#include <utility>

namespace pongocad::core::geometry {

namespace {

/// The style's sizes in drawing units.
struct Sizes {
    Sizes(const DimensionStyle& s, const Annotation& annotation) noexcept
        : text{s.shownTextHeight(annotation)},
          arrow{s.arrowSize * s.shownScale(annotation)},
          offset{s.extensionOffset * s.shownScale(annotation)},
          beyond{s.extensionBeyond * s.shownScale(annotation)},
          gap{s.textGap * s.shownScale(annotation)},
          ticks{s.arrow == DimensionArrow::Oblique} {}

    double text;
    double arrow;
    double offset;
    double beyond;
    double gap;
    bool ticks;
    std::optional<Angle> textAngle{};
};

/// How far a break may be from the line it is in.
constexpr double kBreakReach = 1e-5;

Vec2 directionOr(const Vec2& v, const Vec2& fallback) noexcept {
    return v.length() > kDefaultEps ? v.normalized() : fallback;
}

/// The dimension line of a Linear or Aligned dimension.
struct Span {
    Vec2 from;
    Vec2 along; ///< from the first end to the second
    double length;
};

Span linearSpan(const Dimension& d) noexcept {
    const auto axis = d.kind == DimensionKind::Aligned ? directionOr(d.second - d.first, Vec2{1.0, 0.0})
                                                       : Vec2::fromPolar(1.0, d.rotation);
    const auto up = axis.perpCcw();
    // How far extension lines go aside on their way to the dimension line.
    const double aside = d.slant.radians() == 0.0 ? 0.0 : 1.0 / std::tan(d.slant.radians());
    const auto foot = [&](const Vec2& p) {
        const double height = (d.linePoint - p).dot(up);
        return p + up * height + axis * (height * aside);
    };
    const auto from = foot(d.first);
    const auto to = foot(d.second);
    return Span{from, directionOr(to - from, axis), from.distanceTo(to)};
}

/// The dimension arc of an Angular dimension, counter-clockwise.
struct Sector {
    double radius;
    double start; ///< radians
    double sweep;
    bool endsAtSecond;
};

Sector sectorOf(const Dimension& d) noexcept {
    const auto a = (d.first - d.vertex).angle();
    const auto b = (d.second - d.vertex).angle();
    const auto at = (d.linePoint - d.vertex).angle();
    const double radius = d.vertex.distanceTo(d.linePoint);
    const double sweep = ccwSweepRadians(a, b);
    if (isAngleOnCcwSweep(at, a, b)) {
        return Sector{radius, a.radians(), sweep, true};
    }
    return Sector{radius, b.radians(), kTwoPi - sweep, false};
}

/// Where things go along a dimension line that runs from 0 to `length`.
struct Layout {
    double text;  ///< middle of the text
    double from;  ///< the line actually drawn
    double to;
    bool arrowsOutside;
};

Layout fit(double length, double textWidth, std::optional<double> textAt, const Sizes& s) noexcept {
    const double textRoom = textWidth + 2.0 * s.gap;
    const bool textFits = length >= textRoom;
    Layout out{0.5 * length, 0.0, length, false};
    if (!s.ticks) {
        out.arrowsOutside = length < (textFits && !textAt ? textRoom + 2.0 * s.arrow : 3.0 * s.arrow);
    }
    const double tail = out.arrowsOutside ? 2.0 * s.arrow : 0.0;
    if (textAt) {
        out.text = *textAt;
    } else if (!textFits) {
        out.text = length + tail + s.gap + 0.5 * textWidth;
    }
    out.from = std::min(-tail, out.text - 0.5 * textWidth);
    out.to = std::max(length + tail, out.text + 0.5 * textWidth);
    if (out.text > 0.0 && out.text < length) {
        // Text over the line itself never makes it longer.
        out.from = -tail;
        out.to = length + tail;
    }
    return out;
}

/// `towards` points from the tip into the body.
void addArrow(DimensionParts& out, const Vec2& tip, const Vec2& towards, const Sizes& s) {
    out.arrows.push_back(arrowTriangle(tip, towards, s.arrow));
}

void addTick(DimensionParts& out, const Vec2& at, const Vec2& along, const Sizes& s) {
    const auto half = (along + along.perpCcw()) * (0.5 * s.arrow);
    out.lines.emplace_back(at - half, at + half);
}

/// readableAngle() for one who looks along `level`.
Angle readableFrom(Angle level, Angle angle) noexcept {
    return readableAngle(angle - level) + level;
}

double widthOf(const Text& text) {
    double width = 0.0;
    for (const auto line : text.lines()) {
        width = std::max(width, text.lineWidth(line));
    }
    return width;
}

/// Text above the line at `anchor`, readable from below or from the left.
/// `lift` is extra room between them.
void setText(DimensionParts& out, const Vec2& anchor, const Vec2& along, double lift, Angle level, const Sizes& s) {
    const auto rotation = readableFrom(level, along.angle());
    const auto above = Vec2::fromPolar(1.0, rotation).perpCcw();
    const double extraLines = static_cast<double>(out.text.lines().size() - 1) * out.text.lineSpacing();
    out.textAnchor = anchor;
    out.text.rotation = rotation.normalizedTwoPi();
    double room = s.text + extraLines;
    if (s.textAngle) {
        const double turn = (*s.textAngle - rotation).radians();
        room = std::abs(room * std::cos(turn)) + std::abs(widthOf(out.text) * std::sin(turn));
        out.text.rotation = s.textAngle->normalizedTwoPi();
    }
    out.text.position = anchor + above * (s.gap + lift + 0.5 * room);
}

void addExtension(DimensionParts& out, const Vec2& object, const Vec2& foot, const Sizes& s) {
    const double reach = object.distanceTo(foot);
    if (reach <= kDefaultEps) {
        return;
    }
    const auto dir = (foot - object) / reach;
    out.lines.emplace_back(object + dir * std::min(s.offset, reach), foot + dir * s.beyond);
}

void addLinear(DimensionParts& out, const Dimension& d, const Sizes& s) {
    const auto span = linearSpan(d);
    const auto at = [&](double t) { return span.from + span.along * t; };
    const auto textAt = d.textShift ? std::optional{0.5 * span.length + *d.textShift} : std::nullopt;
    const auto layout = fit(span.length, widthOf(out.text), textAt, s);

    auto slanted = s;
    if (d.slant.radians() != 0.0) {
        // The sizes are measured across the dimension line.
        slanted.offset /= std::sin(d.slant.radians());
        slanted.beyond /= std::sin(d.slant.radians());
    }
    addExtension(out, d.first, at(0.0), slanted);
    addExtension(out, d.second, at(span.length), slanted);
    out.lines.emplace_back(at(layout.from), at(layout.to));
    if (s.ticks) {
        addTick(out, at(0.0), span.along, s);
        addTick(out, at(span.length), span.along, s);
    } else {
        const auto body = layout.arrowsOutside ? -span.along : span.along;
        addArrow(out, at(0.0), body, s);
        addArrow(out, at(span.length), -body, s);
    }
    setText(out, at(layout.text), span.along, 0.0, d.level, s);
}

void addRadial(DimensionParts& out, const Dimension& d, const Sizes& s) {
    const bool diameter = d.kind == DimensionKind::Diameter;
    const double length = d.first.distanceTo(d.second);
    const auto along = directionOr(d.second - d.first, Vec2{1.0, 0.0});
    const auto at = [&](double t) { return d.first + along * t; };
    const double text = (d.linePoint - d.first).dot(along);
    const double half = 0.5 * widthOf(out.text);
    const bool inside = text > 0.0 && text < length;

    // Arrows press on the circle from the side of the text when they can.
    const bool outside = diameter ? length < 3.0 * s.arrow : !inside;
    const double tail = outside && !s.ticks ? 2.0 * s.arrow : 0.0;
    const double from = diameter ? -tail : 0.0;
    out.lines.emplace_back(
        at(inside ? from : std::min(from, text - half)),
        at(inside ? length + tail : std::max(length + tail, text + half))
    );
    if (s.ticks) {
        addTick(out, at(length), along, s);
        if (diameter) {
            addTick(out, at(0.0), along, s);
        }
    } else {
        addArrow(out, at(length), outside ? along : -along, s);
        if (diameter) {
            addArrow(out, at(0.0), outside ? -along : along, s);
        }
    }
    setText(out, at(text), along, 0.0, d.level, s);
}

/// The arc over the text that tells a length along an arc.
void addArcSign(DimensionParts& out, double width, const Sizes& s) {
    const double extraLines = static_cast<double>(out.text.lines().size() - 1) * out.text.lineSpacing();
    const double half = 0.5 * width;
    const double rise = std::min(0.25 * s.text, half);
    if (rise <= kDefaultEps) {
        return;
    }
    const double radius = (half * half + rise * rise) / (2.0 * rise);
    const auto up = Vec2::fromPolar(1.0, out.text.rotation).perpCcw();
    const auto top = out.text.position + up * (0.5 * (s.text + extraLines) + 0.5 * s.gap + rise);
    const auto turn = Angle::fromRadians(std::asin(std::min(1.0, half / radius)));
    out.arcs.emplace_back(
        top - up * radius, radius, (up.angle() - turn).normalizedTwoPi(), (up.angle() + turn).normalizedTwoPi()
    );
}

void addAngular(DimensionParts& out, const Dimension& d, const Sizes& s) {
    const auto sector = sectorOf(d);
    if (sector.radius <= kDefaultEps) {
        setText(out, d.vertex, Vec2::fromPolar(1.0, d.level), 0.0, d.level, s);
        return;
    }
    // Lengths along the arc, from its counter-clockwise start.
    const double length = sector.radius * sector.sweep;
    const auto radial = [&](double t) {
        return Vec2::fromPolar(1.0, Angle::fromRadians(sector.start + t / sector.radius));
    };
    const auto at = [&](double t) { return d.vertex + radial(t) * sector.radius; };
    const double width = widthOf(out.text);
    std::optional<double> textAt;
    if (d.textShift) {
        textAt = 0.5 * length + (sector.endsAtSecond ? *d.textShift : -*d.textShift);
    }
    auto layout = fit(length, width, textAt, s);

    for (const auto& point : {d.first, d.second}) {
        const double reach = d.vertex.distanceTo(point);
        // Arms go on inwards, but the ends of an arc have nothing there.
        const bool needed = reach < sector.radius - kDefaultEps || d.kind == DimensionKind::ArcLength;
        if (reach > kDefaultEps && needed) {
            addExtension(out, point, d.vertex + (point - d.vertex) * (sector.radius / reach), s);
        }
    }
    const double circle = kTwoPi * sector.radius;
    if (layout.to - layout.from >= circle) {
        layout.from = 0.0;
        layout.to = circle * (1.0 - 1e-9);
    }
    out.arcs.emplace_back(
        d.vertex, sector.radius,
        Angle::fromRadians(sector.start + layout.from / sector.radius).normalizedTwoPi(),
        Angle::fromRadians(sector.start + layout.to / sector.radius).normalizedTwoPi()
    );
    if (s.ticks) {
        addTick(out, at(0.0), radial(0.0).perpCcw(), s);
        addTick(out, at(length), radial(length).perpCcw(), s);
    } else {
        // The body follows the arc: aim at the point one arrow further on.
        const double step = layout.arrowsOutside ? -s.arrow : s.arrow;
        addArrow(out, at(0.0), directionOr(at(step) - at(0.0), radial(0.0).perpCcw()), s);
        addArrow(out, at(length), directionOr(at(length - step) - at(length), radial(length).perpCw()), s);
    }

    const auto outward = radial(layout.text);
    const auto tangent = outward.perpCcw();
    const auto above = Vec2::fromPolar(1.0, readableFrom(d.level, tangent.angle())).perpCcw();
    // Inside the arc, its ends rise towards the text.
    double lift = 0.0;
    if (above.dot(outward) < 0.0 && 0.5 * width < sector.radius) {
        lift = sector.radius - std::sqrt(sector.radius * sector.radius - 0.25 * width * width);
    }
    setText(out, at(layout.text), tangent, lift, d.level, s);
    if (d.kind == DimensionKind::ArcLength) {
        addArcSign(out, width, s);
    }
}

void addOrdinate(DimensionParts& out, const Dimension& d, const Sizes& s) {
    const auto across = Vec2::fromPolar(1.0, d.rotation);
    const auto offset = d.linePoint - d.first;
    const double sideways = offset.dot(across);
    const auto along = across.perpCcw() * (offset.dot(across.perpCcw()) < 0.0 ? -1.0 : 1.0);
    const double reach = offset.dot(along);
    const auto start = d.first + along * std::min(s.offset, reach);
    if (isZero(sideways)) {
        out.lines.emplace_back(start, d.linePoint);
    } else {
        // Straight at both ends and slanted between.
        const double knee = std::min(2.0 * s.arrow, 0.5 * reach);
        const auto bend = d.first + along * std::max(reach - 2.0 * knee, std::min(s.offset, reach));
        const auto last = d.linePoint - along * knee;
        out.lines.emplace_back(start, bend);
        out.lines.emplace_back(bend, last);
        out.lines.emplace_back(last, d.linePoint);
    }
    const double room = widthOf(out.text) + s.gap;
    out.lines.emplace_back(d.linePoint, d.linePoint + along * room);
    setText(out, d.linePoint + along * (0.5 * (room + s.gap)), along, 0.0, d.level, s);
}

/// The line of a JoggedRadius, by distances from the circle inwards.
struct JoggedLine {
    explicit JoggedLine(const Dimension& d) noexcept
        : inwards{-directionOr(d.second - d.first, Vec2{1.0, 0.0})},
          aside{inwards.perpCcw() * (d.vertex - d.second).dot(inwards.perpCcw())},
          length{(d.vertex - d.second).dot(inwards)},
          jog{length * (1.0 - d.jog)} {}

    Vec2 inwards;
    Vec2 aside; ///< from the part at the circle to the part at the centre
    double length;
    double jog;
};

void addJogged(DimensionParts& out, const Dimension& d, const Sizes& s) {
    const JoggedLine line{d};
    const auto at = [&](double t) { return d.second + line.inwards * t; };
    const double text = (d.linePoint - d.second).dot(line.inwards);
    const double half = 0.5 * widthOf(out.text);
    const bool outside = text < 0.0;

    const double slant = std::clamp(0.5 * line.aside.length(), 0.0, std::max(0.0, std::min(line.jog, line.length - line.jog)));
    const double from = outside ? text - half : 0.0;
    if (isZero(line.aside.length())) {
        const auto peak = line.inwards.perpCcw() * (0.5 * s.arrow);
        const double step = 0.25 * s.arrow;
        const std::array path{at(from), at(line.jog - step), at(line.jog) + peak, at(line.jog) - peak, at(line.jog + step), d.vertex};
        for (std::size_t i = 1; i < path.size(); ++i) {
            out.lines.emplace_back(path[i - 1], path[i]);
        }
    } else {
        out.lines.emplace_back(at(from), at(line.jog - slant));
        out.lines.emplace_back(at(line.jog - slant), at(line.jog + slant) + line.aside);
        out.lines.emplace_back(at(line.jog + slant) + line.aside, d.vertex);
    }
    if (s.ticks) {
        addTick(out, d.second, line.inwards, s);
    } else {
        addArrow(out, d.second, outside ? -line.inwards : line.inwards, s);
    }
    setText(out, at(text) + (text > line.jog ? line.aside : Vec2{}), -line.inwards, 0.0, d.level, s);
}

/// Without the part between `a` and `b`, when they are on the line.
void cutLine(std::vector<LineSegment>& out, const LineSegment& line, const Vec2& a, const Vec2& b) {
    const double length = line.start.distanceTo(line.end);
    const auto along = directionOr(line.end - line.start, Vec2{1.0, 0.0});
    const auto isOn = [&](const Vec2& p) { return std::abs((p - line.start).cross(along)) <= kBreakReach; };
    const double atA = (a - line.start).dot(along);
    const double atB = (b - line.start).dot(along);
    const double from = std::min(atA, atB);
    const double to = std::max(atA, atB);
    if (!isOn(a) || !isOn(b) || to <= 0.0 || from >= length) {
        out.push_back(line);
        return;
    }
    if (from > kDefaultEps) {
        out.emplace_back(line.start, line.start + along * from);
    }
    if (to < length - kDefaultEps) {
        out.emplace_back(line.start + along * to, line.end);
    }
}

void cutArc(std::vector<Arc>& out, const Arc& arc, const Vec2& a, const Vec2& b) {
    const auto isOn = [&](const Vec2& p) { return std::abs(p.distanceTo(arc.center) - arc.radius) <= kBreakReach; };
    if (!isOn(a) || !isOn(b)) {
        out.push_back(arc);
        return;
    }
    auto first = (a - arc.center).angle();
    auto last = (b - arc.center).angle();
    if (ccwSweepRadians(first, last) > std::numbers::pi) {
        std::swap(first, last);
    }
    const double sweep = arc.sweepAngle().radians();
    const double gap = ccwSweepRadians(first, last);
    double from = ccwSweepRadians(arc.startAngle, first);
    if (from + gap > kTwoPi) {
        from -= kTwoPi; // begins before the arc does
    }
    const double to = from + gap;
    if (to <= 0.0 || from >= sweep) {
        out.push_back(arc);
        return;
    }
    if (from > kDefaultEps) {
        out.emplace_back(arc.center, arc.radius, arc.startAngle, (arc.startAngle + Angle::fromRadians(from)).normalizedTwoPi());
    }
    if (to < sweep - kDefaultEps) {
        out.emplace_back(arc.center, arc.radius, (arc.startAngle + Angle::fromRadians(to)).normalizedTwoPi(), arc.endAngle);
    }
}

void cutBreaks(DimensionParts& parts, const std::vector<LineSegment>& breaks) {
    for (const auto& gap : breaks) {
        for (const auto& line : std::exchange(parts.lines, {})) {
            cutLine(parts.lines, line, gap.start, gap.end);
        }
        for (const auto& arc : std::exchange(parts.arcs, {})) {
            cutArc(parts.arcs, arc, gap.start, gap.end);
        }
    }
}

std::string written(double value, int decimals, const DimensionStyle& style) {
    auto text = std::format("{:.{}f}", value, std::clamp(decimals, 0, 8));
    if (const auto dot = text.find('.'); dot != std::string::npos) {
        if (style.trimZeros) {
            text.erase(text.find_last_not_of('0') + 1);
            if (text.back() == '.') {
                text.pop_back();
            }
        }
        if (dot < text.size()) {
            text[dot] = style.decimalSeparator;
        }
    }
    return text;
}

} // namespace

double DimensionStyle::shownScale(const Annotation& of) const noexcept {
    return of.isOn() ? of.unitsPerMm() : scale;
}

double DimensionStyle::shownTextHeight(const Annotation& of) const noexcept {
    return textStyle.fixedHeight > 0.0 ? textStyle.fixedHeight * of.unitsPerMm() : textHeight * shownScale(of);
}

std::array<Vec2, 3> arrowTriangle(const Vec2& tip, const Vec2& towards, double size) noexcept {
    const auto base = tip + towards * size;
    const auto half = towards.perpCcw() * (size / 6.0);
    return {tip, base + half, base - half};
}

bool DimensionStyle::operator==(const DimensionStyle& other) const noexcept {
    return name == other.name && isClose(textHeight, other.textHeight) && isClose(arrowSize, other.arrowSize)
        && isClose(extensionOffset, other.extensionOffset) && isClose(extensionBeyond, other.extensionBeyond)
        && isClose(textGap, other.textGap) && isClose(baselineSpacing, other.baselineSpacing)
        && isClose(scale, other.scale) && isClose(lengthFactor, other.lengthFactor) && decimals == other.decimals
        && angleDecimals == other.angleDecimals && decimalSeparator == other.decimalSeparator
        && trimZeros == other.trimZeros && arrow == other.arrow && textStyle == other.textStyle
        && annotative == other.annotative;
}

std::optional<Dimension> Dimension::betweenLines(const LineSegment& a, const LineSegment& b, const Vec2& at) {
    const auto vertex = intersectInfiniteLines(a.start, a.end, b.start, b.end);
    if (!vertex) {
        return std::nullopt;
    }
    const auto alongA = a.direction();
    const auto alongB = b.direction();
    const auto v = at - *vertex;
    // `at` as a sum of steps along both lines: their signs name the sector.
    const double cross = alongA.cross(alongB);
    const auto armA = v.cross(alongB) / cross >= 0.0 ? alongA : -alongA;
    const auto armB = alongA.cross(v) / cross >= 0.0 ? alongB : -alongB;

    const auto endOn = [&](const LineSegment& line, const Vec2& arm) {
        const double reach = std::max((line.start - *vertex).dot(arm), (line.end - *vertex).dot(arm));
        // The line is on the other side only: its extension starts at the vertex.
        return *vertex + arm * std::max(reach, 0.01 * std::max(v.length(), 1.0));
    };
    Dimension out;
    out.kind = DimensionKind::Angular;
    out.vertex = *vertex;
    out.first = endOn(a, armA);
    out.second = endOn(b, armB);
    out.linePoint = at;
    return out;
}

bool Dimension::isRadial() const noexcept {
    return kind == DimensionKind::Radius || kind == DimensionKind::Diameter || kind == DimensionKind::JoggedRadius;
}

bool Dimension::isStraight() const noexcept {
    return kind == DimensionKind::Linear || kind == DimensionKind::Aligned;
}

bool Dimension::isRound() const noexcept {
    return kind == DimensionKind::Angular || kind == DimensionKind::ArcLength;
}

double Dimension::value() const noexcept {
    switch (kind) {
        case DimensionKind::Linear:
        case DimensionKind::Aligned:
            return (kind == DimensionKind::Aligned ? first.distanceTo(second)
                                                   : std::abs((second - first).dot(Vec2::fromPolar(1.0, rotation))))
                * style.lengthFactor * viewFactor;
        case DimensionKind::Radius:
        case DimensionKind::Diameter:
        case DimensionKind::JoggedRadius:
            return first.distanceTo(second) * style.lengthFactor * viewFactor;
        case DimensionKind::Angular:
            return Angle::fromRadians(sectorOf(*this).sweep).degrees();
        case DimensionKind::ArcLength:
            return first.distanceTo(vertex) * sectorOf(*this).sweep * style.lengthFactor * viewFactor;
        case DimensionKind::Ordinate:
            return std::abs((first - vertex).dot(Vec2::fromPolar(1.0, rotation))) * style.lengthFactor * viewFactor;
    }
    return 0.0;
}

std::string Dimension::measuredText() const {
    if (kind == DimensionKind::Angular) {
        return written(value(), style.angleDecimals, style) + "°";
    }
    const char* prefix = kind == DimensionKind::Radius || kind == DimensionKind::JoggedRadius ? "R" : kind == DimensionKind::Diameter ? "Ø" : "";
    return prefix + written(value(), style.decimals, style);
}

std::string Dimension::displayedText() const {
    if (text.empty()) {
        return measuredText();
    }
    auto shown = text;
    if (const auto mark = shown.find("<>"); mark != std::string::npos) {
        shown.replace(mark, 2, measuredText());
    }
    return shown;
}

DimensionParts Dimension::parts() const {
    Sizes sizes{style, annotation};
    sizes.textAngle = textAngle;
    DimensionParts out;
    out.text.style = style.textStyle;
    out.text.height = sizes.text;
    out.text.content = displayedText();
    out.text.alignH = TextAlignH::Center;
    out.text.alignV = TextAlignV::Middle;
    switch (kind) {
        case DimensionKind::Linear:
        case DimensionKind::Aligned:
            addLinear(out, *this, sizes);
            break;
        case DimensionKind::Radius:
        case DimensionKind::Diameter:
            addRadial(out, *this, sizes);
            break;
        case DimensionKind::Angular:
        case DimensionKind::ArcLength:
            addAngular(out, *this, sizes);
            break;
        case DimensionKind::Ordinate:
            addOrdinate(out, *this, sizes);
            break;
        case DimensionKind::JoggedRadius:
            addJogged(out, *this, sizes);
            break;
    }
    cutBreaks(out, breaks);
    return out;
}

std::vector<Vec2> Dimension::definitionPoints() const {
    switch (kind) {
        case DimensionKind::Angular: return {first, second, vertex};
        case DimensionKind::Ordinate: return {first};
        case DimensionKind::JoggedRadius: return {second, vertex};
        default: return {first, second};
    }
}

std::array<Vec2, 2> Dimension::lineEnds() const {
    switch (kind) {
        case DimensionKind::Linear:
        case DimensionKind::Aligned: {
            const auto span = linearSpan(*this);
            return {span.from, span.from + span.along * span.length};
        }
        case DimensionKind::Radius:
        case DimensionKind::Diameter:
            break;
        case DimensionKind::Ordinate: return {first, linePoint};
        case DimensionKind::JoggedRadius: return {second, vertex};
        case DimensionKind::Angular:
        case DimensionKind::ArcLength: {
            const double radius = vertex.distanceTo(linePoint);
            return {
                vertex + directionOr(first - vertex, Vec2{1.0, 0.0}) * radius,
                vertex + directionOr(second - vertex, Vec2{1.0, 0.0}) * radius
            };
        }
    }
    return {first, second};
}

void Dimension::placeLine(const Vec2& point) noexcept {
    if (kind == DimensionKind::ArcLength) {
        const auto sector = sectorOf(*this);
        const auto start = Angle::fromRadians(sector.start);
        if (!isAngleOnCcwSweep((point - vertex).angle(), start, Angle::fromRadians(sector.start + sector.sweep))) {
            const auto middle = Angle::fromRadians(sector.start + 0.5 * sector.sweep);
            linePoint = vertex + Vec2::fromPolar(std::max(point.distanceTo(vertex), kDefaultEps), middle);
            return;
        }
    }
    linePoint = point;
    if (!isRadial()) {
        return;
    }
    const bool diameter = kind == DimensionKind::Diameter;
    const auto center = diameter ? midpoint(first, second) : first;
    const double radius = center.distanceTo(second);
    const auto along = directionOr(point - center, directionOr(second - center, Vec2{1.0, 0.0}));
    second = center + along * radius;
    if (diameter) {
        first = center - along * radius;
    }
}

void Dimension::placeText(const Vec2& point) {
    // Close to the middle it goes back to being placed automatically.
    const double snap = 0.5 * style.shownTextHeight(annotation);
    const auto shifted = [&](double shift) {
        return std::abs(shift) < snap ? std::optional<double>{} : std::optional{shift};
    };
    switch (kind) {
        case DimensionKind::Linear:
        case DimensionKind::Aligned: {
            const auto span = linearSpan(*this);
            textShift = shifted((point - span.from).dot(span.along) - 0.5 * span.length);
            break;
        }
        case DimensionKind::Ordinate:
            break;
        case DimensionKind::Radius:
        case DimensionKind::Diameter:
        case DimensionKind::JoggedRadius: {
            const auto along = directionOr(second - first, Vec2{1.0, 0.0});
            linePoint = first + along * (point - first).dot(along);
            break;
        }
        case DimensionKind::Angular:
        case DimensionKind::ArcLength: {
            const auto sector = sectorOf(*this);
            const double middle = sector.start + 0.5 * sector.sweep;
            const double turn =
                ((point - vertex).angle() - Angle::fromRadians(middle)).normalizedSymmetric().radians();
            textShift = shifted(sector.radius * (sector.endsAtSecond ? turn : -turn));
            break;
        }
    }
}

void Dimension::alignText(TextAlignH side) {
    if (!isStraight() && !isRound()) {
        return;
    }
    if (side == TextAlignH::Center) {
        textShift = 0.0;
        return;
    }
    double length = 0.0;
    Vec2 towardsSecond;
    if (isStraight()) {
        const auto span = linearSpan(*this);
        length = span.length;
        towardsSecond = span.along;
    } else {
        const auto sector = sectorOf(*this);
        length = sector.radius * sector.sweep;
        const auto middle = Vec2::fromPolar(1.0, Angle::fromRadians(sector.start + 0.5 * sector.sweep));
        towardsSecond = middle.perpCcw() * (sector.endsAtSecond ? 1.0 : -1.0);
    }
    const Sizes s{style, annotation};
    const double margin = (s.ticks ? 0.0 : s.arrow) + s.gap + 0.5 * widthOf(parts().text);
    const auto reading = Vec2::fromPolar(1.0, readableFrom(level, towardsSecond.angle()));
    const bool atSecond = (reading.dot(towardsSecond) > 0.0) == (side == TextAlignH::Right);
    textShift = std::max(0.0, 0.5 * length - margin) * (atSecond ? 1.0 : -1.0);
}

bool Dimension::slantTo(Angle direction) noexcept {
    constexpr double kLeast = std::numbers::pi / 180.0; // flatter ones would go on nearly for ever
    if (!isStraight()) {
        return false;
    }
    const auto axis = kind == DimensionKind::Aligned ? (second - first).angle() : rotation;
    double turn = std::fmod((direction - axis).normalizedTwoPi().radians(), std::numbers::pi);
    if (turn < kLeast || turn > std::numbers::pi - kLeast) {
        return false;
    }
    slant = isClose(turn, 0.5 * std::numbers::pi) ? Angle{} : Angle::fromRadians(turn);
    return true;
}

Vec2 Dimension::jogPoint() const noexcept {
    const JoggedLine line{*this};
    return second + line.inwards * line.jog + line.aside * 0.5;
}

void Dimension::placeJog(const Vec2& point) noexcept {
    const JoggedLine line{*this};
    if (line.length > kDefaultEps) {
        jog = std::clamp(1.0 - (point - second).dot(line.inwards) / line.length, 0.05, 0.95);
    }
}

std::vector<Vec2> Dimension::gripPoints() const {
    auto grips = definitionPoints();
    if (kind == DimensionKind::Ordinate) {
        grips.push_back(linePoint);
        return grips;
    }
    if (kind == DimensionKind::JoggedRadius) {
        grips.push_back(jogPoint());
    }
    if (kind == DimensionKind::Linear || kind == DimensionKind::Aligned) {
        const auto ends = lineEnds();
        grips.insert(grips.end(), ends.begin(), ends.end());
    }
    grips.push_back(parts().textAnchor);
    return grips;
}

namespace {

Dimension arcLengthPulled(Dimension d, std::size_t grip, const Vec2& to) {
    if (grip < 2) {
        // The ends stay on the arc.
        const double radius = d.vertex.distanceTo(d.first);
        (grip == 0 ? d.first : d.second) = d.vertex + directionOr(to - d.vertex, Vec2{1.0, 0.0}) * radius;
    } else {
        d.placeLine(to);
        d.placeText(to);
    }
    return d;
}

Dimension joggedPulled(Dimension d, std::size_t grip, const Vec2& to) {
    switch (grip) {
        case 0: {
            const double pastEnd = (d.linePoint - d.second).dot(directionOr(d.second - d.first, Vec2{1.0, 0.0}));
            d.placeLine(to);
            d.linePoint = d.second + directionOr(d.second - d.first, Vec2{1.0, 0.0}) * pastEnd;
            break;
        }
        case 1: d.vertex = to; break;
        case 2: d.placeJog(to); break;
        default: d.placeLine(to); break;
    }
    return d;
}

} // namespace

Dimension Dimension::withGripMoved(std::size_t grip, const Vec2& to) const {
    auto out = *this;
    switch (kind) {
        case DimensionKind::ArcLength: return arcLengthPulled(std::move(out), grip, to);
        case DimensionKind::JoggedRadius: return joggedPulled(std::move(out), grip, to);
        case DimensionKind::Ordinate: (grip == 0 ? out.first : out.linePoint) = to; return out;
        default: break;
    }
    const std::size_t defining = kind == DimensionKind::Angular ? 3 : 2;
    const bool radial = kind == DimensionKind::Radius || kind == DimensionKind::Diameter;
    if (grip >= defining) {
        out.placeLine(to);
        const std::size_t textGrip = gripPoints().size() - 1;
        if (grip == textGrip && !radial) {
            out.placeText(to);
        }
        return out;
    }
    (grip == 0 ? out.first : grip == 1 ? out.second : out.vertex) = to;
    if (kind == DimensionKind::Aligned) {
        // The line turns with the points and keeps its distance from them.
        const auto before = directionOr(second - first, Vec2{1.0, 0.0});
        const auto after = directionOr(out.second - out.first, before);
        const double distance = (linePoint - first).dot(before.perpCcw());
        out.linePoint = midpoint(out.first, out.second) + after.perpCcw() * distance;
    } else if (radial) {
        const auto before = directionOr(second - first, Vec2{1.0, 0.0});
        const auto after = directionOr(out.second - out.first, before);
        const double pastEnd = (linePoint - second).dot(before);
        out.linePoint = out.second + after * pastEnd;
    }
    return out;
}

BoundingBox Dimension::boundingBox() const {
    return parts().boundingBox();
}

Vec2 Dimension::closestPoint(const Vec2& point) const {
    return parts().closestPoint(point);
}

BoundingBox DimensionParts::boundingBox() const {
    auto box = text.boundingBox();
    for (const auto& line : lines) {
        box.expandToInclude(line.boundingBox());
    }
    for (const auto& arc : arcs) {
        box.expandToInclude(arc.boundingBox());
    }
    for (const auto& arrow : arrows) {
        for (const auto& corner : arrow) {
            box.expandToInclude(corner);
        }
    }
    return box;
}

Vec2 DimensionParts::closestPoint(const Vec2& point) const {
    auto best = text.closestPoint(point);
    const auto consider = [&](const Vec2& candidate) {
        if (candidate.distanceSquaredTo(point) < best.distanceSquaredTo(point)) {
            best = candidate;
        }
    };
    for (const auto& line : lines) {
        consider(line.closestPoint(point));
    }
    for (const auto& arc : arcs) {
        consider(arc.closestPoint(point));
    }
    return best;
}

double Dimension::distanceToPoint(const Vec2& point) const {
    return closestPoint(point).distanceTo(point);
}

} // namespace pongocad::core::geometry
