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
#include <QStringList>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace opencad2d::ui {

namespace {

struct CommandCatalogEntry {
    const char* primaryCommand;
    const char* aliasShort;
    const char* englishName;
    const char* displayTitle;
    CadIconId iconId;
};

constexpr CommandCatalogEntry kCommandCatalog[] = {
    {"LINIA", "L", "LINE", "LINIA (L)", CadIconId::DrawLine},
    {"PLINIA", "PL", "PLINE", "PLINIA (PL)", CadIconId::DrawPolyline},
    {"PROSTA", "XL", "XLINE", "PROSTA (XL)", CadIconId::DrawXLine},
    {"PROMIEŃ", "RAY", "RAY", "PROMIEŃ (RAY)", CadIconId::DrawRay},
    {"WIELOBOK", "POL", "POLYGON", "WIELOBOK (POL)", CadIconId::DrawPolygon},
    {"PROSTOKĄT", "REC", "RECTANG", "PROSTOKĄT (REC)", CadIconId::DrawRectangle},
    {"ŁUK", "A", "ARC", "ŁUK (A)", CadIconId::DrawArc},
    {"OKRĄG", "C", "CIRCLE", "OKRĄG (C)", CadIconId::DrawCircle},
    {"CHMURKA", "REVCLOUD", "REVCLOUD", "CHMURKA", CadIconId::DrawRevCloud},
    {"SPLAJN", "SPL", "SPLINE", "SPLAJN (SPL)", CadIconId::DrawSpline},
    {"ELIPSA", "EL", "ELLIPSE", "ELIPSA (EL)", CadIconId::DrawEllipse},
    {"BLOK", "B", "BLOCK", "BLOK (B)", CadIconId::DrawMakeBlock},
    {"WSTAW", "I", "INSERT", "WSTAW (I)", CadIconId::DrawInsertBlock},
    {"PUNKT", "PO", "POINT", "PUNKT (PO)", CadIconId::DrawPoint},
    {"KRESKOWANIE", "H", "HATCH", "KRESKOWANIE (H)", CadIconId::DrawHatch},
    {"GRADIENT", "GD", "GRADIENT", "GRADIENT (GD)", CadIconId::DrawGradient},
    {"REGION", "REG", "REGION", "REGION (REG)", CadIconId::DrawRegion},
    {"TABELA", "TB", "TABLE", "TABELA (TB)", CadIconId::DrawTable},
    {"WTEKST", "T", "MTEXT", "WTEKST (T)", CadIconId::DrawMText},
    {"WYMAŻ", "E", "ERASE", "WYMAŻ (E)", CadIconId::ModErase},
    {"KOPIUJ", "CO", "COPY", "KOPIUJ (CO)", CadIconId::ModCopy},
    {"LUSTRO", "MI", "MIRROR", "LUSTRO (MI)", CadIconId::ModMirror},
    {"ODSUNIĘCIE", "O", "OFFSET", "ODSUNIĘCIE (O)", CadIconId::ModOffset},
    {"SZYK", "AR", "ARRAY", "SZYK (AR)", CadIconId::ModArray},
    {"PRZESUŃ", "M", "MOVE", "PRZESUŃ (M)", CadIconId::ModMove},
    {"OBRÓĆ", "RO", "ROTATE", "OBRÓĆ (RO)", CadIconId::ModRotate},
    {"SKALA", "SC", "SCALE", "SKALA (SC)", CadIconId::ModScale},
    {"ROZCIĄGNIJ", "S", "STRETCH", "ROZCIĄGNIJ (S)", CadIconId::ModStretch},
    {"PRZETNIJ", "TR", "TRIM", "PRZETNIJ (TR)", CadIconId::ModTrim},
    {"WYDŁUŻ", "EX", "EXTEND", "WYDŁUŻ (EX)", CadIconId::ModExtend},
    {"PRZERWIJ", "BR", "BREAK", "PRZERWIJ (BR)", CadIconId::ModBreak},
    {"POŁĄCZ", "J", "JOIN", "POŁĄCZ (J)", CadIconId::ModJoin},
    {"FAZUJ", "CHA", "CHAMFER", "FAZUJ (CHA)", CadIconId::ModChamfer},
    {"ZAOKRĄGL", "F", "FILLET", "ZAOKRĄGL (F)", CadIconId::ModFillet},
    {"ROZBIJ", "X", "EXPLODE", "ROZBIJ (X)", CadIconId::ModExplode},
    {"WYMIAR", "DIM", "DIM", "WYMIAR (DIM)", CadIconId::DimLinear},
    {"WYMZESP", "DLI", "DIMLINEAR", "WYMZESP (DLI)", CadIconId::DimLinear},
    {"WYMPROM", "DRA", "DIMRADIUS", "WYMPROM (DRA)", CadIconId::DimRadius},
    {"WYMŚRED", "DDI", "DIMDIAMETER", "WYMŚRED (DDI)", CadIconId::DimDiameter},
    {"WYMKĄT", "DAN", "DIMANGULAR", "WYMKĄT (DAN)", CadIconId::DimAngular},
    {"WARSTWA", "LA", "LAYER", "WARSTWA (LA)", CadIconId::LayerManager},
    {"WŁAŚCIWOŚCI", "PR", "PROPERTIES", "WŁAŚCIWOŚCI (PR)", CadIconId::PropertiesPalette},
    {"DOPASUJ", "MA", "MATCHPROP", "DOPASUJ (MA)", CadIconId::MatchProperties},
    {"ZOOM", "Z", "ZOOM", "ZOOM (Z)", CadIconId::ZoomRealtime},
    {"PAN", "P", "PAN", "PAN (P)", CadIconId::Pan},
    {"SIATKA", "GRID", "GRID", "SIATKA (GRID)", CadIconId::StatusGrid},
    {"OSNAP", "OS", "OSNAP", "OSNAP (OS)", CadIconId::StatusOSnap},
    {"ORTO", "ORTHO", "ORTHO", "ORTO (F8)", CadIconId::StatusOrtho},
    {"KALKULATOR", "QC", "QUICKCALC", "KALKULATOR (QC)", CadIconId::Calculator},
    {"OPCJE", "OP", "OPTIONS", "OPCJE (OP)", CadIconId::OptionsCheck},
};

} // namespace

CanvasWidget::CanvasWidget(QWidget* parent)
    : QWidget{parent} {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::BlankCursor);
}

core::geometry::Vec2 CanvasWidget::screenToWorld(const QPointF& screenPos) const noexcept {
    const double originScreenX = 60.0 + panOffsetWorld_.x * pixelsPerUnit_;
    const double originScreenY = static_cast<double>(height()) - 60.0 - panOffsetWorld_.y * pixelsPerUnit_;

    const double u = (screenPos.x() - originScreenX) / pixelsPerUnit_;
    const double v = (originScreenY - screenPos.y()) / pixelsPerUnit_;

    const int q = ((viewRotationQuarterTurns_ % 4) + 4) % 4;
    const double c = (q == 0) ? 1.0 : ((q == 2) ? -1.0 : 0.0);
    const double s = (q == 1) ? 1.0 : ((q == 3) ? -1.0 : 0.0);

    const double worldX = c * u - s * v;
    const double worldY = s * u + c * v;
    return {worldX, worldY};
}

QPointF CanvasWidget::worldToScreen(const core::geometry::Vec2& worldPos) const noexcept {
    const double originScreenX = 60.0 + panOffsetWorld_.x * pixelsPerUnit_;
    const double originScreenY = static_cast<double>(height()) - 60.0 - panOffsetWorld_.y * pixelsPerUnit_;

    const int q = ((viewRotationQuarterTurns_ % 4) + 4) % 4;
    const double c = (q == 0) ? 1.0 : ((q == 2) ? -1.0 : 0.0);
    const double s = (q == 1) ? 1.0 : ((q == 3) ? -1.0 : 0.0);

    const double u = c * worldPos.x + s * worldPos.y;
    const double v = -s * worldPos.x + c * worldPos.y;

    const double screenX = originScreenX + u * pixelsPerUnit_;
    const double screenY = originScreenY - v * pixelsPerUnit_;
    return {screenX, screenY};
}

bool CanvasWidget::isGridVisible() const noexcept {
    return gridVisible_;
}

void CanvasWidget::setGridVisible(bool visible) {
    gridVisible_ = visible;
    update();
}

bool CanvasWidget::isPaperSpace() const noexcept {
    return paperSpaceMode_;
}

void CanvasWidget::setPaperSpace(bool paperSpace) {
    if (paperSpaceMode_ == paperSpace) {
        return;
    }
    paperSpaceMode_ = paperSpace;
    if (paperSpaceMode_) {
        hoveringViewCube_ = false;
        if (!isPanning_) {
            setCursor(Qt::BlankCursor);
        }
    }
    update();
}

void CanvasWidget::panByScreenDelta(double dx, double dy) {
    if (paperSpaceMode_) {
        paperPanOffset_.x += dx;
        paperPanOffset_.y += dy;
    } else {
        panOffsetWorld_.x += dx / pixelsPerUnit_;
        panOffsetWorld_.y -= dy / pixelsPerUnit_;
    }
    update();
}

void CanvasWidget::zoomExtents() {
    if (paperSpaceMode_) {
        paperPanOffset_ = {0.0, 0.0};
        paperZoomFactor_ = 1.0;
    } else {
        panOffsetWorld_ = {50.0, 15.0};
        pixelsPerUnit_ = 2.4;
        viewRotationQuarterTurns_ = 0;
    }
    update();
}

void CanvasWidget::rotateView90(int deltaQuarterTurns) {
    const QPointF centerScreen{
        static_cast<double>(width()) * 0.5,
        static_cast<double>(height()) * 0.5
    };
    const auto centerWorld = screenToWorld(centerScreen);

    viewRotationQuarterTurns_ = ((viewRotationQuarterTurns_ + deltaQuarterTurns) % 4 + 4) % 4;

    const QPointF newCenterScreen = worldToScreen(centerWorld);
    panOffsetWorld_.x -= (newCenterScreen.x() - centerScreen.x()) / pixelsPerUnit_;
    panOffsetWorld_.y += (newCenterScreen.y() - centerScreen.y()) / pixelsPerUnit_;
    update();
}

QRectF CanvasWidget::viewCubeHoverZone() const noexcept {
    const double w = static_cast<double>(width());
    return QRectF{w - 134.0, 4.0, 130.0, 134.0};
}

QRectF CanvasWidget::rollLeftButtonRect() const noexcept {
    const double centerX = static_cast<double>(width()) - 68.0;
    const double centerY = 68.0;
    const double outerRadius = 40.0;
    return QRectF{centerX + 8.0, centerY - outerRadius - 22.0, 24.0, 22.0};
}

QRectF CanvasWidget::rollRightButtonRect() const noexcept {
    const double centerX = static_cast<double>(width()) - 68.0;
    const double centerY = 68.0;
    const double outerRadius = 40.0;
    return QRectF{centerX + 34.0, centerY - outerRadius - 6.0, 24.0, 22.0};
}

void CanvasWidget::paintEvent(QPaintEvent* /*event*/) {
    QPainter painter{this};

    if (paperSpaceMode_) {
        drawPaperSpace(painter);
        drawPaperSpaceUcsIcon(painter);
        if ((cursorInside_ || dynamicInputActive_) && !isPanning_) {
            drawCrosshair(painter);
        }
        if (dynamicInputActive_ && !isPanning_) {
            drawDynamicInput(painter);
        }
        return;
    }

    painter.fillRect(rect(), CadPalette::kCanvasBg);

    if (gridVisible_) {
        drawGrid(painter);
    }

    drawViewportHeader(painter);
    drawUcsIcon(painter);
    drawViewCube(painter);

    if ((cursorInside_ || dynamicInputActive_) && !isPanning_ && !hoveringViewCube_) {
        drawCrosshair(painter);
    }
    if (dynamicInputActive_ && !isPanning_) {
        drawDynamicInput(painter);
    }
}

void CanvasWidget::contextMenuEvent(QContextMenuEvent* event) {
    emit canvasContextMenuRequested(event->globalPos());
    event->accept();
}

void CanvasWidget::mouseMoveEvent(QMouseEvent* event) {
    cursorInside_ = true;
    currentMousePos_ = event->position();

    if (isPanning_) {
        const QPointF delta = currentMousePos_ - lastMousePos_;
        if (paperSpaceMode_) {
            paperPanOffset_.x += delta.x();
            paperPanOffset_.y += delta.y();
        } else {
            panOffsetWorld_.x += delta.x() / pixelsPerUnit_;
            panOffsetWorld_.y -= delta.y() / pixelsPerUnit_;
        }
        lastMousePos_ = currentMousePos_;
    } else if (!paperSpaceMode_) {
        hoveringViewCube_ = viewCubeHoverZone().contains(currentMousePos_);
        if (hoveringViewCube_) {
            const bool overArrow =
                rollLeftButtonRect().contains(currentMousePos_) ||
                rollRightButtonRect().contains(currentMousePos_);
            setCursor(overArrow ? Qt::PointingHandCursor : Qt::ArrowCursor);
        } else {
            setCursor(Qt::BlankCursor);
        }
    } else {
        hoveringViewCube_ = false;
        setCursor(Qt::BlankCursor);
    }

    const auto worldPos = screenToWorld(currentMousePos_);
    emit cursorWorldPositionChanged(worldPos.x, worldPos.y);
    update();
}

void CanvasWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        const QPointF clickPos = event->position();

        // Check ViewCube 90-degree rotation buttons when hovering ViewCube in Model Space
        if (!paperSpaceMode_ && hoveringViewCube_) {
            if (rollLeftButtonRect().contains(clickPos)) {
                rotateView90(-1);
                event->accept();
                return;
            }
            if (rollRightButtonRect().contains(clickPos)) {
                rotateView90(1);
                event->accept();
                return;
            }
        }

        if (dynamicInputActive_) {
            for (std::size_t i = 0; i < dynamicSuggestions_.size(); ++i) {
                if (dynamicSuggestions_[i].itemRect.contains(clickPos)) {
                    dynamicSelectedIndex_ = static_cast<int>(i);
                    submitDynamicInput();
                    event->accept();
                    return;
                }
            }
            // Clicking outside the suggestion list closes dynamic input
            dynamicInputActive_ = false;
            dynamicInputText_.clear();
            dynamicSuggestions_.clear();
            update();
        }
    }

    if (event->button() == Qt::MiddleButton) {
        isPanning_ = true;
        lastMousePos_ = event->position();
        setCursor(Qt::ClosedHandCursor);
        update();
    }
    QWidget::mousePressEvent(event);
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::MiddleButton) {
        isPanning_ = false;
        hoveringViewCube_ = !paperSpaceMode_ && viewCubeHoverZone().contains(currentMousePos_);
        setCursor(hoveringViewCube_ ? Qt::ArrowCursor : Qt::BlankCursor);
        update();
    }
    QWidget::mouseReleaseEvent(event);
}

void CanvasWidget::wheelEvent(QWheelEvent* event) {
    const QPointF cursorPos = event->position();
    const double zoomFactor = event->angleDelta().y() > 0 ? 1.18 : (1.0 / 1.18);

    if (paperSpaceMode_) {
        const double prevZoom = paperZoomFactor_;
        paperZoomFactor_ = std::clamp(paperZoomFactor_ * zoomFactor, 0.15, 50.0);
        const double ratio = paperZoomFactor_ / prevZoom;
        const QPointF center{static_cast<double>(width()) * 0.41, static_cast<double>(height()) * 0.49};
        const QPointF rel = cursorPos - (center + QPointF{paperPanOffset_.x, paperPanOffset_.y});
        paperPanOffset_.x -= rel.x() * (ratio - 1.0);
        paperPanOffset_.y -= rel.y() * (ratio - 1.0);
        update();
        return;
    }

    const auto worldBefore = screenToWorld(cursorPos);
    pixelsPerUnit_ = std::clamp(pixelsPerUnit_ * zoomFactor, 1e-12, 1e12);

    const QPointF newScreenPos = worldToScreen(worldBefore);
    panOffsetWorld_.x -= (newScreenPos.x() - cursorPos.x()) / pixelsPerUnit_;
    panOffsetWorld_.y += (newScreenPos.y() - cursorPos.y()) / pixelsPerUnit_;

    const auto updatedWorld = screenToWorld(cursorPos);
    emit cursorWorldPositionChanged(updatedWorld.x, updatedWorld.y);
    update();
}

void CanvasWidget::keyPressEvent(QKeyEvent* event) {
    if (handleDynamicKeyPress(event)) {
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

bool CanvasWidget::handleDynamicKeyPress(QKeyEvent* event) {
    if (!event) {
        return false;
    }

    const int key = event->key();
    const Qt::KeyboardModifiers mods = event->modifiers();

    // Ignore Ctrl / Alt shortcuts so standard menus/shortcuts continue to work
    if ((mods & Qt::ControlModifier) || (mods & Qt::AltModifier)) {
        return false;
    }

    if (dynamicInputActive_) {
        if (key == Qt::Key_Escape) {
            dynamicInputActive_ = false;
            dynamicInputText_.clear();
            dynamicSuggestions_.clear();
            update();
            return true;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
            submitDynamicInput();
            return true;
        }
        if (key == Qt::Key_Backspace) {
            dynamicInputText_.chop(1);
            if (dynamicInputText_.isEmpty()) {
                dynamicInputActive_ = false;
                dynamicSuggestions_.clear();
            } else {
                updateDynamicSuggestions();
            }
            update();
            return true;
        }
        if (key == Qt::Key_Down) {
            if (!dynamicSuggestions_.empty()) {
                dynamicSelectedIndex_ =
                    (dynamicSelectedIndex_ + 1) % static_cast<int>(dynamicSuggestions_.size());
                update();
            }
            return true;
        }
        if (key == Qt::Key_Up) {
            if (!dynamicSuggestions_.empty()) {
                const int count = static_cast<int>(dynamicSuggestions_.size());
                dynamicSelectedIndex_ = (dynamicSelectedIndex_ - 1 + count) % count;
                update();
            }
            return true;
        }
        if (key == Qt::Key_Tab) {
            if (!dynamicSuggestions_.empty() &&
                dynamicSelectedIndex_ >= 0 &&
                dynamicSelectedIndex_ < static_cast<int>(dynamicSuggestions_.size())) {
                dynamicInputText_ =
                    dynamicSuggestions_[static_cast<std::size_t>(dynamicSelectedIndex_)].command;
                updateDynamicSuggestions();
                update();
            }
            return true;
        }
    }

    // Check if the pressed key is a printable command character (letter, digit, _, -, .)
    const QString text = event->text();
    if (!text.isEmpty()) {
        const QChar ch = text.at(0);
        if (ch.isLetterOrNumber() || ch == QLatin1Char('_') || ch == QLatin1Char('-')) {
            if (!cursorInside_) {
                const QPoint localCursor = mapFromGlobal(QCursor::pos());
                if (rect().contains(localCursor)) {
                    currentMousePos_ = QPointF{localCursor};
                    cursorInside_ = true;
                } else {
                    currentMousePos_ = QPointF{width() * 0.5, height() * 0.5};
                }
            }
            dynamicInputActive_ = true;
            dynamicInputText_.append(text.toUpper());
            updateDynamicSuggestions();
            setFocus();
            update();
            return true;
        }
    }

    return false;
}

void CanvasWidget::updateDynamicSuggestions() {
    dynamicSuggestions_.clear();
    dynamicSelectedIndex_ = 0;

    const QString query = dynamicInputText_.trimmed().toUpper();
    if (query.isEmpty()) {
        return;
    }

    std::vector<DynamicSuggestion> prefixMatches;
    std::vector<DynamicSuggestion> substringMatches;

    for (const auto& entry : kCommandCatalog) {
        const QString primary = QString::fromUtf8(entry.primaryCommand);
        const QString alias = QString::fromUtf8(entry.aliasShort);
        const QString english = QString::fromUtf8(entry.englishName);
        const QString display = QString::fromUtf8(entry.displayTitle);

        const bool isPrefix =
            primary.startsWith(query, Qt::CaseInsensitive) ||
            alias.startsWith(query, Qt::CaseInsensitive) ||
            english.startsWith(query, Qt::CaseInsensitive);

        const bool isSubstring =
            !isPrefix && (
                primary.contains(query, Qt::CaseInsensitive) ||
                english.contains(query, Qt::CaseInsensitive)
            );

        if (isPrefix) {
            prefixMatches.push_back(DynamicSuggestion{
                primary,
                QStringLiteral("%1   [%2]").arg(display, english),
                static_cast<int>(entry.iconId),
                QRectF{}
            });
        } else if (isSubstring) {
            substringMatches.push_back(DynamicSuggestion{
                primary,
                QStringLiteral("%1   [%2]").arg(display, english),
                static_cast<int>(entry.iconId),
                QRectF{}
            });
        }
    }

    for (auto& item : prefixMatches) {
        if (dynamicSuggestions_.size() >= 7) {
            break;
        }
        dynamicSuggestions_.push_back(std::move(item));
    }
    for (auto& item : substringMatches) {
        if (dynamicSuggestions_.size() >= 7) {
            break;
        }
        dynamicSuggestions_.push_back(std::move(item));
    }
}

void CanvasWidget::submitDynamicInput() {
    QString cmdToExecute = dynamicInputText_.trimmed();
    if (!dynamicSuggestions_.empty() &&
        dynamicSelectedIndex_ >= 0 &&
        dynamicSelectedIndex_ < static_cast<int>(dynamicSuggestions_.size())) {
        cmdToExecute =
            dynamicSuggestions_[static_cast<std::size_t>(dynamicSelectedIndex_)].command;
    }

    dynamicInputActive_ = false;
    dynamicInputText_.clear();
    dynamicSuggestions_.clear();
    update();

    if (!cmdToExecute.isEmpty()) {
        emit dynamicCommandSubmitted(cmdToExecute);
    }
}

void CanvasWidget::leaveEvent(QEvent* event) {
    cursorInside_ = false;
    hoveringViewCube_ = false;
    update();
    QWidget::leaveEvent(event);
}

void CanvasWidget::drawGrid(QPainter& painter) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    const double w = static_cast<double>(width());
    const double h = static_cast<double>(height());
    if (w <= 0.0 || h <= 0.0 || pixelsPerUnit_ <= 0.0) {
        painter.restore();
        return;
    }

    // AutoCAD 2027 adaptive infinite 5x5 grid:
    // Each major grid cell is subdivided into 5x5 minor cells.
    // As you zoom out, 5 minor cells merge into 1 minor cell of the next level (factor of 5^k).
    // As you zoom in, each cell subdivides infinitely into 5x5 smaller cells.
    constexpr double kBaseMinorWorld = 10.0;
    constexpr double kMinMinorPx = 14.0;
    const double rawScale = kMinMinorPx / (kBaseMinorWorld * pixelsPerUnit_);
    const double exponent = std::ceil(std::log(rawScale) / std::log(5.0));
    const double minorStepWorld = kBaseMinorWorld * std::pow(5.0, exponent);

    const auto c00 = screenToWorld(QPointF{0.0, 0.0});
    const auto c10 = screenToWorld(QPointF{w, 0.0});
    const auto c01 = screenToWorld(QPointF{0.0, h});
    const auto c11 = screenToWorld(QPointF{w, h});

    const double worldLeft = std::min({c00.x, c10.x, c01.x, c11.x});
    const double worldRight = std::max({c00.x, c10.x, c01.x, c11.x});
    const double worldBottom = std::min({c00.y, c10.y, c01.y, c11.y});
    const double worldTop = std::max({c00.y, c10.y, c01.y, c11.y});

    const auto startIdxX = static_cast<std::int64_t>(std::floor(worldLeft / minorStepWorld));
    const auto endIdxX = static_cast<std::int64_t>(std::ceil(worldRight / minorStepWorld));
    const auto startIdxY = static_cast<std::int64_t>(std::floor(worldBottom / minorStepWorld));
    const auto endIdxY = static_cast<std::int64_t>(std::ceil(worldTop / minorStepWorld));

    const int q = ((viewRotationQuarterTurns_ % 4) + 4) % 4;
    const bool xLinesVertical = (q % 2 == 0);

    const QPen minorPen{QColor{0x27, 0x2e, 0x38}, 1.0};
    const QPen majorPen{QColor{0x32, 0x3b, 0x47}, 1.0};

    auto drawConstantXLine = [&](double wx) {
        const QPointF pt = worldToScreen({wx, 0.0});
        if (xLinesVertical) {
            const double sx = std::round(pt.x());
            painter.drawLine(QPointF{sx, 0.0}, QPointF{sx, h});
        } else {
            const double sy = std::round(pt.y());
            painter.drawLine(QPointF{0.0, sy}, QPointF{w, sy});
        }
    };

    auto drawConstantYLine = [&](double wy) {
        const QPointF pt = worldToScreen({0.0, wy});
        if (xLinesVertical) {
            const double sy = std::round(pt.y());
            painter.drawLine(QPointF{0.0, sy}, QPointF{w, sy});
        } else {
            const double sx = std::round(pt.x());
            painter.drawLine(QPointF{sx, 0.0}, QPointF{sx, h});
        }
    };

    // 1. Draw Minor Grid Lines (non-multiples of 5)
    painter.setPen(minorPen);
    for (std::int64_t ix = startIdxX; ix <= endIdxX; ++ix) {
        if (ix % 5 == 0) {
            continue;
        }
        drawConstantXLine(static_cast<double>(ix) * minorStepWorld);
    }
    for (std::int64_t iy = startIdxY; iy <= endIdxY; ++iy) {
        if (iy % 5 == 0) {
            continue;
        }
        drawConstantYLine(static_cast<double>(iy) * minorStepWorld);
    }

    // 2. Draw Major Grid Lines (every 5th line, anchored at World 0,0)
    painter.setPen(majorPen);
    for (std::int64_t ix = startIdxX; ix <= endIdxX; ++ix) {
        if (ix % 5 != 0) {
            continue;
        }
        drawConstantXLine(static_cast<double>(ix) * minorStepWorld);
    }
    for (std::int64_t iy = startIdxY; iy <= endIdxY; ++iy) {
        if (iy % 5 != 0) {
            continue;
        }
        drawConstantYLine(static_cast<double>(iy) * minorStepWorld);
    }

    // 3. Draw World Origin (0,0) Colored Positive X (Red) and Y (Green) Axes (rotated by q * 90 deg)
    const QPointF originScreen = worldToScreen({0.0, 0.0});
    const double ox = std::round(originScreen.x());
    const double oy = std::round(originScreen.y());

    auto drawPositiveAxisRay = [&](int dirMode, const QColor& color) {
        // dirMode: 0 = right, 1 = down, 2 = left, 3 = up
        painter.setPen(QPen{color, 1.0});
        if (dirMode == 0 && oy >= 0.0 && oy <= h && ox < w) {
            painter.drawLine(QPointF{std::max(0.0, ox), oy}, QPointF{w, oy});
        } else if (dirMode == 1 && ox >= 0.0 && ox <= w && oy < h) {
            painter.drawLine(QPointF{ox, std::max(0.0, oy)}, QPointF{ox, h});
        } else if (dirMode == 2 && oy >= 0.0 && oy <= h && ox > 0.0) {
            painter.drawLine(QPointF{0.0, oy}, QPointF{std::min(w, ox), oy});
        } else if (dirMode == 3 && ox >= 0.0 && ox <= w && oy > 0.0) {
            painter.drawLine(QPointF{ox, 0.0}, QPointF{ox, std::min(h, oy)});
        }
    };

    // For q=0: +X is right (0), +Y is up (3)
    // For q=1 (90 CW): +X is down (1), +Y is right (0)
    // For q=2 (180): +X is left (2), +Y is down (1)
    // For q=3 (90 CCW): +X is up (3), +Y is left (2)
    drawPositiveAxisRay(q, QColor{0x6e, 0x2c, 0x2f});
    drawPositiveAxisRay((q + 3) % 4, QColor{0x2b, 0x66, 0x35});

    painter.restore();
}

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

    const int q = ((viewRotationQuarterTurns_ % 4) + 4) % 4;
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
    const int q = ((viewRotationQuarterTurns_ % 4) + 4) % 4;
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

    const double cx = currentMousePos_.x();
    const double cy = currentMousePos_.y();
    const double armLen = 48.0;
    const double pickboxHalf = 3.0;

    const QColor crosshairColor = paperSpaceMode_
        ? QColor{0x1e, 0x22, 0x28}
        : QColor{0xe6, 0xeb, 0xf2};
    painter.setPen(QPen{crosshairColor, 1.0});

    // Horizontal and vertical crosshair lines
    painter.drawLine(QPointF{cx - armLen, cy}, QPointF{cx + armLen, cy});
    painter.drawLine(QPointF{cx, cy - armLen}, QPointF{cx, cy + armLen});

    // Central pickbox square
    painter.drawRect(QRectF{
        cx - pickboxHalf,
        cy - pickboxHalf,
        pickboxHalf * 2.0,
        pickboxHalf * 2.0
    });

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
