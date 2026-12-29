#include <pongocad/ui/SplashScreen.hpp>

#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>

#include <QApplication>
#include <QDialog>
#include <QEventLoop>
#include <QFont>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QScreen>
#include <QTimer>
#include <QWindow>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace pongocad::ui {

namespace {

constexpr QSize kSize{760, 380};
constexpr double kMargin = 40.0;
constexpr qint64 kSeenLongEnough = 1500; // ms

QColor ink(int alpha) {
    return {168, 205, 255, alpha};
}

/// Lines of the blueprint, thin and pale enough to stay behind the name.
class Blueprint {
public:
    explicit Blueprint(QPainter& painter) : p_{painter} {}

    void draw() {
        paper();
        house();
        flange({652.0, 292.0});
        elevation();
    }

private:
    void pen(double width, int alpha, Qt::PenStyle style = Qt::SolidLine) {
        p_.setPen(QPen{ink(alpha), width, style, Qt::FlatCap, Qt::MiterJoin});
    }

    void paper() {
        QLinearGradient sheet{0.0, 0.0, 0.0, static_cast<double>(kSize.height())};
        sheet.setColorAt(0.0, QColor{16, 52, 96});
        sheet.setColorAt(1.0, QColor{9, 30, 60});
        p_.fillRect(QRect{{}, kSize}, sheet);
        for (int i = 0; i * 10 < kSize.width(); ++i) {
            pen(1.0, i % 5 == 0 ? 22 : 9);
            p_.drawLine(QPointF{i * 10 + 0.5, 0.0}, QPointF{i * 10 + 0.5, kSize.height() + 0.0});
            p_.drawLine(QPointF{0.0, i * 10 + 0.5}, QPointF{kSize.width() + 0.0, i * 10 + 0.5});
        }
    }

    void wall(QPointF a, QPointF b) {
        const QPointF along = (b - a) / std::hypot(b.x() - a.x(), b.y() - a.y());
        const QPointF side{-along.y() * 3.5, along.x() * 3.5};
        p_.drawPolygon(QPolygonF{{a + side, b + side, b - side, a - side}});
    }

    /// From the hinge to the wall it closes against, with the way it opens.
    void door(QPointF hinge, double size, double fromDegrees) {
        const double turn = fromDegrees * std::numbers::pi / 180.0;
        p_.drawLine(hinge, hinge + QPointF{std::cos(turn), -std::sin(turn)} * size);
        p_.drawArc(QRectF{hinge - QPointF{size, size}, QSizeF{2 * size, 2 * size}}, static_cast<int>(fromDegrees * 16), 90 * 16);
    }

    void dimension(QPointF a, QPointF b, QPointF away, const QString& text) {
        pen(0.9, 80);
        p_.drawLine(a + away * 0.25, a + away * 1.2);
        p_.drawLine(b + away * 0.25, b + away * 1.2);
        p_.drawLine(a + away, b + away);
        for (const auto end : {a + away, b + away}) {
            p_.drawLine(end + QPointF{-3.5, 3.5}, end + QPointF{3.5, -3.5});
        }
        p_.save();
        p_.translate((a + b) / 2.0 + away);
        if (std::abs(b.x() - a.x()) < std::abs(b.y() - a.y())) {
            p_.rotate(-90.0);
        }
        p_.setPen(ink(95));
        p_.drawText(QRectF{-40.0, -15.0, 80.0, 13.0}, Qt::AlignCenter, text);
        p_.restore();
    }

    void house() {
        pen(1.1, 95);
        wall({70, 50}, {430, 50});
        wall({430, 50}, {430, 300});
        wall({430, 300}, {250, 300});
        wall({250, 300}, {250, 340});
        wall({250, 340}, {70, 340});
        wall({70, 340}, {70, 50});
        wall({250, 53}, {250, 130});
        wall({250, 170}, {250, 297});
        wall({73, 210}, {150, 210});
        wall({190, 210}, {247, 210});
        wall({253, 190}, {340, 190});
        wall({380, 190}, {427, 190});
        pen(0.9, 75);
        door({250, 130}, 40, 180);
        door({190, 210}, 40, 90);
        door({340, 190}, 40, 270);
        for (int i = 0; i < 9; ++i) { // stairs
            p_.drawLine(QPointF{270.0 + i * 12, 240}, QPointF{270.0 + i * 12, 292});
        }
        p_.drawLine(QPointF{264, 266}, QPointF{372, 266});
        p_.drawPolyline(QPolygonF{{{364, 261}, {372, 266}, {364, 271}}});
        p_.drawRoundedRect(QRectF{84, 64, 90, 40}, 6, 6); // bath
        p_.drawEllipse(QPointF{330, 118}, 32, 20); // table
        pen(0.8, 45, Qt::DashDotLine);
        p_.drawLine(QPointF{250, 14}, QPointF{250, 366});
        p_.drawLine(QPointF{20, 190}, QPointF{470, 190});
        dimension({70, 50}, {250, 50}, {0, -24}, QStringLiteral("4500"));
        dimension({250, 50}, {430, 50}, {0, -24}, QStringLiteral("4500"));
        dimension({70, 340}, {70, 210}, {-28, 0}, QStringLiteral("3250"));
        dimension({70, 210}, {70, 50}, {-28, 0}, QStringLiteral("4000"));
    }

    void flange(QPointF centre) {
        const auto ring = [&](double radius) { p_.drawEllipse(centre, radius, radius); };
        pen(1.1, 100);
        ring(66);
        ring(26);
        ring(18);
        for (int i = 0; i < 6; ++i) {
            const double turn = i * std::numbers::pi / 3.0;
            p_.drawEllipse(centre + QPointF{std::cos(turn), std::sin(turn)} * 46.0, 6.5, 6.5);
        }
        pen(0.8, 70, Qt::DashDotLine);
        ring(46);
        p_.drawLine(centre - QPointF{80, 0}, centre + QPointF{80, 0});
        p_.drawLine(centre - QPointF{0, 80}, centre + QPointF{0, 80});
    }

    void elevation() {
        pen(1.0, 80);
        p_.drawPolyline(QPolygonF{{{520, 104}, {520, 62}, {600, 24}, {680, 62}, {680, 104}}});
        p_.drawLine(QPointF{496, 104}, QPointF{724, 104});
        p_.drawLine(QPointF{510, 67}, QPointF{520, 62});
        p_.drawLine(QPointF{690, 67}, QPointF{680, 62});
        p_.drawRect(QRectF{540, 72, 22, 20});
        p_.drawRect(QRectF{638, 72, 22, 20});
        p_.drawRect(QRectF{590, 70, 20, 34});
        pen(0.8, 45);
        for (int i = 0; i < 28; ++i) { // the ground
            p_.drawLine(QPointF{500.0 + i * 8, 104}, QPointF{494.0 + i * 8, 111});
        }
        dimension({680, 104}, {680, 62}, {30, 0}, QStringLiteral("2800"));
    }

    QPainter& p_;
};

/// `text` of the given height of capitals with its left or right end at `x`, whatever font there is.
void word(QPainter& p, const QString& text, QFont::Weight weight, double x, double baseline, double capitals, double widest, bool fromRight, const QBrush& brush) {
    QFont font = QApplication::font();
    font.setPixelSize(100);
    font.setWeight(weight);
    QPainterPath path;
    path.addText({}, font, text);
    const QRectF box = path.boundingRect();
    if (box.isEmpty()) {
        return;
    }
    const double scale = std::min(capitals / std::max(QFontMetricsF{font}.capHeight(), 1.0), widest / box.width());
    p.save();
    p.translate(fromRight ? x - box.right() * scale : x - box.left() * scale, baseline);
    p.scale(scale, scale);
    p.fillPath(path, brush);
    p.restore();
}

} // namespace

QString SplashScreen::shortVersion(const QString& version) {
    return version.count(u'.') == 2 && version.endsWith(QStringLiteral(".0")) ? version.chopped(2) : version;
}

QPixmap SplashScreen::picture(const QString& version, const QString& releaseName, double ratio) {
    QPixmap out{(QSizeF{kSize} * ratio).toSize()};
    out.setDevicePixelRatio(ratio);
    QPainter p{&out};
    p.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
    QFont small = QApplication::font();
    small.setPixelSize(10);
    p.setFont(small);
    Blueprint{p}.draw();

    // Behind the words the drawing steps back.
    QLinearGradient calm{0.0, 110.0, 0.0, 290.0};
    calm.setColorAt(0.0, QColor{9, 30, 60, 0});
    calm.setColorAt(0.2, QColor{9, 30, 60, 150});
    calm.setColorAt(0.8, QColor{9, 30, 60, 150});
    calm.setColorAt(1.0, QColor{9, 30, 60, 0});
    p.fillRect(QRectF{0.0, 110.0, kSize.width() + 0.0, 180.0}, calm);

    const double right = kSize.width() - kMargin;
    QLinearGradient blue{0.0, -72.0, 0.0, 0.0};
    blue.setColorAt(0.0, QColor{134, 190, 255});
    blue.setColorAt(1.0, QColor{53, 116, 240});
    word(p, QStringLiteral("PongoCAD"), QFont::Black, kMargin, 212.0, 67.0, 480.0, false, blue);
    word(p, shortVersion(version), QFont::Black, right, 212.0, 67.0, 190.0, true, Qt::white);
    word(p, releaseName, QFont::DemiBold, right, 256.0, 27.0, 400.0, true, QColor{205, 216, 232});

    p.drawPixmap(QRectF{kMargin, 284.0, 48.0, 48.0}, CadIcons::icon(CadIconId::AppLogoA).pixmap(QSize{256, 256}, 1.0), QRectF{0, 0, 256, 256});
    small.setPixelSize(17);
    p.setFont(small);
    p.setPen(QColor{190, 204, 224});
    p.drawText(QRectF{kMargin + 60.0, 284.0, 400.0, 48.0}, Qt::AlignVCenter | Qt::AlignLeft, tl("Free 2D CAD editor"));
    return out;
}

SplashScreen::SplashScreen(const QString& version, const QString& releaseName)
    : QWidget{nullptr, Qt::SplashScreen | Qt::FramelessWindowHint},
      picture_{picture(version, releaseName, QGuiApplication::primaryScreen()->devicePixelRatio())} {
    setObjectName(QStringLiteral("splashScreen"));
    setAttribute(Qt::WA_ShowWithoutActivating);
    setFixedSize(kSize);
    move(QGuiApplication::primaryScreen()->availableGeometry().center() - rect().center());
}

void SplashScreen::say(Step step) {
    message_ = step == Step::Window ? tl("Preparing the window…") : tl("Restoring the arrangement…");
    if (!isVisible()) {
        show();
        seen_.start();
    }
    showNow();
}

void SplashScreen::showNow() {
    update();
    QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
}

void SplashScreen::leaveOver(QWidget& window) {
    message_.clear();
    update();
    windowHandle()->setTransientParent(window.windowHandle()); // or else the window would cover it
    raise();
    qApp->installEventFilter(this);
    QTimer::singleShot(std::max<qint64>(kSeenLongEnough - seen_.elapsed(), 0), this, &QWidget::close);
}

bool SplashScreen::eventFilter(QObject* watched, QEvent* event) {
    const auto type = event->type();
    const bool used = type == QEvent::MouseButtonPress || type == QEvent::KeyPress || type == QEvent::Wheel;
    const auto* dialog = type == QEvent::Show ? qobject_cast<QDialog*>(watched) : nullptr;
    if (isVisible() && (used || dialog != nullptr)) {
        close();
    }
    return false;
}

void SplashScreen::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter{this};
    painter.drawPixmap(0, 0, picture_);
    QFont font = QApplication::font();
    font.setPixelSize(14);
    painter.setFont(font);
    painter.setPen(Qt::white);
    painter.drawText(QRect{0, kSize.height() - 32, kSize.width(), 22}, Qt::AlignCenter, message_);
}

} // namespace pongocad::ui
