// CanvasWidget painting: grid, entities, selection, tool previews, snap markers.

#include <pongocad/core/geometry/Dashes.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include "MeasurePainter.hpp"
#include "NoteLook.hpp"
#include "OsnapModes.hpp"
#include "Translated.hpp"
#include <pongocad/ui/Theme.hpp>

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
#include <QTimer>
#include <QWheelEvent>
#include <QLineF>
#include <QList>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <numbers>
#include <optional>
#include <ranges>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::ui {

void CanvasWidget::paintEvent(QPaintEvent* /*event*/) {
    // Every selection change ends in update(), so this one check reports them all.
    if (selection_.revision() != reportedSelectionRevision_) {
        reportedSelectionRevision_ = selection_.revision();
        emit selectionChanged();
    }
    QPainter painter{this};


    drawSceneLayer(painter);
    if (document_ != nullptr && !isPaperSpace()) {
        entityPainter().drawMapCredits(painter, paintedRect());
    }
    drawCompared(painter);
    drawActiveView(painter);
    drawConstraints(painter);
    drawBlockParameters(painter);
    drawHoverHighlight(painter);
    drawSelectionGrips(painter);
    drawSelectionWindow(painter);
    drawDraft(painter);
    drawMarked(painter);
    drawNotes(painter);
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
        if (prefs_.axes) {
            drawUcsIcon(painter);
        }
        if (prefs_.viewCube) {
            drawViewCube(painter);
        }
    }

    if (textEditor_ == nullptr && (cursorInside_ || dynamicInputActive_) && !isPanning_ && !panHand_ && !hoveringViewCube_) {
        drawCrosshair(painter);
    }
    if (dynamicInputActive_ && !isPanning_) {
        drawDynamicInput(painter);
    }
    if (gesture_.isShown()) {
        gesture_.paint(painter, paintedRect().adjusted(6, 6, -6, -6), shownTitles_);
    }
    emit repainted();
}

namespace {

constexpr std::size_t kMostWithGlow = 2'000; ///< selected objects
constexpr double kThickestHalf = 1.1;         ///< of a line on a sheet, millimetres

} // namespace

void CanvasWidget::drawGrid(QPainter& painter) const {
    const double w = paintedRect().width();
    const double h = paintedRect().height();
    if (w <= 0.0 || h <= 0.0 || viewport_.pixelsPerUnit() <= 0.0) {
        return;
    }
    const auto ucs = document_ != nullptr ? document_->ucs() : core::model::Ucs{};
    const auto toScreen = [&](double x, double y) { return worldToScreen(ucs.toWorld({x, y})); };

    // What is seen, in the UCS.
    core::geometry::BoundingBox seen;
    for (const auto& corner : {QPointF{0.0, 0.0}, QPointF{w, 0.0}, QPointF{0.0, h}, QPointF{w, h}}) {
        seen.expandToInclude(ucs.fromWorld(screenToWorld(corner)));
    }

    // Level lines are drawn sharp, on whole pixels.
    const auto direction = ucsDirectionOnScreen();
    const bool level = direction.first == 0.0 || direction.second == 0.0;
    const auto placed = [level](const QPointF& p) { return level ? QPointF{std::round(p.x()), std::round(p.y())} : p; };
    const auto lineAtX = [&](double x, double from, double to) { painter.drawLine(placed(toScreen(x, from)), placed(toScreen(x, to))); };
    const auto lineAtY = [&](double y, double from, double to) { painter.drawLine(placed(toScreen(from, y)), placed(toScreen(to, y))); };

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, !level);

    // As in AutoCAD: every fifth line is major, and five cells join into one of
    // the next level when zooming out.
    const double step = viewport_.gridMinorStep();
    const auto look = colors();
    for (const bool major : {false, true}) {
        painter.setPen(QPen{major ? look.gridMajor : look.gridMinor, 1.0});
        const auto each = [&](double from, double to, const auto& draw) {
            const auto last = static_cast<std::int64_t>(std::ceil(to / step));
            for (auto i = static_cast<std::int64_t>(std::floor(from / step)); i <= last; ++i) {
                if ((i % 5 == 0) == major) {
                    draw(static_cast<double>(i) * step);
                }
            }
        };
        each(seen.min.x, seen.max.x, [&](double x) { lineAtX(x, seen.min.y, seen.max.y); });
        each(seen.min.y, seen.max.y, [&](double y) { lineAtY(y, seen.min.x, seen.max.x); });
    }

    // The positive axes, from the origin.
    if (seen.min.y <= 0.0 && seen.max.y >= 0.0 && seen.max.x > 0.0) {
        painter.setPen(QPen{QColor{0x6e, 0x2c, 0x2f}, 1.0});
        lineAtY(0.0, std::max(0.0, seen.min.x), seen.max.x);
    }
    if (seen.min.x <= 0.0 && seen.max.x >= 0.0 && seen.max.y > 0.0) {
        painter.setPen(QPen{QColor{0x2b, 0x66, 0x35}, 1.0});
        lineAtX(0.0, std::max(0.0, seen.min.y), seen.max.y);
    }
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
    pixmap.fill(colors().background);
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

void CanvasWidget::drawEntities(QPainter& painter, const core::geometry::BoundingBox& part) const {
    if (!document_) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    // AutoCAD 2027 selection glow + dashed blue highlight
    const QPen glowPen{QColor{0x35, 0x74, 0xf0, 95}, 3.6};
    QPen selPen{QColor{0x54, 0x8a, 0xf7}, 1.5, Qt::DashLine};
    selPen.setDashPattern({5.0, 3.0});

    // Dashes and a glow of thousands of objects run together, and take many times longer to draw.
    const bool plain = selection_.size() > kMostWithGlow;

    auto objects = entityPainter();
    objects.showOnlyIn(part);
    if (space_.isModel()) {
        objects.drawMaps(painter);
    }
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
            if (plain) {
                objects.draw(painter, *entity, QPen{selPen.color(), 1.0});
                continue;
            }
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
    if (!stroke_.empty() || (tool_ && !awaitingToolSelection_ && !toolPreview().leaving.empty())) {
        return; // that shows what a click does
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
        paintedRect().size().toSize(),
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
        document_ && document_->othersShown(),
        document_ ? document_->hidingRevision() : 0,
        sceneLook_
    };
    if (scene_.key != key && !shiftScene(key) && !patchScene(key)) {
        if (drawZoomedPicture(painter, key)) {
            return;
        }
        const auto start = std::chrono::steady_clock::now();
        const QSize pixelSize = (paintedRect().size() * dpr).toSize();
        if (scene_.picture.size() != pixelSize) {
            scene_.picture = QPixmap{pixelSize};
        }
        scene_.picture.setDevicePixelRatio(dpr);
        QPainter cachePainter{&scene_.picture};
        drawScene(cachePainter, paintedRect());
        scene_.key = key;
        scene_.view = viewport_;
        scene_.cost = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
        scene_.marked = markedNow();
        scene_.activeView = activeViewArea();
    }
    painter.drawPixmap(0, 0, scene_.picture);
}

void CanvasWidget::drawScene(QPainter& painter, const QRectF& part) const {
    painter.fillRect(part, colors().background);
    if (isPaperSpace()) {
        drawSheet(painter);
    } else if (prefs_.grid) {
        drawGrid(painter);
    }
    core::geometry::BoundingBox seen;
    for (const auto& corner : {part.topLeft(), part.topRight(), part.bottomLeft(), part.bottomRight()}) {
        seen.expandToInclude(screenToWorld(corner));
    }
    drawEntities(painter, isPaperSpace() ? seen.inflated(kThickestHalf) : seen);
    drawGrips(painter);
}

bool CanvasWidget::drawZoomedPicture(QPainter& painter, const SceneCacheKey& key) const {
    // Nobody sees a hidden canvas: what is asked of it is the drawing as it is.
    if (!zoomTimer_->isActive() || !isVisible() || !scene_.key || scene_.cost < quickZoomFrom_) {
        return false;
    }
    auto sameView = *scene_.key;
    sameView.viewRevision = key.viewRevision;
    const auto apartFromPlace = [](const Viewport& view) {
        const auto& level = view.levelDirection();
        return std::array{level.x, level.y, view.screenSize().width(), view.screenSize().height()};
    };
    const double zoom = viewport_.pixelsPerUnit() / scene_.view.pixelsPerUnit();
    constexpr double kMostZoom = 4.0; // farther from it nothing can be made out
    if (sameView != key || apartFromPlace(scene_.view) != apartFromPlace(viewport_) || zoom > kMostZoom || zoom < 1.0 / kMostZoom) {
        return false;
    }
    const QRectF whole = paintedRect();
    const QRectF place{worldToScreen(scene_.view.screenToWorld(whole.topLeft())), whole.size() * zoom};
    painter.fillRect(whole, colors().background);
    if (isPaperSpace()) {
        drawSheet(painter);
    } else if (prefs_.grid) {
        drawGrid(painter);
    }
    painter.save();
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter.drawPixmap(place, scene_.picture, QRectF{scene_.picture.rect()});
    painter.restore();
    return true;
}

bool CanvasWidget::shiftScene(const SceneCacheKey& key) {
    if (!scene_.key) {
        return false;
    }
    auto sameView = *scene_.key;
    sameView.viewRevision = key.viewRevision;
    const auto& before = scene_.view;
    const auto apartFromShift = [](const Viewport& view) {
        const auto& level = view.levelDirection();
        return std::array{view.pixelsPerUnit(), level.x, level.y, view.screenSize().width(), view.screenSize().height()};
    };
    if (sameView != key || apartFromShift(before) != apartFromShift(viewport_)) {
        return false;
    }

    // Anything but whole pixels would blur it. Measured in the middle: far from it numbers lose their ends.
    const QRectF whole = paintedRect();
    const QPointF moved = viewport_.worldToScreen(before.screenToWorld(whole.center())) - whole.center();
    const qreal dpr = devicePixelRatioF();
    const auto isWhole = [](double v) { return std::abs(v - std::round(v)) < 1e-3; };
    if (!isWhole(moved.x()) || !isWhole(moved.y()) || !isWhole(moved.x() * dpr) || !isWhole(moved.y() * dpr)) {
        return false;
    }
    const QPointF by{std::round(moved.x()), std::round(moved.y())};
    const QRectF kept = whole & whole.translated(by);
    if (kept.width() < 0.5 * whole.width() || kept.height() < 0.5 * whole.height()) {
        return false; // hardly anything to keep
    }

    scene_.picture.scroll(qRound(by.x() * dpr), qRound(by.y() * dpr), scene_.picture.rect());
    QPainter painter{&scene_.picture};
    const double side = by.x() > 0.0 ? whole.left() : kept.right();
    const double end = by.y() > 0.0 ? whole.top() : kept.bottom();
    for (const auto& part : {
             QRectF{side, whole.top(), whole.width() - kept.width(), whole.height()},
             QRectF{kept.left(), end, kept.width(), whole.height() - kept.height()},
         }) {
        if (!part.isEmpty()) {
            painter.save();
            painter.setClipRect(part);
            drawScene(painter, part);
            painter.restore();
        }
    }
    scene_.key = key;
    scene_.view = viewport_;
    return true;
}

std::optional<std::vector<CanvasWidget::Marked>> CanvasWidget::markedNow() const {
    if (selection_.size() > kMostWithGlow || document_ == nullptr) {
        return std::nullopt;
    }
    std::vector<Marked> marked;
    for (const auto id : selection_.ids()) {
        const auto* entity = document_->findEntity(id);
        if (entity == nullptr) {
            continue;
        }
        auto area = core::model::searchBounds(entity->geometry);
        if (hasGrips()) {
            for (const auto& grip : gripsOf(*entity)) {
                area.expandToInclude(grip.worldPos);
            }
        }
        marked.push_back({id, area});
    }
    return marked;
}

core::geometry::BoundingBox CanvasWidget::activeViewArea() const {
    return activeView_ ? core::model::searchBounds(activeView_->geometry) : core::geometry::BoundingBox{};
}

bool CanvasWidget::patchScene(const SceneCacheKey& key) {
    const qreal dpr = devicePixelRatioF();
    if (!scene_.key || !scene_.marked || document_ == nullptr || dpr != std::round(dpr)) {
        return false;
    }
    auto same = *scene_.key;
    same.documentRevision = key.documentRevision;
    same.selectionRevision = key.selectionRevision;
    same.gripsShown = key.gripsShown;
    same.activeViewRevision = key.activeViewRevision;
    const bool changed = scene_.key->documentRevision != key.documentRevision;
    // Letters and shapes of linetypes reach out of the bounds of their objects.
    const auto hasMarks = [](const auto& linetype) { return !linetype.pattern.marks.empty(); };
    if (same != key || std::ranges::any_of(document_->linetypes(), hasMarks)) {
        return false;
    }
    auto area = document_->changedArea(scene_.key->documentRevision, space_);
    auto marked = markedNow();
    if (!area || !marked) {
        return false;
    }
    const bool all = changed || scene_.key->gripsShown != key.gripsShown;
    const auto include = [&](const std::vector<Marked>& these, const std::vector<Marked>& others) {
        std::vector<core::model::EntityId> stay;
        std::ranges::transform(others, std::back_inserter(stay), &Marked::id);
        std::ranges::sort(stay);
        for (const auto& [id, where] : these) {
            if (all || !std::ranges::binary_search(stay, id)) {
                area->expandToInclude(where);
            }
        }
    };
    include(*scene_.marked, *marked);
    include(*marked, *scene_.marked);
    if (scene_.key->activeViewRevision != key.activeViewRevision) {
        area->expandToInclude(scene_.activeView);
        area->expandToInclude(activeViewArea());
    }

    if (area->isValid()) {
        QPolygonF outline;
        for (const auto& corner : std::array{area->min, core::geometry::Vec2{area->max.x, area->min.y}, area->max, core::geometry::Vec2{area->min.x, area->max.y}}) {
            outline.append(worldToScreen(corner));
        }
        const double reach = 10.0 + 1.5 * std::max<double>(prefs_.grip, entityPainter().pointArm()) // lineweights, the glow, grips
            + (isPaperSpace() ? kThickestHalf * viewport_.pixelsPerUnit() : 0.0);
        const QRectF whole = paintedRect();
        const QRectF part = QRectF{outline.boundingRect().adjusted(-reach, -reach, reach, reach) & whole}.toAlignedRect() & whole.toAlignedRect();
        if (part.width() * part.height() > 0.5 * whole.width() * whole.height()) {
            return false;
        }
        if (!part.isEmpty()) {
            QPainter painter{&scene_.picture};
            painter.setClipRect(part);
            drawScene(painter, part);
        }
    }
    scene_.key = key;
    scene_.marked = std::move(marked);
    scene_.activeView = activeViewArea();
    return true;
}

bool CanvasWidget::hasGrips() const noexcept {
    constexpr std::size_t kMostWithGrips = 100; // GRIPOBJLIMIT of AutoCAD
    return document_ != nullptr && !selection_.empty() && selection_.size() <= kMostWithGrips;
}

bool CanvasWidget::gripsShown() const noexcept {
    return hasGrips() && !(tool_ && !awaitingToolSelection_);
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
    core::geometry::BoundingBox box;
    for (const auto& entity : document_->entities()) {
        box.expandToInclude(entity.boundingBox());
    }
    const QPointF middle = worldToScreen(box.center());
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
            drawMeasure(painter, parameter, middle);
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
                QString size = shown(at);
                if (activeGrip_->block->kind == Kind::Pair) {
                    size += QStringLiteral(", ") + shown(at + 1);
                }
                drawDimensionBadge(painter, (s1 + s2) * 0.5 + QPointF{10.0, -24.0}, size, true);
            }
            drawLabels(painter, gripPreview(targetWorld).labels);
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
    const bool isWindowMode = lasso_.empty() ? p2.x() >= p1.x() : lassoIsWindow_.value_or(true);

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

    if (lasso_.empty()) {
        painter.drawRect(boxRect);
    } else {
        QPolygonF outline;
        std::ranges::for_each(lasso_, [&](const auto& point) { outline.append(worldToScreen(point)); });
        outline.append(p2);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.drawPolygon(outline);
    }
    painter.restore();
}

namespace {

QFont badgeFont() {
    QFont font{QStringLiteral("Consolas")};
    font.setPixelSize(11);
    font.setBold(true);
    return font;
}

} // namespace

QSizeF CanvasWidget::dimensionBadgeSize(const QString& text) {
    return {QFontMetricsF{badgeFont()}.horizontalAdvance(text) + 12.0, 20.0};
}

QRectF CanvasWidget::drawDimensionBadge(
    QPainter& painter,
    const QPointF& screenPos,
    const QString& text,
    bool highlightBlue
) const {
    painter.save();
    painter.setFont(badgeFont());
    const double textW = dimensionBadgeSize(text).width();
    const double boxH = dimensionBadgeSize(text).height();
    // Kept inside the canvas: near the right or bottom edge it flips to the
    // other side of the cursor.
    double left = screenPos.x();
    double top = screenPos.y();
    if (left + textW > paintedRect().width() - 4.0) {
        left = std::max(4.0, screenPos.x() - textW - 32.0);
    }
    if (top + boxH > paintedRect().height() - 4.0) {
        top = std::max(4.0, screenPos.y() - boxH - 36.0);
    }
    const QRectF boxRect{left, top, textW, boxH};

    painter.setPen(QPen{highlightBlue ? QColor{0x35, 0x74, 0xf0} : QColor{0x6f, 0x73, 0x7a}, 1.2});
    painter.setBrush(highlightBlue ? QColor{0x2e, 0x43, 0x6e, 230} : QColor{0x2b, 0x2d, 0x30, 230});
    painter.drawRoundedRect(boxRect, 2.0, 2.0);

    painter.setPen(QColor{0xff, 0xff, 0xff});
    painter.drawText(boxRect, Qt::AlignCenter, text);
    painter.restore();
    return boxRect;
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
        std::clamp(screenPos.x(), 4.0, std::max(4.0, paintedRect().width() - boxW - 4.0)),
        std::clamp(screenPos.y(), 4.0, std::max(4.0, paintedRect().height() - 24.0)), boxW, 20.0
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

void CanvasWidget::drawMarked(QPainter& painter) const {
    if (marked_.empty() || isPaperSpace()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    const auto objects = entityPainter();
    for (const auto& shape : marked_) {
        objects.drawShape(painter, shape, QPen{QColor{0xf2, 0xa6, 0x3a, 110}, 7.0});
        objects.drawShape(painter, shape, QPen{QColor{0xf2, 0xa6, 0x3a}, 2.0});
    }
    painter.restore();
}

QRectF CanvasWidget::pinRect(const core::model::Note& note) const {
    constexpr double kSize = 20.0;
    const auto tip = worldToScreen(core::model::pinOf(*document_, note));
    return {tip.x() + 2.0, tip.y() - kSize - 2.0, kSize, kSize};
}

std::optional<std::uint64_t> CanvasWidget::noteAt(const QPointF& point) const {
    if (document_ == nullptr || !prefs_.notes || isInSheetView()) {
        return std::nullopt;
    }
    for (const auto& note : std::views::reverse(document_->notes())) { // the last one is on top
        if (note.space == space_ && pinRect(note).contains(point)) {
            return note.number;
        }
    }
    return std::nullopt;
}

void CanvasWidget::drawNotes(QPainter& painter) const {
    if (document_ == nullptr || !prefs_.notes || isInSheetView() || document_->notes().empty()) {
        return;
    }
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);
    auto font = this->font();
    font.setBold(true);
    for (const auto& note : document_->notes()) {
        const auto box = pinRect(note);
        if (note.space != space_ || !box.intersects(QRectF{paintedRect()})) {
            continue;
        }
        QPainterPath pin;
        pin.setFillRule(Qt::WindingFill);
        pin.addEllipse(box);
        pin.addPolygon(QPolygonF{{box.bottomLeft() + QPointF{-2.0, 2.0}, box.center() + QPointF{-8.0, 4.0}, box.center() + QPointF{-4.0, 8.0}, box.bottomLeft() + QPointF{-2.0, 2.0}}});
        painter.fillPath(pin, noteColor(note.state));
        const auto letters = QString::number(note.number);
        font.setPixelSize(letters.size() > 2 ? 9 : 11);
        painter.setFont(font);
        painter.setPen(Qt::white);
        painter.drawText(box, Qt::AlignCenter, letters);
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

tools::ToolPreview CanvasWidget::toolPreview() const {
    tool_->setPickReach(viewport_.pixelsToWorld(pickReach()));
    tool_->setPointedEntity(hoveredEntityId_);
    if (stroke_.size() > 1) {
        return tool_->strokePreview(*document_, stroke_);
    }
    return tool_->preview(*document_, selection_.ids(), effectiveTargetWorldPoint());
}

/// The object fades and what stays of it is drawn again.
void CanvasWidget::drawLeaving(QPainter& painter, const tools::PreviewLeaving& leaving) const {
    const auto* entity = document_->findEntity(leaving.id);
    if (entity == nullptr) {
        return;
    }
    const auto shapes = entityPainter();
    QColor veil = isPaperSpace() ? QColor{Qt::white} : colors().background;
    veil.setAlpha(185);
    shapes.drawShape(painter, entity->geometry, QPen{veil, 5.0});
    auto part = *entity;
    for (const auto& geometry : leaving.stays) {
        part.geometry = geometry;
        shapes.draw(painter, part);
    }
}

void CanvasWidget::drawActiveToolPreview(QPainter& painter) const {
    if (!tool_ || awaitingToolSelection_ || !document_ || request_) {
        return;
    }
    const auto preview = toolPreview();
    if (preview.shapes.empty() && preview.labels.empty() && preview.measures.empty() && preview.leaving.empty()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    std::ranges::for_each(preview.leaving, [&](const auto& leaving) { drawLeaving(painter, leaving); });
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
        paintedRect().adjusted(4.0, 4.0, -4.0, -4.0),
        isPaperSpace() ? QColor{Qt::white} : colors().background
    );
    drawLabels(painter, preview.labels);
    painter.restore();
}

void CanvasWidget::drawLabels(QPainter& painter, const std::vector<tools::PreviewLabel>& labels) const {
    if (paintsOther_) {
        return; // numbers are read at the cursor, elsewhere they cover the drawing
    }
    for (const auto& label : labels) {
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
}

namespace {

QString shownDirection(const core::model::Document& document, double degrees) {
    const double radians = core::geometry::Angle::fromDegrees(degrees).radians();
    return QString::fromStdString(core::model::formatDirection(document, radians));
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

/// A name in a small frame, below and to the right of `at`.
static void drawBadge(QPainter& painter, const QPointF& at, const QString& label, const QColor& frame) {
    QFont font{QStringLiteral("Segoe UI")};
    font.setPixelSize(11);
    painter.setFont(font);
    const QRectF badge{at.x() + 11.0, at.y() + 10.0, QFontMetricsF{font}.horizontalAdvance(label) + 12.0, 19.0};
    painter.setPen(QPen{frame, 1.0});
    painter.setBrush(QColor{0x2b, 0x2d, 0x30, 235});
    painter.drawRect(badge);
    painter.setPen(QColor{0xee, 0xf2, 0xf7});
    painter.drawText(badge, Qt::AlignCenter, label);
}

void CanvasWidget::drawOsnapMarker(QPainter& painter) const {
    const bool found = trackingHit_ || (currentSnap_.isValid() && currentSnap_.type != core::snap::SnapType::Grid);
    if (onceSnap_ && !found && cursorInside_ && isPointAcquisitionActive()) {
        painter.save();
        drawBadge(painter, currentMousePos_, osnapLabel(*onceSnap_), QColor{0x6f, 0x73, 0x7a});
        painter.restore();
    }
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
        drawBadge(painter, sp, label, markerGreen);
    }

    painter.restore();
}

} // namespace pongocad::ui

namespace pongocad::ui {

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

} // namespace pongocad::ui
