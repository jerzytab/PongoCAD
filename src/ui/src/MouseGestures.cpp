#include <pongocad/ui/MouseGestures.hpp>

#include <pongocad/ui/Theme.hpp>

#include <QFontMetricsF>
#include <QLineF>
#include <QPainter>
#include <QPen>
#include <QSettings>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace pongocad::ui {

namespace {

struct Side {
    const char* key;
    const char* name;
    const char* usual; ///< the action
};
constexpr std::array<Side, MouseGestures::kCount> kSides{{
    {"up", "Up", "LINE"},
    {"upRight", "Up and right", "PLINE"},
    {"right", "To the right", "MOVE"},
    {"downRight", "Down and right", "COPY"},
    {"down", "Down", "ERASE"},
    {"downLeft", "Down and left", "TRIM"},
    {"left", "To the left", "UNDO"},
    {"upLeft", "Up and left", "CIRCLE"},
}};

const QString kGroup = QStringLiteral("gestures");

constexpr double kMiddle = 30.0;    ///< pixels; a hand that shakes on a click stays inside
constexpr double kShownFrom = 10.0; ///< pixels

/// Where the title of a side is, from the middle of the wheel.
QRectF placeOf(int side, const QSizeF& size) {
    constexpr double kAcross = 60.0;
    constexpr double kSlantAcross = 46.0;
    constexpr double kSlantDown = 50.0;
    constexpr double kDown = 92.0;
    const double angle = side * std::numbers::pi / 4.0;
    const bool straight = side % 2 == 0;
    const double x = std::round(std::sin(angle));
    const double y = -std::round(std::cos(angle));
    const double across = straight ? kAcross : kSlantAcross;
    const QPointF middle{x * (across + size.width() / 2.0), y * (straight ? kDown : kSlantDown)};
    return {middle - QPointF{size.width() / 2.0, size.height() / 2.0}, size};
}

} // namespace

MouseGestures::MouseGestures() {
    std::ranges::transform(kSides, actions_.begin(), [](const Side& side) { return QString::fromLatin1(side.usual); });
}

const char* MouseGestures::nameOf(int side) { return kSides.at(static_cast<std::size_t>(side)).name; }

MouseGestures MouseGestures::load() {
    MouseGestures out;
    QSettings settings;
    settings.beginGroup(kGroup);
    for (std::size_t i = 0; i < kSides.size(); ++i) {
        out.actions_[i] = settings.value(QLatin1String{kSides[i].key}, out.actions_[i]).toString();
    }
    return out;
}

void MouseGestures::save() const {
    QSettings settings;
    settings.beginGroup(kGroup);
    for (std::size_t i = 0; i < kSides.size(); ++i) {
        const QString key = QLatin1String{kSides[i].key};
        actions_[i] == QLatin1String{kSides[i].usual} ? settings.remove(key) : settings.setValue(key, actions_[i]);
    }
}

void GestureWheel::press(const QPointF& at) {
    end();
    from_ = to_ = at;
    pressed_ = true;
}

void GestureWheel::moveTo(const QPointF& to) {
    to_ = to;
    const double far = QLineF{from_, to_}.length();
    shown_ = shown_ || far >= kShownFrom;
    left_ = left_ || far >= kMiddle;
}

std::optional<int> GestureWheel::side() const {
    const QPointF way = to_ - from_;
    if (!pressed_ || std::hypot(way.x(), way.y()) < kMiddle) {
        return std::nullopt;
    }
    const double angle = std::atan2(way.x(), -way.y()); // from straight up, clockwise
    const int step = static_cast<int>(std::lround(angle / (std::numbers::pi / 4.0)));
    return (step + MouseGestures::kCount) % MouseGestures::kCount;
}

void GestureWheel::paint(QPainter& painter, const QRectF& area, const MouseGestures::Actions& titles) const {
    constexpr double kBeside = 12.0;
    constexpr double kHeight = 28.0;
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    const QFontMetricsF metrics{painter.font()};
    std::array<QRectF, MouseGestures::kCount> places;
    QRectF all{-kMiddle, -kMiddle, 2.0 * kMiddle, 2.0 * kMiddle};
    for (int i = 0; i < MouseGestures::kCount; ++i) {
        const auto at = static_cast<std::size_t>(i);
        if (!titles[at].isEmpty()) {
            places[at] = placeOf(i, {std::ceil(metrics.horizontalAdvance(titles[at])) + 2.0 * kBeside, kHeight});
            all = all.united(places[at]);
        }
    }
    // Near an edge the picture moves, so that all of it is seen.
    const auto inside = [](double middle, double before, double after, double least, double most) {
        return std::max(std::min(middle, most - after), least - before);
    };
    const QPointF middle{
        std::round(inside(from_.x(), all.left(), all.right(), area.left(), area.right())),
        std::round(inside(from_.y(), all.top(), all.bottom(), area.top(), area.bottom())),
    };
    painter.translate(middle);

    const auto chosen = side();
    const QColor accent{Shade{0xff3574f0}};
    painter.setPen(QPen{QColor{Shade{0xff868a91}}, 1.5});
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(QPointF{}, kMiddle, kMiddle);
    if (chosen) {
        const QLineF way{from_, to_};
        painter.setPen(QPen{accent, 2.5, Qt::SolidLine, Qt::RoundCap});
        painter.drawLine(QPointF{}, (to_ - from_) * (kMiddle / way.length()));
    }
    for (std::size_t i = 0; i < places.size(); ++i) {
        if (titles[i].isEmpty()) {
            continue;
        }
        const bool isChosen = chosen && static_cast<std::size_t>(*chosen) == i;
        painter.setPen(QPen{isChosen ? accent : QColor{Shade{0xff5a5d63}}, 1.0});
        painter.setBrush(isChosen ? accent : QColor{Shade{0xff2b2d30}});
        painter.drawRoundedRect(places[i], 6.0, 6.0);
        painter.setPen(isChosen ? QColor{Qt::white} : QColor{Shade{0xffdfe1e5}});
        painter.drawText(places[i], static_cast<int>(Qt::AlignCenter), titles[i]);
    }
    painter.restore();
}

} // namespace pongocad::ui
