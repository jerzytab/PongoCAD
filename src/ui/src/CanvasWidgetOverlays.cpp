// CanvasWidget overlays: viewport header, UCS icon, ViewCube, paper space,
// crosshair and dynamic input.

#include <opencad2d/ui/CadIcons.hpp>
#include <opencad2d/ui/CanvasWidget.hpp>
#include <opencad2d/ui/Theme.hpp>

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

namespace opencad2d::ui {

void CanvasWidget::drawViewportHeader(QPainter& painter) const {
    painter.save();
    QFont font = painter.font();
    font.setPixelSize(11);
    painter.setFont(font);
    painter.setPen(QColor{0x9d, 0xa5, 0xb4});
    painter.drawText(
        QPointF{10.0, 18.0},
        QStringLiteral("[-][Góra][Model szkieletowy 2D]")
    );
    painter.restore();
}

void CanvasWidget::drawUcsIcon(QPainter& painter) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    const double w = static_cast<double>(width());
    const double h = static_cast<double>(height());
    const double axisLen = 42.0;
    const double margin = axisLen + 24.0;

    // AutoCAD UCSICON = ORigin behavior (Screenshots 1 & 2):
    // When World Origin (0,0) is visible inside viewport margins, draw UCS icon at (0,0).
    // When panned so (0,0) is outside the viewport, park the UCS icon at bottom-left corner!
    const QPointF originScreen = worldToScreen({0.0, 0.0});
    const bool originInsideViewport =
        originScreen.x() >= margin &&
        originScreen.x() <= (w - margin) &&
        originScreen.y() >= margin &&
        originScreen.y() <= (h - margin);

    const double baseX = originInsideViewport ? std::round(originScreen.x()) : 52.0;
    const double baseY = originInsideViewport ? std::round(originScreen.y()) : (h - 52.0);

    const int q = viewport_.quarterTurns();
    const double c = (q == 0) ? 1.0 : ((q == 2) ? -1.0 : 0.0);
    const double s = (q == 1) ? 1.0 : ((q == 3) ? -1.0 : 0.0);

    // Screen unit vectors for +X and +Y
    const QPointF xEnd{baseX + c * axisLen, baseY + s * axisLen};
    const QPointF yEnd{baseX + s * axisLen, baseY - c * axisLen};

    painter.setPen(QPen{QColor{0xc8, 0xd0, 0xdc}, 1.0});

    // Origin square
    painter.drawRect(QRectF{baseX - 4.0, baseY - 4.0, 8.0, 8.0});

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
    const int q = viewport_.quarterTurns();
    const double rotDeg = static_cast<double>(q) * 90.0;

    // Rotated Compass ring + Center "GÓRA" cube face
    painter.save();
    painter.translate(centerX, centerY);
    painter.rotate(rotDeg);

    painter.setPen(QPen{QColor{0x6f, 0x77, 0x85, hoveringViewCube_ ? 235 : 180}, 1.2});
    painter.setBrush(QColor{0x4b, 0x52, 0x5e, hoveringViewCube_ ? 195 : 140});
    painter.drawEllipse(QPointF{0.0, 0.0}, outerRadius, outerRadius);

    painter.setBrush(CadPalette::kCanvasBg);
    painter.drawEllipse(QPointF{0.0, 0.0}, innerRadius, innerRadius);

    // Compass labels: PN, W, Pd, Z
    QFont compassFont = painter.font();
    compassFont.setPixelSize(9);
    compassFont.setBold(true);
    painter.setFont(compassFont);
    painter.setPen(QColor{0xd5, 0xdc, 0xe6});

    painter.drawText(QRectF{-12.0, -outerRadius, 24.0, 12.0}, Qt::AlignCenter, QStringLiteral("PN"));
    painter.drawText(QRectF{-12.0, innerRadius - 1.0, 24.0, 12.0}, Qt::AlignCenter, QStringLiteral("Pd"));
    painter.drawText(QRectF{-outerRadius, -6.0, 12.0, 12.0}, Qt::AlignCenter, QStringLiteral("Z"));
    painter.drawText(QRectF{innerRadius - 1.0, -6.0, 12.0, 12.0}, Qt::AlignCenter, QStringLiteral("W"));

    // Center "GÓRA" cube face
    const QRectF cubeRect{-19.0, -19.0, 38.0, 38.0};
    painter.setPen(QPen{QColor{0x9d, 0xa6, 0xb5}, 1.2});
    painter.setBrush(QColor{0x6c, 0x73, 0x80, hoveringViewCube_ ? 240 : 210});
    painter.drawRect(cubeRect);

    painter.setPen(QColor{0x1e, 0x22, 0x29});
    painter.drawText(cubeRect, Qt::AlignCenter, QStringLiteral("GÓRA"));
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
                ? QColor{0x58, 0xa6, 0xff, 245}
                : QColor{0x74, 0x7d, 0x8c, 220};
            const QColor strokeCol = leftHovered
                ? QColor{0xff, 0xff, 0xff}
                : QColor{0xb8, 0xc2, 0xd1};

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
                ? QColor{0x58, 0xa6, 0xff, 245}
                : QColor{0x74, 0x7d, 0x8c, 220};
            const QColor strokeCol = rightHovered
                ? QColor{0xff, 0xff, 0xff}
                : QColor{0xb8, 0xc2, 0xd1};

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

    // "GUW" dropdown pill below compass
    const QRectF guwRect{centerX - 19.0, centerY + outerRadius + 6.0, 38.0, 14.0};
    painter.setPen(QPen{QColor{0x6c, 0x73, 0x80}, 1.0});
    painter.setBrush(QColor{0x55, 0x5c, 0x68, 190});
    painter.drawRoundedRect(guwRect, 2.0, 2.0);

    QFont guwFont = painter.font();
    guwFont.setPixelSize(8);
    guwFont.setBold(false);
    painter.setFont(guwFont);
    painter.setPen(QColor{0xdc, 0xe2, 0xec});
    painter.drawText(guwRect, Qt::AlignCenter, QStringLiteral("GUW ▾"));

    painter.restore();
}

void CanvasWidget::drawPaperSpace(QPainter& painter) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    const double w = static_cast<double>(width());
    const double h = static_cast<double>(height());

    // 1. Medium-grey Paper Space pasteboard background (Screenshot: #828282)
    painter.fillRect(rect(), QColor{0x82, 0x82, 0x82});

    if (w <= 0.0 || h <= 0.0) {
        painter.restore();
        return;
    }

    // 2. White Paper Sheet (centered slightly left as in AutoCAD Layout1 screenshot, zoomable/pannable)
    const double basePaperH = std::max(180.0, h * 0.905);
    const double basePaperW = basePaperH * 1.345;
    const double paperW = std::round(basePaperW * paperZoomFactor_);
    const double paperH = std::round(basePaperH * paperZoomFactor_);

    const double centerScreenX = w * 0.408 + paperPanOffset_.x;
    const double centerScreenY = h * 0.495 + paperPanOffset_.y;
    const double paperLeft = std::round(centerScreenX - paperW * 0.5);
    const double paperTop = std::round(centerScreenY - paperH * 0.5);
    const QRectF paperRect{paperLeft, paperTop, paperW, paperH};

    // Subtle drop shadow behind the white paper sheet
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor{0x50, 0x50, 0x50, 140});
    painter.drawRect(paperRect.translated(4.0, 4.0));
    painter.setBrush(QColor{0x64, 0x64, 0x64, 100});
    painter.drawRect(paperRect.translated(2.0, 2.0));

    // White sheet fill
    painter.setPen(QPen{QColor{0x5e, 0x5e, 0x5e}, 1.0});
    painter.setBrush(QColor{0xff, 0xff, 0xff});
    painter.drawRect(paperRect);

    // 3. Dashed Printable Area Margin inside the paper sheet
    const double marginX = std::round(paperW * 0.066);
    const double marginY = std::round(paperH * 0.056);
    const QRectF printableRect{
        paperLeft + marginX,
        paperTop + marginY,
        paperW - 2.0 * marginX,
        paperH - 2.0 * marginY
    };
    QPen dashPen{QColor{0x8c, 0x8c, 0x8c}, 1.0, Qt::DashLine};
    dashPen.setDashPattern({4.0, 4.0});
    painter.setPen(dashPen);
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(printableRect);

    // 4. Inner Viewport (Rzutnia) with 35x25 (7x5 major) CAD grid + Red Y and Green X axes
    const double vpInsetX = std::round(paperW * 0.155);
    const double vpInsetY = std::round(paperH * 0.132);
    const double vpLeft = paperLeft + vpInsetX;
    const double vpTop = paperTop + vpInsetY;
    const double vpW = std::round(paperW - 2.0 * vpInsetX);
    const double vpH = std::round(paperH - 2.0 * vpInsetY);
    const QRectF viewportRect{vpLeft, vpTop, vpW, vpH};

    if (gridVisible_ && vpW > 20.0 && vpH > 20.0) {
        constexpr int kMinorCols = 35; // 7 major columns * 5 minor subdivisions
        constexpr int kMinorRows = 25; // 5 major rows * 5 minor subdivisions
        const double stepX = vpW / static_cast<double>(kMinorCols);
        const double stepY = vpH / static_cast<double>(kMinorRows);

        // Minor grid lines
        painter.setPen(QPen{QColor{0xdc, 0xdc, 0xdc}, 1.0});
        for (int col = 1; col < kMinorCols; ++col) {
            if (col % 5 == 0) {
                continue;
            }
            const double gx = std::round(vpLeft + static_cast<double>(col) * stepX);
            painter.drawLine(QPointF{gx, vpTop}, QPointF{gx, vpTop + vpH});
        }
        for (int row = 1; row < kMinorRows; ++row) {
            if (row % 5 == 0) {
                continue;
            }
            const double gy = std::round(vpTop + static_cast<double>(row) * stepY);
            painter.drawLine(QPointF{vpLeft, gy}, QPointF{vpLeft + vpW, gy});
        }

        // Major grid lines (every 5th line)
        painter.setPen(QPen{QColor{0xb5, 0xb5, 0xb5}, 1.0});
        for (int col = 5; col < kMinorCols; col += 5) {
            if (col == 5) {
                continue; // Drawn as Red vertical axis below
            }
            const double gx = std::round(vpLeft + static_cast<double>(col) * stepX);
            painter.drawLine(QPointF{gx, vpTop}, QPointF{gx, vpTop + vpH});
        }
        for (int row = 5; row < kMinorRows; row += 5) {
            const double gy = std::round(vpTop + static_cast<double>(row) * stepY);
            painter.drawLine(QPointF{vpLeft, gy}, QPointF{vpLeft + vpW, gy});
        }

        // Red vertical axis at 1st major column (col = 5) inside viewport (1:1 as in Screenshot!)
        const double redAxisX = std::round(vpLeft + 5.0 * stepX);
        painter.setPen(QPen{QColor{0xb8, 0x4a, 0x4a}, 1.0});
        painter.drawLine(QPointF{redAxisX, vpTop}, QPointF{redAxisX, vpTop + vpH});

        // Viewport dark border (top, left, right, and bottom-left segment before redAxisX)
        painter.setPen(QPen{QColor{0x2b, 0x2b, 0x2b}, 1.0});
        painter.drawLine(QPointF{vpLeft, vpTop}, QPointF{vpLeft + vpW, vpTop});
        painter.drawLine(QPointF{vpLeft, vpTop}, QPointF{vpLeft, vpTop + vpH});
        painter.drawLine(QPointF{vpLeft + vpW, vpTop}, QPointF{vpLeft + vpW, vpTop + vpH});
        painter.drawLine(QPointF{vpLeft, vpTop + vpH}, QPointF{redAxisX, vpTop + vpH});

        // Green horizontal axis along bottom of viewport from redAxisX to right edge
        painter.setPen(QPen{QColor{0x3d, 0x99, 0x4b}, 1.2});
        painter.drawLine(QPointF{redAxisX, vpTop + vpH}, QPointF{vpLeft + vpW, vpTop + vpH});
    } else {
        painter.setPen(QPen{QColor{0x2b, 0x2b, 0x2b}, 1.0});
        painter.setBrush(Qt::NoBrush);
        painter.drawRect(viewportRect);
    }

    painter.restore();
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
    const double armLen = 48.0;
    const double pickboxHalf = 4.0;

    const QColor crosshairColor = paperSpaceMode_
        ? QColor{0x1e, 0x22, 0x28}
        : QColor{0xe6, 0xeb, 0xf2};
    painter.setPen(QPen{crosshairColor, 1.0});
    painter.setBrush(Qt::NoBrush);

    // Determine AutoCAD cursor mode:
    // 1) Pickbox-only mode (no '+' crosshair arms, only the square pickbox):
    //    - when selecting objects for a Modify command (awaitingToolSelection_ or Erase),
    //    - when picking an object to Offset (Offset without target yet),
    //    - when dragging a Window/Crossing selection box (selectionBoxActive_).
    const bool pickboxOnlyMode =
        selectionBoxActive_ ||
        awaitingToolSelection_ ||
        (tool_ && !tool_->acquiresPoints());

    // 2) Point-acquisition mode ('+' crosshair arms only, no central square):
    //    - when actively specifying points in a Draw/Modify tool or dragging a grip.
    const bool pointAcquisitionMode =
        !pickboxOnlyMode &&
        (tool_ || activeGrip_.has_value());

    if (!pickboxOnlyMode) {
        // Horizontal and vertical crosshair lines ('+')
        painter.drawLine(QPointF{cx - armLen, cy}, QPointF{cx + armLen, cy});
        painter.drawLine(QPointF{cx, cy - armLen}, QPointF{cx, cy + armLen});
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

    // 1. Top Dynamic Command Input Box
    const QRectF inputBoxRect{baseX, baseY, boxW, inputH};
    const QRectF badgeRect{baseX, baseY, 24.0, inputH};
    const QRectF textFieldRect{baseX + 24.0, baseY, boxW - 24.0, inputH};

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor{0x38, 0x3f, 0x4b});
    painter.drawRect(badgeRect);

    const QPixmap cmdPix = CadIcons::icon(CadIconId::CommandLineIcon, 14).pixmap(14, 14);
    painter.drawPixmap(
        static_cast<int>(badgeRect.x() + 5.0),
        static_cast<int>(badgeRect.y() + 5.0),
        cmdPix
    );

    painter.setBrush(QColor{0xff, 0xff, 0xff});
    painter.drawRect(textFieldRect);

    painter.setPen(QPen{QColor{0x38, 0x8b, 0xf2}, 1.5});
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(inputBoxRect);

    QFont inputFont{QStringLiteral("Segoe UI")};
    inputFont.setPixelSize(12);
    inputFont.setBold(true);
    painter.setFont(inputFont);
    painter.setPen(QColor{0x18, 0x1a, 0x1f});

    const QRectF textDrawRect = textFieldRect.adjusted(6.0, 0.0, -6.0, 0.0);
    painter.drawText(textDrawRect, Qt::AlignLeft | Qt::AlignVCenter, dynamicInputText_);

    // Draw text caret '|' right after the typed text
    const QFontMetricsF fm{inputFont};
    const double textW = fm.horizontalAdvance(dynamicInputText_);
    const double caretX = std::min(textDrawRect.x() + textW + 1.5, textDrawRect.right() - 2.0);
    painter.setPen(QPen{QColor{0x2f, 0x65, 0xca}, 1.5});
    painter.drawLine(QPointF{caretX, baseY + 4.0}, QPointF{caretX, baseY + inputH - 4.0});

    // 2. Autocomplete Suggestions Dropdown List below the input box
    if (!dynamicSuggestions_.empty()) {
        const double listTop = baseY + inputH + 2.0;
        const QRectF listRect{baseX, listTop, boxW, listH};

        painter.setPen(QPen{QColor{0x7b, 0x82, 0x8f}, 1.0});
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
                painter.setPen(QPen{QColor{0x38, 0x8b, 0xf2}, 1.0});
                painter.setBrush(QColor{0xd2, 0xe4, 0xfc});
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
            painter.setPen(QColor{0x18, 0x1a, 0x1f});
            painter.drawText(
                QRectF{baseX + 28.0, rowY, boxW - 34.0, rowH},
                Qt::AlignLeft | Qt::AlignVCenter,
                item.displayLabel
            );
        }
    }

    painter.restore();
}

} // namespace opencad2d::ui
