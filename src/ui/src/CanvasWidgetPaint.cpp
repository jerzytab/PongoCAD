// CanvasWidget painting: grid, entities, selection, tool previews, snap markers.

#include <microcad/core/geometry/Dashes.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Associations.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/CanvasWidget.hpp>

#include "MeasurePainter.hpp"
#include "Translated.hpp"
#include <microcad/ui/Theme.hpp>

#include <QContextMenuEvent>
#include <QCursor>
#include <QFont>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QTransform>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QResizeEvent>
#include <QStringList>
#include <QWheelEvent>
#include <QLineF>
#include <QList>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace microcad::ui {

void CanvasWidget::paintEvent(QPaintEvent* /*event*/) {
    // Every selection change ends in update(), so this one check reports them all.
    if (selection_.revision() != reportedSelectionRevision_) {
        reportedSelectionRevision_ = selection_.revision();
        emit selectionChanged();
    }
    QPainter painter{this};


    drawSceneLayer(painter);
    drawActiveView(painter);
    drawBlockParameters(painter);
    drawHoverHighlight(painter);
    drawSelectionGrips(painter);
    drawSelectionWindow(painter);
    drawDraft(painter);
    drawActiveToolPreview(painter);
    drawPointRequest(painter);
    drawPolarTrackingGuide(painter);
    drawObjectTracking(painter);
    drawOsnapMarker(painter);

    if (isPaperSpace()) {
        if (prefs_.axes) {
            drawPaperSpaceUcsIcon(painter);
        }
    } else {
        drawViewportHeader(painter);
        if (prefs_.axes) {
            drawUcsIcon(painter);
        }
        if (prefs_.viewCube) {
            drawViewCube(painter);
        }
    }

    if (textEditor_ == nullptr && (cursorInside_ || dynamicInputActive_) && !isPanning_ && !hoveringViewCube_) {
        drawCrosshair(painter);
    }
    if (dynamicInputActive_ && !isPanning_) {
        drawDynamicInput(painter);
    }
}

void CanvasWidget::drawGrid(QPainter& painter) const {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    const double w = static_cast<double>(width());
    const double h = static_cast<double>(height());
    if (w <= 0.0 || h <= 0.0 || viewport_.pixelsPerUnit() <= 0.0) {
        painter.restore();
        return;
    }

    // AutoCAD 2027 adaptive infinite 5x5 grid:
    // Each major grid cell is subdivided into 5x5 minor cells.
    // As you zoom out, 5 minor cells merge into 1 minor cell of the next level (factor of 5^k).
    // As you zoom in, each cell subdivides infinitely into 5x5 smaller cells.
    const double minorStepWorld = viewport_.gridMinorStep();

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

    const int q = viewport_.quarterTurns();
    const bool xLinesVertical = (q % 2 == 0);

    const auto look = colors();
    const QPen minorPen{look.gridMinor, 1.0};
    const QPen majorPen{look.gridMajor, 1.0};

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

EntityPainter CanvasWidget::entityPainter() const {
    DrawStyle style;
    style.lineweights = prefs_.lineweights;
    style.lockedFade = prefs_.lockedFaded ? 0.5 : 0.0; // as in AutoCAD
    style.background = colors().background;
    if (isPaperSpace()) {
        style.onPaper = true;
        style.pixelsPerMm = viewport_.pixelsPerUnit();
        const auto* layout = document_->findLayout(space_);
        style.monochrome = layout != nullptr && layout->monochrome;
    }
    EntityPainter painter{*document_, viewport_, glyphs_, style};
    if (walkedLayers_) {
        painter.showOnly(*walkedLayers_);
    }
    return painter;
}

QPixmap CanvasWidget::blockPreview(const core::model::BlockPtr& block, const QSize& size, qreal devicePixelRatio) {
    core::model::Entity whole;
    whole.geometry = core::model::Insert{block, {}, 1.0, 1.0, {}};
    return symbolPreview(*document_, whole, size, devicePixelRatio);
}

QPixmap CanvasWidget::symbolPreview(
    const core::model::Document& drawing, const core::model::Entity& insert, const QSize& size, qreal devicePixelRatio
) {
    QPixmap pixmap{(QSizeF{size} * devicePixelRatio).toSize()};
    pixmap.setDevicePixelRatio(devicePixelRatio);
    pixmap.fill(CadPalette::kCanvasBg);
    if (const auto* its = std::get_if<core::model::Insert>(&insert.geometry); its == nullptr || !its->block) {
        return pixmap;
    }
    const auto shown = viewport_;
    viewport_.setScreenSize(QSizeF{size});
    auto box = insert.boundingBox();
    if (box.width() + box.height() <= core::geometry::kDefaultEps) {
        box = box.inflated(50.0); // a point or a construction line
    }
    viewport_.fitBox(box, 6.0);
    QPainter painter{&pixmap};
    painter.setRenderHint(QPainter::Antialiasing, true);
    EntityPainter{drawing, viewport_, glyphs_}.draw(painter, insert);
    viewport_ = shown;
    return pixmap;
}

void CanvasWidget::drawEntities(QPainter& painter) const {
    if (!document_) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    // AutoCAD 2027 selection glow + dashed blue highlight
    const QPen glowPen{QColor{0x35, 0x74, 0xf0, 95}, 3.6};
    QPen selPen{QColor{0x54, 0x8a, 0xf7}, 1.5, Qt::DashLine};
    selPen.setDashPattern({5.0, 3.0});

    const auto objects = entityPainter();
    for (const auto* stored : objects.inDrawOrder(space_)) {
        // The sheet view being moved is drawn as it is now, not as stored.
        const auto* entity = activeView_ && activeView_->id == stored->id ? &*activeView_ : stored;
        if (editedText_ == stored->id) {
            continue; // the editor shows it
        }
        const auto* view = std::get_if<core::model::SheetView>(&entity->geometry);
        if (view != nullptr) {
            objects.drawModelIn(painter, *view);
        }
        if (!objects.isLayerShown(*entity)) {
            continue;
        }
        if (selection_.contains(entity->id)) {
            objects.drawPictures(painter, *entity);
            objects.drawShape(painter, entity->geometry, glowPen);
            // A dashed object keeps its own pattern, only in the selection colour.
            const bool dashed = !document_->resolveEntityLinetype(*entity).pattern.dashes.empty();
            objects.draw(painter, *entity, dashed ? QPen{selPen.color(), selPen.widthF()} : selPen);
        } else if (view != nullptr) {
            const auto rgb = document_->resolveEntityColor(*entity);
            const bool light = std::min({rgb.r, rgb.g, rgb.b}) >= 200;
            objects.drawShape(painter, entity->geometry, QPen{light ? QColor{Qt::black} : QColor{rgb.r, rgb.g, rgb.b}, 1.0});
        } else {
            objects.draw(painter, *entity);
        }
    }

    painter.restore();
}

void CanvasWidget::drawHoverHighlight(QPainter& painter) const {
    if (!document_ || !hoveredEntityId_ || selection_.contains(*hoveredEntityId_)) {
        return;
    }
    const auto* entity = document_->findEntity(*hoveredEntityId_);
    if (!entity || !entityPainter().isLayerShown(*entity)) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QPen hoverGlow{QColor{0x54, 0x8a, 0xf7, 80}, 3.2};
    entityPainter().drawShape(painter, entity->geometry, hoverGlow);
    if (!EntityPainter::hasPictures(entity->geometry)) { // it would cover what lies on it
        entityPainter().draw(painter, *entity);
    }
    painter.restore();
}

void CanvasWidget::drawSceneLayer(QPainter& painter) {
    const qreal dpr = devicePixelRatioF();
    const SceneCacheKey key{
        reinterpret_cast<std::uintptr_t>(document_),
        document_ ? document_->revision() : 0,
        selection_.revision(),
        viewport_.revision(),
        size(),
        qRound(dpr * 100.0),
        prefs_.grid,
        gripsShown(),
        prefs_.lineweights,
        prefs_.lockedFaded,
        space_.value,
        activeViewRevision_,
        walkRevision_,
        editedText_ ? editedText_->value : 0,
        document_ ? document_->shownLook() : 0,
        document_ && document_->othersShown()
    };
    if (!sceneCacheKey_ || *sceneCacheKey_ != key) {
        const QSize pixelSize = (QSizeF{size()} * dpr).toSize();
        if (sceneCache_.size() != pixelSize) {
            sceneCache_ = QPixmap{pixelSize};
        }
        sceneCache_.setDevicePixelRatio(dpr);
        QPainter cachePainter{&sceneCache_};
        cachePainter.fillRect(rect(), colors().background);
        if (isPaperSpace()) {
            drawSheet(cachePainter);
        } else if (prefs_.grid) {
            drawGrid(cachePainter);
        }
        drawEntities(cachePainter);
        drawGrips(cachePainter);
        sceneCacheKey_ = key;
    }
    painter.drawPixmap(0, 0, sceneCache_);
}

bool CanvasWidget::gripsShown() const noexcept {
    return document_ != nullptr && !selection_.empty() && !(tool_ && !awaitingToolSelection_);
}

std::vector<CanvasWidget::GripHandle> CanvasWidget::gripsOf(const core::model::Entity& entity) {
    std::vector<GripHandle> out;
    for (const auto& position : entity.gripPoints()) {
        out.push_back({entity.id, out.size(), position});
    }
    if (const auto* insert = std::get_if<core::model::Insert>(&entity.geometry)) { // after its position
        const auto own = core::model::blockGrips(*insert);
        for (std::size_t i = 0; i < own.size() && i + 1 < out.size(); ++i) {
            out[i + 1].block = own[i];
        }
    }
    return out;
}

void CanvasWidget::drawBlockParameters(QPainter& painter) const {
    using Kind = core::model::BlockParameterKind;
    const auto* behavior = document_ != nullptr ? document_->blockBehavior() : nullptr;
    if (behavior == nullptr || behavior->empty() || isPaperSpace()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QColor colour{0x4e, 0xc9, 0xb0};
    const QPointF beside{8.0, 8.0};
    // What is off in the look shown is seen just like the objects of others.
    const auto isSeen = [&](std::uint32_t offIn) {
        const bool off = (offIn & document_->shownLook()) != 0;
        constexpr double kFaded = 0.35;
        painter.setOpacity(off ? kFaded : 1.0);
        return !off || document_->othersShown();
    };
    drawBlockConstraints(painter, *behavior);
    for (std::size_t i = 0; i < behavior->parameters.size(); ++i) {
        const auto& parameter = behavior->parameters[i];
        if (!isSeen(parameter.offIn)) {
            continue;
        }
        if (behavior->partnerOf(i)) { // the grip of both
            const QPointF grip = worldToScreen(behavior->gripOf(i));
            painter.setPen(QPen{colour, 1.0, Qt::DotLine});
            painter.drawLine(worldToScreen(parameter.start), grip);
            painter.setBrush(colour);
            painter.drawRect(QRectF{grip - QPointF{4.0, 4.0}, grip + QPointF{4.0, 4.0}});
        }
        painter.setPen(QPen{QColor{0xf0, 0x9a, 0x3e, 170}, 1.0, Qt::DashLine});
        painter.setBrush(Qt::NoBrush);
        for (const auto& action : parameter.actions) {
            if (!action.takesEverything() && isSeen(parameter.offIn | action.offIn)) {
                painter.drawRect(QRectF{worldToScreen(action.frame.min), worldToScreen(action.frame.max)}.normalized());
            }
        }
        (void)isSeen(parameter.offIn);
        if (parameter.measure) {
            drawBlockMeasure(painter, parameter);
            continue;
        }
        const auto name = QString::fromStdString(parameter.name);
        const QPointF from = worldToScreen(parameter.start);
        const QPointF to = worldToScreen(parameter.end);
        painter.setPen(QPen{colour, 1.5});
        if (parameter.kind == Kind::Place) {
            painter.drawLine(from - QPointF{7.0, 0.0}, from + QPointF{7.0, 0.0});
            painter.drawLine(from - QPointF{0.0, 7.0}, from + QPointF{0.0, 7.0});
            drawDimensionBadge(painter, from + beside, name, false);
            continue;
        }
        if (parameter.kind == Kind::Turn) {
            const double radius = QLineF{from, to}.length();
            painter.setPen(QPen{colour, 1.0, Qt::DotLine});
            painter.drawEllipse(from, radius, radius);
            painter.setPen(QPen{colour, 1.5});
            painter.setBrush(colour);
            painter.drawLine(from, to);
            painter.drawEllipse(from, 2.5, 2.5);
            painter.drawEllipse(to, 4.0, 4.0);
            drawDimensionBadge(painter, to + beside, name, false);
            continue;
        }
        if (parameter.kind == Kind::Flip) {
            painter.setPen(QPen{colour, 1.5, Qt::DashDotLine});
        }
        painter.drawLine(from, to);
        const QLineF line{from, to};
        if (line.length() < 1.0) {
            continue;
        }
        if (parameter.kind == Kind::Flip) {
            drawDimensionBadge(painter, line.center() + beside, name, false);
            continue;
        }
        const QPointF along{line.dx() / line.length(), line.dy() / line.length()};
        const QPointF across{-along.y(), along.x()};
        const auto arrow = [&](const QPointF& tip, double side) {
            painter.setBrush(colour);
            painter.drawPolygon(QPolygonF{{tip, tip - along * (9.0 * side) + across * 4.0, tip - along * (9.0 * side) - across * 4.0}});
        };
        arrow(to, 1.0);
        if (parameter.bothWays) {
            arrow(from, -1.0);
        } else {
            painter.drawLine(from + across * 5.0, from - across * 5.0);
        }
        drawDimensionBadge(
            painter, line.center() + beside,
            QStringLiteral("%1 = %2").arg(name, QString::fromStdString(core::model::formatLength(document_->units(), parameter.drawn()))),
            false
        );
    }
    const auto drawList = [&](const core::geometry::Vec2& position, const std::string& name) {
        const QPointF at = worldToScreen(position);
        painter.setPen(QPen{colour, 1.5});
        painter.setBrush(colour);
        painter.drawPolygon(QPolygonF{{at + QPointF{-5.0, -3.0}, at + QPointF{5.0, -3.0}, at + QPointF{0.0, 5.0}}});
        drawDimensionBadge(painter, at + QPointF{8.0, -24.0}, QString::fromStdString(name), false);
    };
    for (const auto& choice : behavior->choices) {
        if (isSeen(choice.offIn)) {
            drawList(choice.position, choice.name);
        }
    }
    if (const auto& line = behavior->alignment; line && isSeen(line->offIn)) {
        const QPointF at = worldToScreen(line->point);
        const QLineF way{at, worldToScreen(line->point + line->direction)};
        const QPointF along{way.dx() / way.length(), way.dy() / way.length()};
        const QPointF across{-along.y(), along.x()};
        painter.setPen(QPen{colour, 1.5});
        painter.drawLine(at - along * 40.0, at + along * 40.0);
        for (double i = -36.0; i <= 36.0; i += 8.0) { // hatched like the edge of a wall
            painter.drawLine(at + along * i, at + along * (i - 5.0) + across * 6.0);
        }
        drawDimensionBadge(painter, at + QPointF{8.0, 14.0}, tl("Alignment"), false);
    }
    painter.setOpacity(1.0);
    if (!behavior->looks.empty()) {
        drawList(behavior->looks.position, behavior->looks.name);
    }
    painter.restore();
}

void CanvasWidget::drawGrip(QPainter& painter, const GripHandle& grip, bool hot) const {
    const auto& world = grip.worldPos;
    const double half = prefs_.grip / 2.0;
    const QPointF gs = worldToScreen(world);
    const QRectF gripRect{
        std::round(gs.x()) - half,
        std::round(gs.y()) - half,
        half * 2.0,
        half * 2.0
    };
    if (hot) {
        painter.setPen(QPen{QColor{0xff, 0xff, 0xff}, 1.0});
        painter.setBrush(QColor{0xff, 0x45, 0x38});
    } else {
        painter.setPen(QPen{QColor{0xdf, 0xe1, 0xe5}, 1.0});
        painter.setBrush(QColor{0x35, 0x74, 0xf0});
    }
    using Kind = core::model::BlockGrip::Kind;
    if (!grip.block || grip.block->kind == Kind::Place || grip.block->kind == Kind::Pair) {
        painter.drawRect(gripRect);
        return;
    }
    const auto& direction = grip.block->direction;
    const QPointF along{direction.x, -direction.y}; // the screen counts down
    const QPointF across{-along.y(), along.x()};
    const double reach = half * 1.6;
    painter.setRenderHint(QPainter::Antialiasing, true);
    switch (grip.block->kind) {
        case Kind::Turn: painter.drawEllipse(gs, reach * 0.8, reach * 0.8); break;
        case Kind::Flip: // to either side
            for (const double side : {1.0, -1.0}) {
                const QPointF tip = along * (reach * 1.5 * side);
                const QPointF foot = along * (reach * 0.25 * side);
                painter.drawPolygon(QPolygonF{{gs + tip, gs + foot + across * reach, gs + foot - across * reach}});
            }
            break;
        case Kind::Choice:
        case Kind::Look:
            painter.drawPolygon(QPolygonF{{gs + QPointF{-reach, -reach * 0.6}, gs + QPointF{reach, -reach * 0.6}, gs + QPointF{0.0, reach}}});
            break;
        case Kind::Align: { // a house, whose floor lies on the line
            const auto up = across * reach;
            painter.drawPolygon(
                QPolygonF{{gs - along * reach + up * 0.8, gs + along * reach + up * 0.8, gs + along * reach - up * 0.3, gs - up * 1.3,
                           gs - along * reach - up * 0.3}}
            );
            break;
        }
        case Kind::Length:
        case Kind::Place:
        case Kind::Pair:
            painter.drawPolygon(
                QPolygonF{{gs + along * reach, gs - along * reach * 0.7 + across * reach, gs - along * reach * 0.7 - across * reach}}
            );
            break;
    }
    painter.setRenderHint(QPainter::Antialiasing, false);
}

void CanvasWidget::drawGrips(QPainter& painter) const {
    if (!gripsShown()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    const auto visible = viewport_.visibleWorldBounds().inflated(viewport_.pixelsToWorld(5.0));
    for (const auto id : selection_.ids()) {
        const auto* entity = document_->findEntity(id);
        if (!entity || !core::model::searchBounds(entity->geometry).intersects(visible)) {
            continue;
        }
        for (const auto& grip : gripsOf(*entity)) {
            drawGrip(painter, grip, false);
        }
    }
    painter.restore();
}

void CanvasWidget::drawSelectionGrips(QPainter& painter) const {
    if (!gripsShown()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    // If currently dragging a grip, draw live preview of the modified entity
    if (activeGrip_.has_value()) {
        if (const auto* entity = document_->findEntity(activeGrip_->entityId)) {
            painter.setRenderHint(QPainter::Antialiasing, true);
            const auto targetWorld = effectiveTargetWorldPoint();
            const auto moved = [&](const core::model::Entity& e) {
                return withActiveGripAt(e, targetWorld);
            };
            const auto followers = core::model::followersOf(*document_, std::array{entity->id}, moved);
            const QPen previewPen{QColor{0xff, 0xb4, 0x54}, 1.5};
            if (std::ranges::find(followers, entity->id, &core::model::Entity::id) == followers.end()) {
                entityPainter().drawShape(painter, moved(*entity), previewPen);
            }
            for (const auto& follower : followers) {
                entityPainter().drawShape(painter, follower.geometry, previewPen);
            }

            QPen dashPen{QColor{0xf0, 0x9a, 0x3e, 210}, 1.0, Qt::DashLine};
            dashPen.setDashPattern({5.0, 4.0});
            painter.setPen(dashPen);
            const QPointF s1 = worldToScreen(activeGrip_->worldPos);
            const QPointF s2 = worldToScreen(targetWorld);
            painter.drawLine(s1, s2);

            QString size = tl("%1").arg(activeGrip_->worldPos.distanceTo(targetWorld), 0, 'f', 4);
            using Kind = core::model::BlockGrip::Kind;
            if (activeGrip_->block && activeGrip_->block->kind != Kind::Place && activeGrip_->block->kind != Kind::Align) { // the value it would have
                const auto changed = std::get<core::model::Insert>(moved(*entity));
                const auto shown = [&](std::size_t at) {
                    const auto& parameter = changed.block->traits.behavior.parameters.at(at);
                    const double value = core::model::parameterValue(*changed.block, at).x;
                    return QStringLiteral("%1 = %2").arg(
                        QString::fromStdString(parameter.name),
                        QString::fromStdString(
                            parameter.kind == core::model::BlockParameterKind::Turn ? core::model::formatSpan(document_->units(), value)
                                                                                    : core::model::formatLength(document_->units(), value)
                        )
                    );
                };
                const auto at = activeGrip_->block->at;
                size = shown(at);
                if (activeGrip_->block->kind == Kind::Pair) {
                    size += QStringLiteral(", ") + shown(at + 1);
                }
            }
            drawDimensionBadge(
                painter,
                (s1 + s2) * 0.5 + QPointF{10.0, -24.0},
                size,
                true
            );
            painter.setRenderHint(QPainter::Antialiasing, false);
        }
    }

    // The plain grips come from the scene cache; only the hot ones are
    // drawn per frame.
    if (hoveredGrip_) {
        drawGrip(painter, *hoveredGrip_, true);
    }
    if (activeGrip_) {
        drawGrip(painter, *activeGrip_, true);
    }

    painter.restore();
}

void CanvasWidget::drawSelectionWindow(QPainter& painter) const {
    if (!selectionBoxActive_) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    const QPointF p1 = selectionBoxStartScreen_;
    const QPointF p2 = currentMousePos_;
    const QRectF boxRect = QRectF{p1, p2}.normalized();
    const bool isWindowMode = (p2.x() >= p1.x());

    if (isWindowMode) {
        // AutoCAD Blue Window selection (left-to-right: solid border, translucent blue fill)
        painter.setPen(QPen{QColor{0x35, 0x74, 0xf0}, 1.0, Qt::SolidLine});
        painter.setBrush(QColor{0x35, 0x74, 0xf0, 58});
    } else {
        // AutoCAD Green Crossing selection (right-to-left: dashed border, translucent green fill)
        QPen dashPen{QColor{0x4c, 0xd9, 0x64}, 1.0, Qt::DashLine};
        dashPen.setDashPattern({4.0, 3.0});
        painter.setPen(dashPen);
        painter.setBrush(QColor{0x22, 0xaf, 0x4b, 58});
    }

    painter.drawRect(boxRect);
    painter.restore();
}

void CanvasWidget::drawDimensionBadge(
    QPainter& painter,
    const QPointF& screenPos,
    const QString& text,
    bool highlightBlue
) const {
    painter.save();
    QFont font{QStringLiteral("Consolas")};
    font.setPixelSize(11);
    font.setBold(true);
    painter.setFont(font);

    const QFontMetricsF fm{font};
    const double textW = fm.horizontalAdvance(text) + 12.0;
    const double boxH = 20.0;
    // Kept inside the canvas: near the right or bottom edge it flips to the
    // other side of the cursor.
    double left = screenPos.x();
    double top = screenPos.y();
    if (left + textW > width() - 4.0) {
        left = std::max(4.0, screenPos.x() - textW - 32.0);
    }
    if (top + boxH > height() - 4.0) {
        top = std::max(4.0, screenPos.y() - boxH - 36.0);
    }
    const QRectF boxRect{left, top, textW, boxH};

    painter.setPen(QPen{highlightBlue ? QColor{0x35, 0x74, 0xf0} : QColor{0x6f, 0x73, 0x7a}, 1.2});
    painter.setBrush(highlightBlue ? QColor{0x2e, 0x43, 0x6e, 230} : QColor{0x2b, 0x2d, 0x30, 230});
    painter.drawRoundedRect(boxRect, 2.0, 2.0);

    painter.setPen(QColor{0xff, 0xff, 0xff});
    painter.drawText(boxRect, Qt::AlignCenter, text);
    painter.restore();
}

void CanvasWidget::drawFieldBadge(QPainter& painter, const QPointF& screenPos, const QString& text, bool active, bool selected) const {
    painter.save();
    QFont font{QStringLiteral("Consolas")};
    font.setPixelSize(11);
    font.setBold(true);
    painter.setFont(font);
    const double textW = QFontMetricsF{font}.horizontalAdvance(text);
    constexpr double kLock = 14.0;
    const double boxW = std::max(active ? 64.0 : 0.0, textW + 14.0 + (active ? 0.0 : kLock));
    const QRectF box{
        std::clamp(screenPos.x(), 4.0, std::max(4.0, width() - boxW - 4.0)),
        std::clamp(screenPos.y(), 4.0, std::max(4.0, height() - 24.0)), boxW, 20.0
    };
    painter.setPen(QPen{QColor{0x35, 0x74, 0xf0}, 1.4});
    painter.setBrush(active ? QColor{Qt::white} : QColor{0x2b, 0x2d, 0x30, 230});
    painter.drawRoundedRect(box, 2.0, 2.0);

    const double left = box.left() + 6.0;
    painter.setPen(active ? QColor{0x1e, 0x1f, 0x22} : QColor{Qt::white});
    if (active) {
        if (selected) { // the next letter replaces it
            painter.fillRect(QRectF{left - 1.0, box.top() + 3.0, textW + 2.0, box.height() - 6.0}, QColor{0xb5, 0xcf, 0xff});
        }
        painter.drawText(QRectF{left, box.top(), textW + 2.0, box.height()}, Qt::AlignLeft | Qt::AlignVCenter, text);
        painter.setPen(QPen{QColor{0x35, 0x74, 0xf0}, 1.4});
        painter.drawLine(QPointF{left + textW + 1.5, box.top() + 4.0}, QPointF{left + textW + 1.5, box.bottom() - 4.0});
    } else {
        painter.drawText(QRectF{left, box.top(), textW + 2.0, box.height()}, Qt::AlignLeft | Qt::AlignVCenter, text);
        const QPointF lock{box.right() - kLock, box.top() + 9.0};
        painter.setPen(QPen{QColor{0xce, 0xd0, 0xd6}, 1.3});
        painter.setBrush(Qt::NoBrush);
        painter.drawArc(QRectF{lock.x() + 1.5, lock.y() - 4.0, 5.0, 7.0}, 0, 180 * 16);
        painter.fillRect(QRectF{lock.x(), lock.y(), 8.0, 6.0}, QColor{0xce, 0xd0, 0xd6});
    }
    painter.restore();
}

void CanvasWidget::drawDraft(QPainter& painter) const {
    if (!draftLook_ || document_ == nullptr) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const QPen goneGlow{QColor{0xdb, 0x5c, 0x5c, 150}, 4.0};
    const QPen newGlow{QColor{0x35, 0x74, 0xf0, 120}, 5.0};
    const auto now = entityPainter();
    for (const auto id : draftLook_->gone) {
        if (const auto* entity = document_->findEntity(id); entity != nullptr && entity->space == space_ && now.isLayerShown(*entity)) {
            now.drawShape(painter, entity->geometry, goneGlow);
        }
    }
    DrawStyle style;
    style.lineweights = prefs_.lineweights;
    style.background = colors().background;
    style.onPaper = isPaperSpace();
    const EntityPainter then{*draftLook_->drawing, viewport_, glyphs_, style};
    for (const auto id : draftLook_->changed) {
        if (const auto* entity = draftLook_->drawing->findEntity(id); entity != nullptr && entity->space == space_ && then.isLayerShown(*entity)) {
            then.drawShape(painter, entity->geometry, newGlow);
            then.draw(painter, *entity);
        }
    }
    painter.restore();
}

void CanvasWidget::drawActiveToolPreview(QPainter& painter) const {
    if (!tool_ || awaitingToolSelection_ || !document_ || request_) {
        return;
    }
    tool_->setPickReach(viewport_.pixelsToWorld(pickReach()));
    const auto preview = tool_->preview(*document_, selection_.ids(), effectiveTargetWorldPoint());
    if (preview.shapes.empty() && preview.labels.empty() && preview.measures.empty()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const auto shapes = entityPainter();
    const QPen rubberPen{isOnLight() ? QColor{0x1e, 0x1f, 0x22} : QColor{0xe6, 0xeb, 0xf2}, 1.35};
    const QPen ghostPen{QColor{0x54, 0x8a, 0xf7, 215}, 1.4};
    QPen guidePen{QColor{0xf0, 0x9a, 0x3e, 210}, 1.0, Qt::DashLine};
    guidePen.setDashPattern({5.0, 4.0});

    for (const auto& shape : preview.shapes) {
        const QPen* pen = &rubberPen;
        if (shape.style == tools::PreviewStyle::Ghost) {
            pen = &ghostPen;
        } else if (shape.style == tools::PreviewStyle::Guide) {
            pen = &guidePen;
        }
        shapes.drawShape(painter, shape.geometry, *pen);
    }
    drawMeasures(
        painter, preview.measures, [this](const core::geometry::Vec2& p) { return worldToScreen(p); },
        QRectF{rect()}.adjusted(4.0, 4.0, -4.0, -4.0),
        isPaperSpace() ? QColor{Qt::white} : colors().background
    );
    for (const auto& label : preview.labels) {
        const QPointF at = worldToScreen(label.anchor) + QPointF{label.offsetX, label.offsetY};
        const bool second = label.field == tools::PreviewField::Angle || label.field == tools::PreviewField::Height;
        const std::size_t index = second ? 1 : 0;
        const bool isField = label.field != tools::PreviewField::None && fields_.kinds[index] == label.field;
        const bool active = isField && fields_.active == index;
        if (active || (isField && !fields_.texts[index].isEmpty())) {
            const bool empty = fields_.texts[index].isEmpty();
            drawFieldBadge(
                painter, at, empty ? QString::fromStdString(label.text) : fields_.texts[index], active, empty || fields_.fresh
            );
        } else {
            drawDimensionBadge(painter, at, QString::fromStdString(label.text), !isField && label.highlight);
        }
    }

    painter.restore();
}

namespace {

QString shownDirection(const core::model::Document& document, double degrees) {
    const double radians = core::geometry::Angle::fromDegrees(degrees).radians();
    return QString::fromStdString(core::model::formatDirection(document.units(), radians));
}

} // namespace

void CanvasWidget::drawPolarTrackingGuide(QPainter& painter) const {
    if (!polarGuideActive_ || !isPointAcquisitionActive()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QPointF baseScreen = worldToScreen(polarGuideBaseWorld_);
    const auto farWorld = polarGuideBaseWorld_ + core::geometry::Vec2::fromPolar(
        50000.0 / std::max(viewport_.pixelsPerUnit(), 1e-6),
        core::geometry::Angle::fromDegrees(polarGuideAngleDeg_)
    );
    const QPointF farScreen = worldToScreen(farWorld);

    QPen polarPen{QColor{0x44, 0xd8, 0x5c, 210}, 1.15, Qt::DashLine};
    polarPen.setDashPattern({6.0, 4.0});
    painter.setPen(polarPen);
    painter.drawLine(baseScreen, farScreen);

    const auto targetWorld = effectiveTargetWorldPoint();
    const double dist = polarGuideBaseWorld_.distanceTo(targetWorld);
    drawDimensionBadge(
        painter,
        currentMousePos_ + QPointF{16.0, 18.0},
        tl("Polar: %1 < %2")
            .arg(QString::fromStdString(core::model::formatLength(document_->units(), dist)))
            .arg(shownDirection(*document_, polarGuideAngleDeg_)),
        false
    );

    painter.restore();
}

void CanvasWidget::drawOsnapMarker(QPainter& painter) const {
    if (!isPointAcquisitionActive() ||
        !currentSnap_.isValid() ||
        currentSnap_.type == core::snap::SnapType::Grid) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QPointF sp = worldToScreen(currentSnap_.point);
    const double x = sp.x();
    const double y = sp.y();
    const double r = prefs_.snapMarker / 2.0;

    const QColor markerGreen{0x38, 0xe5, 0x4d};
    painter.setPen(QPen{markerGreen, 1.9});
    painter.setBrush(Qt::NoBrush);

    switch (currentSnap_.type) {
        case core::snap::SnapType::None:
        case core::snap::SnapType::Grid:
            break;

        case core::snap::SnapType::Endpoint: {
            painter.drawRect(QRectF{x - r, y - r, r * 2.0, r * 2.0});
            break;
        }

        case core::snap::SnapType::Midpoint: {
            QPolygonF tri;
            tri << QPointF{x, y - r - 1.0}
                << QPointF{x - r - 0.5, y + r}
                << QPointF{x + r + 0.5, y + r};
            painter.drawPolygon(tri);
            break;
        }

        case core::snap::SnapType::Center: {
            painter.drawEllipse(QPointF{x, y}, r, r);
            break;
        }

        case core::snap::SnapType::GeomCenter: {
            painter.drawEllipse(QPointF{x, y}, r, r);
            painter.drawLine(QPointF{x - 3.0, y}, QPointF{x + 3.0, y});
            painter.drawLine(QPointF{x, y - 3.0}, QPointF{x, y + 3.0});
            break;
        }

        case core::snap::SnapType::Node: {
            painter.drawEllipse(QPointF{x, y}, r, r);
            painter.drawLine(QPointF{x - r, y - r}, QPointF{x + r, y + r});
            painter.drawLine(QPointF{x - r, y + r}, QPointF{x + r, y - r});
            break;
        }

        case core::snap::SnapType::Insertion: {
            painter.drawRect(QRectF{x - r, y - r, r * 1.3, r * 1.3});
            painter.drawRect(QRectF{x - 0.3 * r, y - 0.3 * r, r * 1.3, r * 1.3});
            break;
        }

        case core::snap::SnapType::Quadrant: {
            QPolygonF diamond;
            diamond << QPointF{x, y - r - 1.0}
                    << QPointF{x + r + 1.0, y}
                    << QPointF{x, y + r + 1.0}
                    << QPointF{x - r - 1.0, y};
            painter.drawPolygon(diamond);
            break;
        }

        case core::snap::SnapType::Intersection: {
            painter.drawLine(QPointF{x - r, y - r}, QPointF{x + r, y + r});
            painter.drawLine(QPointF{x - r, y + r}, QPointF{x + r, y - r});
            break;
        }

        case core::snap::SnapType::Perpendicular: {
            painter.drawLine(QPointF{x - r, y - r}, QPointF{x - r, y + r});
            painter.drawLine(QPointF{x - r, y + r}, QPointF{x + r, y + r});
            painter.drawLine(QPointF{x - r, y}, QPointF{x, y});
            painter.drawLine(QPointF{x, y}, QPointF{x, y + r});
            break;
        }

        case core::snap::SnapType::Tangent: {
            painter.drawEllipse(QPointF{x, y + 1.0}, r - 1.0, r - 1.0);
            painter.drawLine(QPointF{x - r - 1.0, y - r}, QPointF{x + r + 1.0, y - r});
            break;
        }

        case core::snap::SnapType::Nearest: {
            QPolygonF hourglass;
            hourglass << QPointF{x - r, y - r}
                      << QPointF{x + r, y - r}
                      << QPointF{x - r, y + r}
                      << QPointF{x + r, y + r};
            painter.drawPolygon(hourglass);
            break;
        }
    }

    // Draw AutoCAD OSNAP tooltip badge next to the green marker
    const QString label = tl(core::snap::snapTypePolishName(currentSnap_.type));
    if (!label.isEmpty()) {
        QFont font{QStringLiteral("Segoe UI")};
        font.setPixelSize(11);
        painter.setFont(font);
        const QFontMetricsF fm{font};
        const double badgeW = fm.horizontalAdvance(label) + 12.0;
        const double badgeH = 19.0;
        const QRectF badgeRect{x + 11.0, y + 10.0, badgeW, badgeH};

        painter.setPen(QPen{markerGreen, 1.0});
        painter.setBrush(QColor{0x2b, 0x2d, 0x30, 235});
        painter.drawRect(badgeRect);

        painter.setPen(QColor{0xee, 0xf2, 0xf7});
        painter.drawText(badgeRect, Qt::AlignCenter, label);
    }

    painter.restore();
}

} // namespace microcad::ui

namespace microcad::ui {

void CanvasWidget::drawObjectTracking(QPainter& painter) const {
    if (!isPointAcquisitionActive() || (trackingPoints_.empty() && heldCurves_.empty())) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    // Acquired points: small green crosses, as in AutoCAD.
    const QColor green{0x44, 0xd8, 0x5c, 230};
    painter.setPen(QPen{green, 1.4});
    for (const auto& tracked : trackingPoints_.points()) {
        const QPointF p = worldToScreen(tracked.point);
        painter.drawLine(p + QPointF{-4.0, 0.0}, p + QPointF{4.0, 0.0});
        painter.drawLine(p + QPointF{0.0, -4.0}, p + QPointF{0.0, 4.0});
    }

    // Lines and arcs held: two short strokes, the sign of a parallel.
    for (const auto& curve : heldCurves_) {
        const QPointF p = worldToScreen(curve.at);
        painter.drawLine(p + QPointF{-5.0, 4.0}, p + QPointF{1.0, -4.0});
        painter.drawLine(p + QPointF{-1.0, 4.0}, p + QPointF{5.0, -4.0});
    }

    if (trackingHit_) {
        QPen rayPen{green, 1.15, Qt::DotLine};
        painter.setPen(rayPen);
        const double overshoot = viewport_.pixelsToWorld(40.0);
        for (const auto& ray : trackingHit_->rays) {
            const double reach = (trackingHit_->point - ray.origin).dot(ray.direction) + overshoot;
            painter.drawLine(worldToScreen(ray.origin), worldToScreen(ray.origin + ray.direction * reach));
        }
        const QPointF hit = worldToScreen(trackingHit_->point);
        painter.setPen(QPen{green, 1.6});
        painter.drawLine(hit + QPointF{-5.0, -5.0}, hit + QPointF{5.0, 5.0});
        painter.drawLine(hit + QPointF{-5.0, 5.0}, hit + QPointF{5.0, -5.0});

        QString label;
        switch (trackingHit_->kind) {
            case core::snap::TrackingKind::Crossing:
                label = tl("Tracking intersection");
                break;
            case core::snap::TrackingKind::Extension:
                label = tl("Extension: %1 < %2")
                            .arg(QString::fromStdString(core::model::formatLength(document_->units(), trackingHit_->distance)))
                            .arg(shownDirection(*document_, trackingHit_->angleDegrees));
                break;
            case core::snap::TrackingKind::Parallel:
                label = tl("Parallel: %1 < %2")
                            .arg(QString::fromStdString(core::model::formatLength(document_->units(), trackingHit_->distance)))
                            .arg(shownDirection(*document_, trackingHit_->angleDegrees));
                break;
            case core::snap::TrackingKind::Apparent:
                label = tl("Apparent intersection");
                break;
            case core::snap::TrackingKind::Alignment:
                label = tl("Tracking: %1 < %2")
                            .arg(QString::fromStdString(core::model::formatLength(document_->units(), trackingHit_->distance)))
                            .arg(shownDirection(*document_, trackingHit_->angleDegrees));
                break;
        }
        drawDimensionBadge(painter, currentMousePos_ + QPointF{16.0, 18.0}, label, false);
    }
    painter.restore();
}

} // namespace microcad::ui
