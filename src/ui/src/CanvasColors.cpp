#include <microcad/ui/CanvasColors.hpp>

#include <microcad/ui/Theme.hpp>

#include <QPainter>
#include <QPolygonF>
#include <QSettings>

namespace microcad::ui {

namespace {

namespace geo = core::geometry;

const QString kBackgroundKey = QStringLiteral("canvas/background");
const QString kGridKey = QStringLiteral("canvas/grid");

QColor mixed(const QColor& from, const QColor& to, double part) {
    const auto mix = [part](int a, int b) { return qRound(a + (b - a) * part); };
    return {mix(from.red(), to.red()), mix(from.green(), to.green()), mix(from.blue(), to.blue())};
}

} // namespace

QColor toQColor(const geo::Rgb& color) {
    return {color.r, color.g, color.b};
}

geo::Rgb toRgb(const QColor& color) {
    return {
        static_cast<std::uint8_t>(color.red()), static_cast<std::uint8_t>(color.green()),
        static_cast<std::uint8_t>(color.blue())
    };
}

DefaultCanvasColors DefaultCanvasColors::load() {
    const auto read = [](const QString& key) -> std::optional<geo::Rgb> {
        const QColor color{QSettings{}.value(key).toString()};
        return color.isValid() ? std::optional{toRgb(color)} : std::nullopt;
    };
    return {read(kBackgroundKey), read(kGridKey)};
}

void DefaultCanvasColors::save() const {
    const auto write = [](const QString& key, const std::optional<geo::Rgb>& color) {
        color ? QSettings{}.setValue(key, toQColor(*color).name()) : QSettings{}.remove(key);
    };
    write(kBackgroundKey, background);
    write(kGridKey, grid);
}

bool isLight(const QColor& background) {
    return qGray(background.rgb()) >= 140;
}

CanvasColors CanvasColors::of(const core::model::ProjectSettings& project, const DefaultCanvasColors& defaults) {
    // The default grid belongs to the default background.
    const auto chosen = project.background ? project.background : defaults.background;
    const auto grid = project.grid ? project.grid : (project.background ? std::nullopt : defaults.grid);
    const QColor background = chosen ? toQColor(*chosen) : CadPalette::kCanvasBg;
    if (grid) {
        const QColor major = toQColor(*grid);
        return {background, mixed(background, major, 0.45), major};
    }
    if (background == CadPalette::kCanvasBg) {
        return {background, CadPalette::kGridMinor, CadPalette::kGridMajor};
    }
    return isLight(background)
        ? CanvasColors{background, mixed(background, Qt::black, 0.07), mixed(background, Qt::black, 0.16)}
        : CanvasColors{background, mixed(background, Qt::white, 0.05), mixed(background, Qt::white, 0.11)};
}

QPixmap canvasSample(const CanvasColors& colors, const QSize& size, qreal devicePixelRatio) {
    QPixmap pixmap{(QSizeF{size} * devicePixelRatio).toSize()};
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(colors.background);
    QPainter painter{&pixmap};
    constexpr int kCell = 12;
    for (const bool major : {false, true}) {
        painter.setPen(major ? colors.gridMajor : colors.gridMinor);
        for (int i = 0; i * kCell < std::max(size.width(), size.height()); ++i) {
            if ((i % 5 == 0) == major) {
                painter.drawLine(i * kCell, 0, i * kCell, size.height());
                painter.drawLine(0, i * kCell, size.width(), i * kCell);
            }
        }
    }
    painter.setRenderHint(QPainter::Antialiasing);
    const double w = size.width();
    const double h = size.height();
    const QColor lines = isLight(colors.background) ? QColor{Qt::black} : QColor{Qt::white};
    painter.setPen(QPen{lines, 1.3});
    painter.drawPolygon(QPolygonF{{w * 0.10, h * 0.80}, {w * 0.10, h * 0.30}, {w * 0.42, h * 0.30}, {w * 0.42, h * 0.80}});
    painter.setPen(QPen{CadPalette::kRed, 1.3});
    painter.drawLine(QPointF{w * 0.05, h * 0.92}, QPointF{w * 0.95, h * 0.60});
    painter.setPen(QPen{CadPalette::kGreen, 1.3});
    painter.drawEllipse(QPointF{w * 0.64, h * 0.38}, h * 0.20, h * 0.20);
    painter.setPen(QPen{lines, 1.0}); // the cursor
    painter.drawLine(QPointF{w * 0.86 - 16.0, h * 0.34}, QPointF{w * 0.86 + 16.0, h * 0.34});
    painter.drawLine(QPointF{w * 0.86, h * 0.34 - 16.0}, QPointF{w * 0.86, h * 0.34 + 16.0});
    return pixmap;
}

} // namespace microcad::ui
