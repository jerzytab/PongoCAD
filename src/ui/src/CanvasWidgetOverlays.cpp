// CanvasWidget overlays: viewport header, UCS icon, ViewCube, paper space,
// crosshair and dynamic input.

#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/CanvasWidget.hpp>

#include <microcad/core/text/Language.hpp>
#include <microcad/ui/Theme.hpp>

#include "Translated.hpp"

#include <QContextMenuEvent>
#include <QCursor>
#include <QFont>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QResizeEvent>
#include <QStringList>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>

namespace microcad::ui {

namespace {

constexpr double kAxisLength = 42.0; ///< of the UCS icon, in pixels

} // namespace

void CanvasWidget::drawViewportHeader(QPainter& painter) const {
    painter.save();
    QFont font = painter.font();
    font.setPixelSize(11);
    painter.setFont(font);
    painter.setPen(isOnLight() ? QColor{0x5a, 0x5d, 0x63} : QColor{0x9d, 0xa0, 0xa8});
    painter.drawText(
        QPointF{10.0, 18.0},
        tl("[-][Top][2D Wireframe]")
    );
    painter.restore();
}

std::pair<double, double> CanvasWidget::ucsDirectionOnScreen() const {
    const auto [c, s] = viewport_.levelDirection();
    const auto x = document_ != nullptr ? document_->ucs().directionToWorld({1.0, 0.0}) : core::geometry::Vec2{1.0, 0.0};
    // The view turned to the UCS is to be level to the pixel.
    const auto exact = [](double v) { return std::abs(v) < 1e-12 ? 0.0 : v; };
    return {exact(c * x.x + s * x.y), exact(s * x.x - c * x.y)};
}

QPointF CanvasWidget::ucsIconPlace() const {
    // As with UCSICON = ORigin in AutoCAD.
    constexpr double kMargin = kAxisLength + 24.0;
    constexpr double kCorner = 52.0;
    const auto origin = worldToScreen(document_ != nullptr ? document_->ucs().origin : core::geometry::Vec2{});
    const QRectF inside = QRectF{rect()}.adjusted(kMargin, kMargin, -kMargin, -kMargin);
    return inside.contains(origin) ? QPointF{std::round(origin.x()), std::round(origin.y())} : QPointF{kCorner, height() - kCorner};
}

bool CanvasWidget::isOnUcsIcon(const QPointF& screen) const {
    if (isPaperSpace() || document_ == nullptr) {
        return false;
    }
    constexpr double kReach = 7.0;
    const auto [c, s] = ucsDirectionOnScreen();
    const auto from = screen - ucsIconPlace();
    const double alongX = from.x() * c + from.y() * s;
    const double alongY = from.x() * s - from.y() * c;
    const auto near = [](double along, double beside) { return along > -kReach && along < kAxisLength + 2.0 * kReach && std::abs(beside) < kReach; };
    return near(alongX, alongY) || near(alongY, alongX);
}

QRectF CanvasWidget::ucsLabelRect() const noexcept {
    return {static_cast<double>(width()) - 104.0, 113.0, 72.0, 18.0};
}

void CanvasWidget::drawUcsIcon(QPainter& painter) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    const auto ucs = document_ != nullptr ? document_->ucs() : core::model::Ucs{};
    const double baseX = ucsIconPlace().x();
    const double baseY = ucsIconPlace().y();
    const double axisLen = kAxisLength;

    // +X on the screen is (c, s), and +Y is (s, -c).
    const auto [c, s] = ucsDirectionOnScreen();
    painter.setRenderHint(QPainter::Antialiasing, c != 0.0 && s != 0.0);
    const QPointF xEnd{baseX + c * axisLen, baseY + s * axisLen};
    const QPointF yEnd{baseX + s * axisLen, baseY - c * axisLen};

    painter.setPen(QPen{isOnLight() ? CadPalette::kGray4 : CadPalette::kGray11, 1.0});

    if (ucs.isWorld()) { // the square tells the world system, as in AutoCAD
        painter.drawRect(QRectF{baseX - 4.0, baseY - 4.0, 8.0, 8.0});
    }

    // X and Y axes rotated with the view
    painter.drawLine(QPointF{baseX, baseY}, xEnd);
    painter.drawLine(QPointF{baseX, baseY}, yEnd);

    QFont font = painter.font();
    font.setPixelSize(11);
    painter.setFont(font);
    painter.drawText(
        QPointF{xEnd.x() + c * 9.0 - 4.0, xEnd.y() + s * 9.0 + 4.0},
        QStringLiteral("X")
    );
    painter.drawText(
        QPointF{yEnd.x() + s * 9.0 - 4.0, yEnd.y() - c * 9.0 + 4.0},
        QStringLiteral("Y")
    );

    painter.restore();
}

void CanvasWidget::drawViewCube(QPainter& painter) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const double centerX = static_cast<double>(width()) - 68.0;
    const double centerY = 68.0;
    const double outerRadius = 40.0;
    const double innerRadius = 29.0;

    // Rotated Compass ring + Center "TOP" cube face
    painter.save();
    painter.translate(centerX, centerY);
    painter.rotate(viewport_.rotation().degrees());

    painter.setPen(QPen{QColor{0x6f, 0x73, 0x7a, hoveringViewCube_ ? 235 : 180}, 1.2});
    painter.setBrush(QColor{0x4e, 0x51, 0x57, hoveringViewCube_ ? 195 : 140});
    painter.drawEllipse(QPointF{0.0, 0.0}, outerRadius, outerRadius);

    painter.setBrush(colors().background);
    painter.drawEllipse(QPointF{0.0, 0.0}, innerRadius, innerRadius);

    // Compass labels: PN, W, Pd, Z
    QFont compassFont = painter.font();
    compassFont.setPixelSize(9);
    compassFont.setBold(true);
    painter.setFont(compassFont);
    painter.setPen(isOnLight() ? CadPalette::kGray1 : CadPalette::kGray12);

    // "W" is the east in Polish and the west in English, too short for the dictionary.
    const bool isEnglish = core::text::language() == core::text::Language::English;
    painter.drawText(QRectF{-12.0, -outerRadius, 24.0, 12.0}, Qt::AlignCenter, tl("N"));
    painter.drawText(QRectF{-12.0, innerRadius - 1.0, 24.0, 12.0}, Qt::AlignCenter, tl("S"));
    painter.drawText(QRectF{-outerRadius, -6.0, 12.0, 12.0}, Qt::AlignCenter, isEnglish ? QStringLiteral("W") : QStringLiteral("Z"));
    painter.drawText(QRectF{innerRadius - 1.0, -6.0, 12.0, 12.0}, Qt::AlignCenter, isEnglish ? QStringLiteral("E") : QStringLiteral("W"));

    // Center "TOP" cube face
    const QRectF cubeRect{-19.0, -19.0, 38.0, 38.0};
    painter.setPen(QPen{QColor{0x9d, 0xa0, 0xa8}, 1.2});
    painter.setBrush(QColor{0x6f, 0x73, 0x7a, hoveringViewCube_ ? 240 : 210});
    painter.drawRect(cubeRect);

    painter.setPen(QColor{0x1e, 0x1f, 0x22});
    painter.drawText(cubeRect, Qt::AlignCenter, tl("TOP"));
    painter.restore();

    // Hover-only 90-degree rotation arrows at top-right of the ViewCube (AutoCAD Roll Arrows)
    if (hoveringViewCube_) {
        const QRectF leftBtn = rollLeftButtonRect();
        const QRectF rightBtn = rollRightButtonRect();
        const bool leftHovered = leftBtn.contains(currentMousePos_);
        const bool rightHovered = rightBtn.contains(currentMousePos_);

        // 1. Left (Counter-Clockwise 90°) curved arrow button
        {
            painter.save();
            const QColor fillCol = leftHovered
                ? QColor{0x35, 0x74, 0xf0, 245}
                : QColor{0x6f, 0x73, 0x7a, 220};
            const QColor strokeCol = leftHovered
                ? QColor{0xff, 0xff, 0xff}
                : QColor{0xb4, 0xb8, 0xbf};

            const QPointF c = leftBtn.center();
            QPainterPath path;
            // Curved ribbon body + counter-clockwise arrowhead pointing left
            path.moveTo(c.x() + 7.0, c.y() + 5.0);
            path.quadTo(c.x() + 6.0, c.y() - 3.0, c.x() - 2.0, c.y() - 4.0);
            path.lineTo(c.x() - 2.0, c.y() - 8.0);
            path.lineTo(c.x() - 9.0, c.y() - 2.0);
            path.lineTo(c.x() - 2.0, c.y() + 4.0);
            path.lineTo(c.x() - 2.0, c.y() + 0.5);
            path.quadTo(c.x() + 2.5, c.y() + 1.0, c.x() + 3.0, c.y() + 6.5);
            path.closeSubpath();

            painter.setPen(QPen{strokeCol, 1.1});
            painter.setBrush(fillCol);
            painter.drawPath(path);
            painter.restore();
        }

        // 2. Right (Clockwise 90°) curved arrow button
        {
            painter.save();
            const QColor fillCol = rightHovered
                ? QColor{0x35, 0x74, 0xf0, 245}
                : QColor{0x6f, 0x73, 0x7a, 220};
            const QColor strokeCol = rightHovered
                ? QColor{0xff, 0xff, 0xff}
                : QColor{0xb4, 0xb8, 0xbf};

            const QPointF c = rightBtn.center();
            QPainterPath path;
            // Curved ribbon body + clockwise arrowhead pointing down-right
            path.moveTo(c.x() - 6.0, c.y() - 6.0);
            path.quadTo(c.x() + 2.5, c.y() - 5.5, c.x() + 3.5, c.y() + 1.5);
            path.lineTo(c.x() + 7.5, c.y() + 1.5);
            path.lineTo(c.x() + 1.5, c.y() + 8.5);
            path.lineTo(c.x() - 4.5, c.y() + 1.5);
            path.lineTo(c.x() - 1.0, c.y() + 1.5);
            path.quadTo(c.x() - 1.5, c.y() - 1.5, c.x() - 7.0, c.y() - 2.0);
            path.closeSubpath();

            painter.setPen(QPen{strokeCol, 1.1});
            painter.setBrush(fillCol);
            painter.drawPath(path);
            painter.restore();
        }
    }

    // The name of the current UCS; a click opens a menu.
    const auto label = ucsLabelRect();
    painter.setPen(QPen{QColor{0x6f, 0x73, 0x7a}, 1.0});
    painter.setBrush(QColor{0x5a, 0x5d, 0x63, label.contains(currentMousePos_) ? 255 : 190});
    painter.drawRoundedRect(label, 3.0, 3.0);

    QFont labelFont = painter.font();
    labelFont.setPixelSize(10);
    labelFont.setBold(false);
    painter.setFont(labelFont);
    painter.setPen(QColor{0xdf, 0xe1, 0xe5});
    const bool isWorld = document_ == nullptr || document_->ucs().isWorld();
    const auto name = isWorld ? QString{} : QString::fromStdString(document_->ucsState().nameOfCurrent());
    const auto arrow = QStringLiteral(" ▾");
    const auto shown = isWorld ? tl("WCS ▾") : name.isEmpty() ? tl("UCS ▾")
        : painter.fontMetrics().elidedText(name, Qt::ElideRight, static_cast<int>(label.width()) - 20) + arrow;
    painter.drawText(label, Qt::AlignCenter, shown);

    painter.restore();
}

void CanvasWidget::drawSheet(QPainter& painter) const {
    painter.fillRect(rect(), QColor{0x86, 0x8a, 0x91});
    const auto* layout = document_ != nullptr ? document_->findLayout(space_) : nullptr;
    if (layout == nullptr) {
        return;
    }
    const auto onScreen = [this](const core::geometry::BoundingBox& box) {
        return QRectF{worldToScreen(box.min), worldToScreen(box.max)}.normalized();
    };
    const QRectF sheet = onScreen(layout->sheet());
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.fillRect(sheet.translated(4.0, 4.0), QColor{0x4e, 0x51, 0x57, 140});
    painter.fillRect(sheet, Qt::white);
    painter.setPen(QPen{QColor{0x5a, 0x5d, 0x63}, 1.0});
    painter.drawRect(sheet);
    if (layout->margin > 0.0) {
        QPen dashed{QColor{0xb4, 0xb8, 0xbf}, 1.0, Qt::DashLine};
        dashed.setDashPattern({4.0, 4.0});
        painter.setPen(dashed);
        painter.drawRect(onScreen(layout->printable()));
    }
    painter.restore();
}

void CanvasWidget::drawActiveView(QPainter& painter) const {
    if (!activeView_) {
        return;
    }
    const auto& view = std::get<core::model::SheetView>(activeView_->geometry);
    const auto frame = view.boundingBox();
    const QRectF onScreen = QRectF{worldToScreen(frame.min), worldToScreen(frame.max)}.normalized();
    painter.save();
    painter.setPen(QPen{QColor{0x35, 0x74, 0xf0}, 3.0});
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(onScreen);
    painter.restore();
    drawDimensionBadge(
        painter, onScreen.topLeft() + QPointF{8.0, 8.0},
        tl("Scale %1").arg(QString::fromStdString(core::model::scaleText(view.scale))), true
    );
}

void CanvasWidget::drawPaperSpaceUcsIcon(QPainter& painter) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    // Classic AutoCAD Paper Space blue drafting triangle (ekierka) at bottom-left corner
    const double bx = 34.0;
    const double by = static_cast<double>(height()) - 14.0;
    const double triW = 46.0;
    const double triH = 76.0;

    const QColor ucsBlue{0x1d, 0x55, 0xd4};
    painter.setPen(QPen{ucsBlue, 1.15});
    painter.setBrush(Qt::NoBrush);

    // Outer right triangle
    const QPointF pBottomLeft{bx, by};
    const QPointF pBottomRight{bx + triW, by};
    const QPointF pTopLeft{bx, by - triH};

    painter.drawLine(pBottomLeft, pBottomRight);
    painter.drawLine(pBottomLeft, pTopLeft);
    painter.drawLine(pTopLeft, pBottomRight);

    // Small right-angle square at bottom-left corner
    painter.drawRect(QRectF{bx, by - 7.0, 7.0, 7.0});

    // Inner diagonal tick near X label
    painter.drawLine(QPointF{bx + 26.0, by - 11.0}, QPointF{bx + 33.0, by});

    // Y and X labels in blue
    QFont font{QStringLiteral("Segoe UI")};
    font.setPixelSize(11);
    painter.setFont(font);
    painter.drawText(QPointF{bx + 4.0, by - 35.0}, QStringLiteral("Y"));
    painter.drawText(QPointF{bx + 26.0, by - 2.0}, QStringLiteral("X"));

    painter.restore();
}

void CanvasWidget::drawCrosshair(QPainter& painter) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    const double cx = std::round(currentMousePos_.x());
    const double cy = std::round(currentMousePos_.y());
    const double armLen = prefs_.cursorFull ? std::max(width(), height()) : prefs_.cursorArm;
    const double pickboxHalf = prefs_.pickBox / 2.0;

    const QColor crosshairColor = isOnLight()
        ? QColor{0x1e, 0x1f, 0x22}
        : QColor{0xe6, 0xeb, 0xf2};
    painter.setPen(QPen{crosshairColor, 1.0});
    painter.setBrush(Qt::NoBrush);

    // Determine AutoCAD cursor mode:
    // 1) Pickbox-only mode (no '+' crosshair arms, only the square pickbox):
    //    - when selecting objects for a Modify command (awaitingToolSelection_ or Erase),
    //    - when picking an object to Offset (Offset without target yet),
    //    - when dragging a Window/Crossing selection box (selectionBoxActive_).
    const bool pickboxOnlyMode = asksForObject() || (!request_ &&
        (selectionBoxActive_ ||
        awaitingToolSelection_ ||
        (tool_ && !tool_->acquiresPoints())));

    // 2) Point-acquisition mode ('+' crosshair arms only, no central square):
    //    - when actively specifying points in a Draw/Modify tool or dragging a grip.
    const bool pointAcquisitionMode =
        !pickboxOnlyMode &&
        (tool_ || activeGrip_.has_value() || request_);

    if (!pickboxOnlyMode) {
        // Crosshair lines ('+') along the axes of the UCS
        const auto [c, s] = ucsDirectionOnScreen();
        painter.setRenderHint(QPainter::Antialiasing, c != 0.0 && s != 0.0);
        const QPointF alongX{c * armLen, s * armLen};
        const QPointF alongY{s * armLen, -c * armLen};
        painter.drawLine(QPointF{cx, cy} - alongX, QPointF{cx, cy} + alongX);
        painter.drawLine(QPointF{cx, cy} - alongY, QPointF{cx, cy} + alongY);
        painter.setRenderHint(QPainter::Antialiasing, false);
    }

    if (!pointAcquisitionMode) {
        // Central pickbox square
        painter.drawRect(QRectF{
            cx - pickboxHalf,
            cy - pickboxHalf,
            pickboxHalf * 2.0,
            pickboxHalf * 2.0
        });
    }

    painter.restore();
}

void CanvasWidget::drawPointRequest(QPainter& painter) const {
    if (!request_) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    QPen guide{QColor{0xf0, 0x9a, 0x3e, 210}, 1.0, Qt::DashLine};
    guide.setDashPattern({5.0, 4.0});
    painter.setPen(guide);
    const auto& points = request_->points;
    const auto target = asksForWindow() ? currentMousePos_ : worldToScreen(effectiveTargetWorldPoint());
    if (asksForWindow() && !points.empty()) {
        painter.drawRect(QRectF{worldToScreen(points.front()), target}.normalized());
    }
    for (std::size_t i = 0; !asksForWindow() && i < points.size(); i += 2) { // every two points are a line
        painter.drawLine(worldToScreen(points[i]), i + 1 < points.size() ? worldToScreen(points[i + 1]) : target);
    }
    if (cursorInside_) {
        const QString prompt = request_->typed.isEmpty() ? request_->prompts.at(std::ssize(points)) : request_->typed;
        QRectF box{currentMousePos_ + QPointF{14.0, 14.0}, QSizeF{painter.fontMetrics().horizontalAdvance(prompt) + 14.0, 22.0}};
        if (box.right() > width()) {
            box.moveRight(currentMousePos_.x() - 14.0);
        }
        painter.setPen(QPen{QColor{0x5a, 0x5d, 0x63}, 1.0});
        painter.setBrush(QColor{0x2b, 0x2d, 0x30, 235});
        painter.drawRoundedRect(box, 3.0, 3.0);
        painter.setPen(QColor{0xdf, 0xe1, 0xe5});
        painter.drawText(box, Qt::AlignCenter, prompt);
    }
    painter.restore();
}

void CanvasWidget::drawDynamicInput(QPainter& painter) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const double boxW = 224.0;
    const double inputH = 24.0;
    const double rowH = 24.0;
    const double listH = static_cast<double>(dynamicSuggestions_.size()) * rowH;
    const double totalH = inputH + (listH > 0.0 ? (listH + 2.0) : 0.0);

    double baseX = currentMousePos_.x() + 14.0;
    double baseY = currentMousePos_.y() + 14.0;

    if (baseX + boxW + 8.0 > static_cast<double>(width())) {
        baseX = std::max(8.0, currentMousePos_.x() - boxW - 14.0);
    }
    if (baseY + totalH + 8.0 > static_cast<double>(height())) {
        baseY = std::max(8.0, currentMousePos_.y() - totalH - 14.0);
    }

    if (!typedAtCursor_) { // just over the command line, which has the letters
        baseX = 8.0;
        baseY = static_cast<double>(height()) - totalH - 6.0;
    }

    if (typedAtCursor_) {
        // 1. Top Dynamic Command Input Box
        const QRectF inputBoxRect{baseX, baseY, boxW, inputH};
        const QRectF badgeRect{baseX, baseY, 24.0, inputH};
        const QRectF textFieldRect{baseX + 24.0, baseY, boxW - 24.0, inputH};

        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor{0x39, 0x3b, 0x40});
        painter.drawRect(badgeRect);

        const QPixmap cmdPix = CadIcons::icon(CadIconId::CommandLineIcon, 14).pixmap(14, 14);
        painter.drawPixmap(
            static_cast<int>(badgeRect.x() + 5.0),
            static_cast<int>(badgeRect.y() + 5.0),
            cmdPix
        );

        painter.setBrush(QColor{0xff, 0xff, 0xff});
        painter.drawRect(textFieldRect);

        painter.setPen(QPen{QColor{0x35, 0x74, 0xf0}, 1.5});
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(inputBoxRect);

        QFont inputFont{QStringLiteral("Segoe UI")};
        inputFont.setPixelSize(12);
        inputFont.setBold(true);
        painter.setFont(inputFont);
        painter.setPen(QColor{0x1e, 0x1f, 0x22});

        const QRectF textDrawRect = textFieldRect.adjusted(6.0, 0.0, -6.0, 0.0);
        painter.drawText(textDrawRect, Qt::AlignLeft | Qt::AlignVCenter, dynamicInputText_);

        // Draw text caret '|' right after the typed text
        const QFontMetricsF fm{inputFont};
        const double textW = fm.horizontalAdvance(dynamicInputText_);
        const double caretX = std::min(textDrawRect.x() + textW + 1.5, textDrawRect.right() - 2.0);
        painter.setPen(QPen{QColor{0x35, 0x74, 0xf0}, 1.5});
        painter.drawLine(QPointF{caretX, baseY + 4.0}, QPointF{caretX, baseY + inputH - 4.0});

    }

    // 2. Autocomplete Suggestions Dropdown List below the input box
    if (!dynamicSuggestions_.empty()) {
        const double listTop = baseY + inputH + 2.0;
        const QRectF listRect{baseX, listTop, boxW, listH};

        painter.setPen(QPen{QColor{0x86, 0x8a, 0x91}, 1.0});
        painter.setBrush(QColor{0xf2, 0xf4, 0xf7});
        painter.drawRect(listRect);

        QFont rowFont{QStringLiteral("Segoe UI")};
        rowFont.setPixelSize(11);

        for (std::size_t i = 0; i < dynamicSuggestions_.size(); ++i) {
            auto& item = dynamicSuggestions_[i];
            const double rowY = listTop + static_cast<double>(i) * rowH;
            item.itemRect = QRectF{baseX + 1.0, rowY, boxW - 2.0, rowH};

            const bool isSelected = (static_cast<int>(i) == dynamicSelectedIndex_);
            if (isSelected) {
                painter.setPen(QPen{QColor{0x35, 0x74, 0xf0}, 1.0});
                painter.setBrush(QColor{0xdf, 0xe1, 0xe5});
                painter.drawRect(item.itemRect.adjusted(1.0, 1.0, -1.0, -1.0));
            }

            // Tool icon (16x16)
            const QPixmap toolPix =
                CadIcons::icon(static_cast<CadIconId>(item.iconId), 16).pixmap(16, 16);
            painter.drawPixmap(
                static_cast<int>(baseX + 6.0),
                static_cast<int>(rowY + 4.0),
                toolPix
            );

            // Command label
            rowFont.setBold(isSelected);
            painter.setFont(rowFont);
            painter.setPen(QColor{0x1e, 0x1f, 0x22});
            painter.drawText(
                QRectF{baseX + 28.0, rowY, boxW - 34.0, rowH},
                Qt::AlignLeft | Qt::AlignVCenter,
                item.displayLabel
            );
        }
    }

    painter.restore();
}

} // namespace microcad::ui
