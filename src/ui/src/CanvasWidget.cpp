#include "Clipboard.hpp"
#include "OsnapModes.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CadIcons.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include "MainWindowShared.hpp"

#include <pongocad/core/geometry/WidePolyline.hpp>
#include <pongocad/core/model/BlockAlignment.hpp>
#include <pongocad/core/model/Groups.hpp>
#include <pongocad/core/model/Lasso.hpp>
#include <pongocad/core/text/Language.hpp>
#include <pongocad/ui/ImageStore.hpp>
#include <pongocad/ui/MapObjectStore.hpp>
#include <pongocad/ui/MapServiceStore.hpp>
#include <pongocad/ui/MapStore.hpp>
#include <pongocad/ui/TextEditor.hpp>
#include <pongocad/ui/Theme.hpp>
#include <pongocad/core/commands/Paste.hpp>
#include <pongocad/tools/CommandCatalog.hpp>
#include <pongocad/tools/ToolInput.hpp>

#include <QClipboard>
#include <QContextMenuEvent>
#include <QHelpEvent>
#include <QToolTip>
#include <QCursor>
#include <QFont>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QResizeEvent>
#include <QStringList>
#include <QTimer>
#include <QWheelEvent>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <ranges>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr double kLassoFrom = 6.0; // pixels of dragging that are not a shaky click

} // namespace

// Toolbar icon for each command of tools::standardCommands().
CadIconId commandIcon(std::string_view name) noexcept {
    struct Entry {
        std::string_view name;
        CadIconId icon;
    };
    static constexpr Entry kIcons[] = {
        {"LINE", CadIconId::DrawLine},
        {"IMPORT", CadIconId::FileImport},
        {"PURGE", CadIconId::FilePurge},
        {"AUDIT", CadIconId::FileAudit},
        {"REPEATS", CadIconId::BlockEditor},
        {"COMPARE", CadIconId::FileCompare},
        {"SAVEVERSION", CadIconId::FileVersion},
        {"HISTORY", CadIconId::History},
        {"SCRIPTEDITOR", CadIconId::ScriptEditor},
        {"MACRO", CadIconId::Macro},
        {"COMMIT", CadIconId::Commit},
        {"FIND", CadIconId::FindText},
        {"ETRANSMIT", CadIconId::ETransmit},
        {"EXPORTDXF", CadIconId::FileDxf},
        {"EXPORTDWG", CadIconId::FileDrawing},
        {"EXPORT", CadIconId::FileExport},
        {"PUBLISH", CadIconId::FileSheets},
        {"PLINE", CadIconId::DrawPolyline},
        {"UNITS", CadIconId::UnitsIcon},
        {"COLOR", CadIconId::ColorWheel},
        {"PTYPE", CadIconId::PointStyle},
        {"SCALELISTEDIT", CadIconId::ScaleList},
        {"MLEADERSTYLE", CadIconId::MLeaderStyle},
        {"RENAME", CadIconId::RenameIcon},
        {"DATASETS", CadIconId::DataExtraction},
        {"MAPSYSTEM", CadIconId::MapSystem},
        {"MAP", CadIconId::MapLayers},
        {"MAPADD", CadIconId::MapAdd},
        {"MAPSERVICE", CadIconId::MapService},
        {"MAPPLOT", CadIconId::MapPlot},
        {"MAPAREA", CadIconId::MapArea},
        {"MAPIDENTIFY", CadIconId::MapIdentify},
        {"MAPTAKE", CadIconId::MapTake},
        {"MAPFIELDS", CadIconId::MapFields},
        {"MAPEXPORT", CadIconId::MapExport},
        {"MAPZOOM", CadIconId::ZoomExtents},
        {"MAPCONVERT", CadIconId::MapConvert},
        {"DATAEXTRACTION", CadIconId::DataExtraction},
        {"UCS", CadIconId::UcsNew},
        {"PLAN", CadIconId::UcsPlan},
        {"UCSMAN", CadIconId::NamedUcs},
        {"XLINE", CadIconId::DrawXLine},
        {"RAY", CadIconId::DrawRay},
        {"POLYGON", CadIconId::DrawPolygon},
        {"RECTANG", CadIconId::DrawRectangle},
        {"ARC", CadIconId::DrawArc},
        {"CIRCLE", CadIconId::DrawCircle},
        {"REVCLOUD", CadIconId::DrawRevCloud},
        {"DONUT", CadIconId::DrawDonut},
        {"SOLID", CadIconId::DrawSolid},
        {"MLINE", CadIconId::DrawMultiline},
        {"MLEDIT", CadIconId::DrawMultiline},
        {"MLSTYLE", CadIconId::DrawMultiline},
        {"WIPEOUT", CadIconId::DrawWipeout},
        {"SPLINE", CadIconId::DrawSpline},
        {"ELLIPSE", CadIconId::DrawEllipse},
        {"BLOCK", CadIconId::DrawMakeBlock},
        {"INSERT", CadIconId::DrawInsertBlock},
        {"BLOCKS", CadIconId::DrawInsertBlock},
        {"LIBRARY", CadIconId::Library},
        {"EXTERNALREFERENCES", CadIconId::ExternalRefs},
        {"XATTACH", CadIconId::ExternalRefs},
        {"XCLIP", CadIconId::ExternalRefs},
        {"IMAGEATTACH", CadIconId::RasterImage},
        {"PDFATTACH", CadIconId::PdfUnderlay},
        {"FITIMAGE", CadIconId::RasterImage},
        {"IMAGECLIP", CadIconId::RasterImage},
        {"PACKAGE", CadIconId::Library},
        {"MARKETPLACE", CadIconId::Marketplace},
        {"BEDIT", CadIconId::BlockEditor},
        {"BSAVE", CadIconId::BlockEditor},
        {"BCLOSE", CadIconId::BlockEditor},
        {"BPARAMETER", CadIconId::BlockEditor},
        {"BACTION", CadIconId::BlockEditor},
        {"GEOMCONSTRAINT", CadIconId::BlockEditor},
        {"DIMCONSTRAINT", CadIconId::BlockEditor},
        {"AUTOCONSTRAIN", CadIconId::BlockEditor},
        {"DELCONSTRAINT", CadIconId::BlockEditor},
        {"CONSTRAINTBAR", CadIconId::BlockEditor},
        {"PARAMETERS", CadIconId::BlockEditor},
        {"BLOCKPARAMETERS", CadIconId::BlockEditor},
        {"BLOOKUPTABLE", CadIconId::BlockEditor},
        {"BVSTATE", CadIconId::BlockEditor},
        {"BVSHOW", CadIconId::BlockEditor},
        {"BVHIDE", CadIconId::BlockEditor},
        {"BLISTGRIP", CadIconId::BlockEditor},
        {"BVMODE", CadIconId::BlockEditor},
        {"POINT", CadIconId::DrawPoint},
        {"MULTIPLE", CadIconId::DrawPoint},
        {"ELC", CadIconId::DrawEllipse},
        {"ELA", CadIconId::DrawEllipseArc},
        {"HATCH", CadIconId::DrawHatch},
        {"GRADIENT", CadIconId::DrawGradient},
        {"BOUNDARY", CadIconId::DrawBoundary},
        {"SLOPE", CadIconId::DrawSlope},
        {"DIVIDE", CadIconId::DrawPoint},
        {"MEASURE", CadIconId::DrawPoint},
        {"MEASUREGEOM", CadIconId::DimAligned},
        {"DIST", CadIconId::DimAligned},
        {"AREA", CadIconId::DrawBoundary},
        {"MEASURERADIUS", CadIconId::DimRadius},
        {"MEASUREANGLE", CadIconId::DimAngular},
        {"ID", CadIconId::DrawPoint},
        {"LIST", CadIconId::QuickSelect},
        {"DRAWORDER", CadIconId::OrderFront},
        {"BRINGTOFRONT", CadIconId::OrderFront},
        {"SENDTOBACK", CadIconId::OrderBack},
        {"BRINGABOVE", CadIconId::OrderAbove},
        {"SENDUNDER", CadIconId::OrderBelow},
        {"REGION", CadIconId::DrawRegion},
        {"TABLE", CadIconId::DrawTable},
        {"TABLEDIT", CadIconId::DrawTable},
        {"MTEXT", CadIconId::DrawMText},
        {"TEXTEDIT", CadIconId::DrawMText},
        {"FIELD", CadIconId::DrawField},
        {"TEXT", CadIconId::DrawMText},
        {"ERASE", CadIconId::ModErase},
        {"COPY", CadIconId::ModCopy},
        {"MIRROR", CadIconId::ModMirror},
        {"OFFSET", CadIconId::ModOffset},
        {"ARRAY", CadIconId::ModArray},
        {"ARRAYCLASSIC", CadIconId::ModArray},
        {"MOVE", CadIconId::ModMove},
        {"ROTATE", CadIconId::ModRotate},
        {"SCALE", CadIconId::ModScale},
        {"ALIGN", CadIconId::ModAlign},
        {"GROUP", CadIconId::Group},
        {"UNGROUP", CadIconId::Ungroup},
        {"PICKSTYLE", CadIconId::Group},
        {"CLASSICGROUP", CadIconId::Group},
        {"WBLOCK", CadIconId::DrawMakeBlock},
        {"STRETCH", CadIconId::ModStretch},
        {"TRIM", CadIconId::ModTrim},
        {"EXTEND", CadIconId::ModExtend},
        {"LENGTHEN", CadIconId::ModLengthen},
        {"BREAK", CadIconId::ModBreak},
        {"BREAKATPOINT", CadIconId::ModBreakAtPoint},
        {"JOIN", CadIconId::ModJoin},
        {"PEDIT", CadIconId::ModPolyline},
        {"SPLINEDIT", CadIconId::DrawSpline},
        {"HATCHEDIT", CadIconId::DrawHatch},
        {"SETBYLAYER", CadIconId::SetByLayer},
        {"CHSPACE", CadIconId::ChangeSpace},
        {"SCALETEXT", CadIconId::DrawMText},
        {"JUSTIFYTEXT", CadIconId::DrawMText},
        {"TEXTALIGN", CadIconId::DrawMText},
        {"FS", CadIconId::QuickSelect},
        {"FILTER", CadIconId::QuickSelect},
        {"HIDEOBJECTS", CadIconId::StatusIsolateObjects},
        {"ISOLATEOBJECTS", CadIconId::StatusIsolateObjects},
        {"UNISOLATEOBJECTS", CadIconId::StatusIsolateObjects},
        {"MLEADERALIGN", CadIconId::MLeaderStyle},
        {"AIMLEADEREDITADD", CadIconId::MLeaderStyle},
        {"AIMLEADEREDITREMOVE", CadIconId::MLeaderStyle},
        {"MLEADERCOLLECT", CadIconId::MLeaderStyle},
        {"VPCLIP", CadIconId::SheetView},
        {"XCLIPFRAME", CadIconId::ExternalRefs},
        {"IMAGEFRAME", CadIconId::RasterImage},
        {"IMAGEQUALITY", CadIconId::RasterImage},
        {"TRANSPARENCY", CadIconId::RasterImage},
        {"XBIND", CadIconId::ExternalRefs},
        {"IMAGEADJUST", CadIconId::RasterImage},
        {"CHAMFER", CadIconId::ModChamfer},
        {"FILLET", CadIconId::ModFillet},
        {"BLEND", CadIconId::ModBlend},
        {"EXPLODE", CadIconId::ModExplode},
        {"DIM", CadIconId::DimLinear},
        {"DIMLINEAR", CadIconId::DimLinear},
        {"DIMALIGNED", CadIconId::DimAligned},
        {"DIMRADIUS", CadIconId::DimRadius},
        {"DIMDIAMETER", CadIconId::DimDiameter},
        {"DIMANGULAR", CadIconId::DimAngular},
        {"DIMBASELINE", CadIconId::DimBaseline},
        {"DIMCONTINUE", CadIconId::DimContinue},
        {"DIMARC", CadIconId::DimArcLength},
        {"DIMORDINATE", CadIconId::DimOrdinate},
        {"DIMJOGGED", CadIconId::DimJogged},
        {"QDIM", CadIconId::DimQuick},
        {"DIMCENTER", CadIconId::DimCenterMark},
        {"DIMSPACE", CadIconId::DimSpace},
        {"DIMBREAK", CadIconId::DimBreak},
        {"DIMOBLIQUE", CadIconId::DimOblique},
        {"DIMTEXTHOME", CadIconId::DimTextHome},
        {"DIMTEXTANGLE", CadIconId::DimTextAngle},
        {"DIMTEXTLEFT", CadIconId::DimTextLeft},
        {"DIMTEXTCENTER", CadIconId::DimTextCenter},
        {"DIMTEXTRIGHT", CadIconId::DimTextRight},
        {"DIMUPDATE", CadIconId::DimUpdate},
        {"DIMREASSOCIATE", CadIconId::DimReassociate},
        {"DIMDISASSOCIATE", CadIconId::DimReassociate},
        {"MLEADER", CadIconId::MLeaderStyle},
        {"DIMSTYLE", CadIconId::DimStyle},
        {"LAYER", CadIconId::LayerManager},
        {"LAYMCUR", CadIconId::LayerMakeCurrent},
        {"LAYERP", CadIconId::LayerPrevious},
        {"LAYOFF", CadIconId::LayerOff},
        {"LAYON", CadIconId::LayerOnAll},
        {"LAYFRZ", CadIconId::LayerFreeze},
        {"LAYTHW", CadIconId::LayerThawAll},
        {"LAYLCK", CadIconId::LayerLock},
        {"LAYULK", CadIconId::LayerUnlock},
        {"LAYISO", CadIconId::LayerIsolate},
        {"LAYUNISO", CadIconId::LayerUnisolate},
        {"LAYCUR", CadIconId::LayerChangeToCurrent},
        {"LAYMCH", CadIconId::LayerMatch},
        {"LAYMRG", CadIconId::LayerMerge},
        {"LAYDEL", CadIconId::LayerDelete},
        {"COPYTOLAYER", CadIconId::LayerCopyObjects},
        {"LAYVPI", CadIconId::LayerVpFreeze},
        {"LAYWALK", CadIconId::LayerWalk},
        {"LAYERSTATE", CadIconId::LayerStateMgr},
        {"LAYLOCKFADECTL", CadIconId::LayerLock},
        {"PROPERTIES", CadIconId::PropertiesPalette},
        {"MATCHPROP", CadIconId::MatchProperties},
        {"CUTCLIP", CadIconId::Cut},
        {"COPYCLIP", CadIconId::CopyClip},
        {"COPYBASE", CadIconId::CopyBase},
        {"PASTECLIP", CadIconId::PasteClip},
        {"PASTEBLOCK", CadIconId::PasteBlock},
        {"ZOOM", CadIconId::ZoomExtents},
        {"ZOOMEXTENTS", CadIconId::ZoomExtents},
        {"ZOOMWINDOW", CadIconId::ZoomWindow},
        {"ZOOMOBJECT", CadIconId::ZoomObject},
        {"ZOOMPREVIOUS", CadIconId::ZoomPrevious},
        {"REDRAW", CadIconId::Redraw},
        {"VIEW", CadIconId::NamedViews},
        {"MVIEW", CadIconId::SheetView},
        {"MSPACE", CadIconId::SheetView},
        {"PSPACE", CadIconId::SheetView},
        {"VIEWGO", CadIconId::NamedViews},
        {"VPORTS", CadIconId::SheetViews4},
        {"NAMEDVPORTS", CadIconId::NamedViews},
        {"VPORTS1", CadIconId::SheetView},
        {"VPORTS2", CadIconId::SheetViews2},
        {"VPORTS3", CadIconId::SheetViews3},
        {"VPORTS4", CadIconId::SheetViews4},
        {"LAYOUTTEMPLATE", CadIconId::LayoutFromTemplate},
        {"HYPERLINK", CadIconId::Hyperlink},
        {"NOTE", CadIconId::Note},
        {"NOTES", CadIconId::Note},
        {"PAN", CadIconId::Pan},
        {"GRID", CadIconId::StatusGrid},
        {"SNAP", CadIconId::StatusSnapMode},
        {"OSNAP", CadIconId::StatusOSnap},
        {"-OSNAP", CadIconId::StatusOSnap},
        {"ORTHO", CadIconId::StatusOrtho},
        {"QUICKCALC", CadIconId::Calculator},
        {"QUICKPROPERTIES", CadIconId::PropertiesPalette},
        {"AICHAT", CadIconId::Chat},
        {"OPTIONS", CadIconId::OptionsCheck},
    };
    for (const auto& entry : kIcons) {
        if (entry.name == name) {
            return entry.icon;
        }
    }
    return CadIconId::OptionsCheck;
}

CanvasWidget::CanvasWidget(QWidget* parent)
    : QWidget{parent} {
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::BlankCursor);

    const auto readNow = [this] {
        drawScenesAnew();
        update();
    };
    connect(&ImageStore::instance(), &ImageStore::loaded, this, readNow);
    connect(&MapStore::instance(), &MapStore::loaded, this, readNow);
    connect(&MapServiceStore::instance(), &MapServiceStore::loaded, this, readNow);
    connect(&MapServiceStore::instance(), &MapServiceStore::progressed, this, readNow);
    connect(&MapObjectStore::instance(), &MapObjectStore::loaded, this, readNow);

    // Resting on an OSNAP point for half a second acquires it for tracking.
    acquireTimer_ = new QTimer{this};
    acquireTimer_->setSingleShot(true);
    acquireTimer_->setInterval(500);
    zoomTimer_ = new QTimer{this};
    zoomTimer_->setSingleShot(true);
    zoomTimer_->setInterval(150);
    connect(zoomTimer_, &QTimer::timeout, this, qOverload<>(&CanvasWidget::update));

    holdTimer_ = new QTimer{this};
    holdTimer_->setSingleShot(true);
    holdTimer_->setInterval(acquireTimer_->interval());
    connect(holdTimer_, &QTimer::timeout, this, [this] {
        if (restingOn_) {
            holdCurve(*restingOn_);
            update();
        }
    });
    connect(acquireTimer_, &QTimer::timeout, this, [this] {
        if (pendingAcquire_) {
            acquireTrackingPoint(*pendingAcquire_);
            update();
        }
    });
}

core::geometry::Vec2 CanvasWidget::screenToWorld(const QPointF& screenPos) const noexcept {
    return viewport_.screenToWorld(screenPos);
}

QPointF CanvasWidget::worldToScreen(const core::geometry::Vec2& worldPos) const noexcept {
    return viewport_.worldToScreen(worldPos);
}

void CanvasWidget::resizeEvent(QResizeEvent* event) {
    fitToSize();
    placeTextEditor();
    QWidget::resizeEvent(event);
}

void CanvasWidget::fitToSize() {
    const QSizeF now{size()};
    if (viewport_.screenSize() == now) {
        return; // the scene is still good
    }
    if (middleKept_ || divided_) {
        viewport_.resizeAroundMiddle(now);
    } else {
        viewport_.setScreenSize(now);
    }
}

bool CanvasWidget::isGridVisible() const noexcept {
    return prefs_.grid;
}

void CanvasWidget::setGridVisible(bool visible) {
    prefs_.grid = visible;
    preferenceSet();
}

bool CanvasWidget::areLineweightsShown() const noexcept {
    return prefs_.lineweights;
}

void CanvasWidget::setLineweightsShown(bool shown) {
    prefs_.lineweights = shown;
    preferenceSet();
}

void CanvasWidget::setQuickPropertiesShown(bool shown) {
    prefs_.quickProperties = shown;
    preferenceSet();
}

bool CanvasWidget::isResting() const noexcept {
    return tool_ == nullptr && textEditor_ == nullptr && !request_ && !activeGrip_ && !selectionBoxActive_ && !isPanning_ && !panHand_
        && !gesture_.isPressed();
}

QRect CanvasWidget::selectedArea() const {
    core::geometry::BoundingBox box;
    for (const auto id : selectedEntityIds()) {
        if (const auto* entity = document_->findEntity(id)) {
            box.expandToInclude(entity->boundingBox());
        }
    }
    if (!box.isValid() || isInSheetView()) { // the view has a scale of its own
        return {};
    }
    const auto inside = [this](const QPointF& p) { // lines may have no end
        return QPoint{static_cast<int>(std::clamp(p.x(), 0.0, static_cast<double>(width()))), static_cast<int>(std::clamp(p.y(), 0.0, static_cast<double>(height())))};
    };
    QPolygon corners;
    for (const auto& corner : {box.min, core::geometry::Vec2{box.max.x, box.min.y}, box.max, core::geometry::Vec2{box.min.x, box.max.y}}) {
        corners << inside(viewport_.worldToScreen(corner));
    }
    return corners.boundingRect();
}

void CanvasWidget::setDefaultColors(const DefaultCanvasColors& colors) {
    prefs_.colors = colors;
    preferenceSet();
}

CanvasPreferences CanvasWidget::preferences() const {
    auto out = prefs_;
    out.snap = snapEngine_.settings();
    return out;
}

void CanvasWidget::setPreferences(const CanvasPreferences& preferences) {
    if (preferences.clamped() == this->preferences()) {
        return;
    }
    prefs_ = preferences.clamped();
    applySnap(prefs_.snap);
    if (!prefs_.tracking && !prefs_.snap.extension) {
        trackingPoints_.clear();
    }
    preferenceSet();
}

void CanvasWidget::preferenceSet() {
    drawScenesAnew();
    update();
    emit preferencesChanged();
}

CanvasColors CanvasWidget::colors() const {
    if (document_ == nullptr) {
        return CanvasColors::of({}, prefs_.colors);
    }
    return document_->blockBehavior() != nullptr ? CanvasColors::ofBlockEditor(document_->project(), prefs_.colors)
                                                 : CanvasColors::of(document_->project(), prefs_.colors);
}

bool CanvasWidget::isOnLight() const {
    return isPaperSpace() || isLight(colors().background);
}

void CanvasWidget::setLockedFaded(bool faded) {
    prefs_.lockedFaded = faded;
    preferenceSet();
}

void CanvasWidget::setDocumentAndUndoStack(
    core::model::Document* document,
    core::commands::UndoStack* undoStack
) noexcept {
    cancelPointRequest();
    document_ = document;
    undoStack_ = undoStack;
    closeTextEditor(); // the text belongs to the previous drawing
    drawScenesAnew(); // another document may reuse the address and revision
    trackingPoints_.clear();
    heldCurves_.clear();
    trackingHit_.reset();
    currentSnap_ = {};
    walkedLayers_.reset();
    draftLook_.reset();
    marked_.clear();
    comparedLook_.reset();
    compared_ = {};
    seenViews_.clear();
    panHand_ = false;
    space_ = document != nullptr ? document->currentSpace() : core::model::SpaceId::model();
    otherViews_.clear();
    activeView_.reset();
    // Selection, grips and tools refer to entity ids of the previous document.
    waiting_.reset();
    tool_.reset();
    awaitingToolSelection_ = false;
    selection_.clear();
    hoveredEntityId_.reset();
    hoveredGrip_.reset();
    dropGrip();
    selectionBoxActive_ = false;
    emit spaceShown();
    update();
}

bool CanvasWidget::isOrthoEnabled() const noexcept {
    return prefs_.ortho;
}

void CanvasWidget::setOrthoEnabled(bool enabled) {
    prefs_.ortho = enabled;
    preferenceSet();
}

bool CanvasWidget::isPaperSpace() const noexcept {
    return !space_.isModel();
}

void CanvasWidget::setViewport(const Viewport& viewport) {
    viewport_ = viewport;
    fitToSize();
    drawScenesAnew();
    update();
}

std::optional<Viewport> CanvasWidget::modelViewport() const {
    if (!isPaperSpace()) {
        return viewport_;
    }
    const auto known = otherViews_.find(core::model::SpaceId::model().value);
    return known != otherViews_.end() ? std::optional{known->second} : std::nullopt;
}

void CanvasWidget::setModelViewport(const Viewport& viewport) {
    if (isPaperSpace()) {
        otherViews_.insert_or_assign(core::model::SpaceId::model().value, viewport);
        return;
    }
    setViewport(viewport);
    if (document_ != nullptr && !core::geometry::isClose(document_->viewRotation().radians(), viewport_.rotation().radians(), 1e-12)) {
        keepViewRotation();
    }
}

void CanvasWidget::setViews(Views views) {
    otherViews_ = std::move(views.others);
    seenViews_ = std::move(views.seen);
    views.current.resizeAroundMiddle(QSizeF{size()});
    setViewport(views.current);
}

void CanvasWidget::showSpace(core::model::SpaceId space) {
    if (!document_ || (!space.isModel() && document_->findLayout(space) == nullptr)) {
        return;
    }
    if (space != space_) {
        cancelPointRequest();
        endPanning();
        finishTextEditing();
        leaveSheetView();
        cancelActiveTool();
        clearSelection();
        hoveredEntityId_.reset();
        trackingPoints_.clear();
        heldCurves_.clear();
        trackingHit_.reset();
        currentSnap_ = {};
        otherViews_.insert_or_assign(space_.value, viewport_);
        space_ = space;
        document_->setCurrentSpace(space);
        emit spaceShown();
        if (const auto known = otherViews_.find(space.value); known != otherViews_.end()) {
            viewport_ = known->second;
            fitToSize();
        } else {
            fitToSize();
            zoomExtents();
        }
        hoveringViewCube_ = false;
        drawScenesAnew(); // the other view may have the same revision
    }
    document_->setCurrentSpace(space);
    update();
}

void CanvasWidget::syncWithDocument() {
    pruneInvalidSelections();
    if (activeView_) {
        const auto* stored = document_ != nullptr ? document_->findEntity(activeView_->id) : nullptr;
        if (stored == nullptr) {
            activeView_.reset();
        } else { // the frame may have changed, the view is still ours
            auto& view = std::get<core::model::SheetView>(activeView_->geometry);
            const auto& frame = std::get<core::model::SheetView>(stored->geometry);
            view.center = frame.center;
            view.width = frame.width;
            view.height = frame.height;
            view.clip = frame.clip;
            view.frozenLayers = frame.frozenLayers;
            view.looks = frame.looks;
            ++activeViewRevision_;
        }
    }
    if (document_ && !space_.isModel() && document_->findLayout(space_) == nullptr) {
        showSpace(core::model::SpaceId::model());
    }
    update();
}

void CanvasWidget::walkLayers(std::optional<std::vector<core::model::LayerId>> layers) {
    walkedLayers_ = std::move(layers);
    ++walkRevision_;
    update();
}

bool CanvasWidget::enterSheetView(core::model::EntityId id) {
    const auto* entity = document_ != nullptr ? document_->findEntity(id) : nullptr;
    if (entity == nullptr || entity->space != space_ || !std::holds_alternative<core::model::SheetView>(entity->geometry)) {
        return false;
    }
    const auto* layer = document_->findLayer(entity->layerId);
    if (layer != nullptr && layer->locked) {
        emit consoleMessageRequested(tl("The viewport is on a locked layer."));
        return false;
    }
    leaveSheetView();
    activeView_ = *entity;
    ++activeViewRevision_;
    setSelection(std::span{&id, 1});
    emit consoleMessageRequested(tl(
        "Viewport: the wheel changes the scale, the middle button pans. Esc or a click outside the viewport ends."
    ));
    update();
    return true;
}

std::optional<core::model::EntityId> CanvasWidget::currentSheetView() const {
    if (activeView_) {
        return activeView_->id;
    }
    const auto selected = selection_.ids();
    if (document_ == nullptr || selected.size() != 1) {
        return std::nullopt;
    }
    const auto* entity = document_->findEntity(selected.front());
    return entity != nullptr && std::holds_alternative<core::model::SheetView>(entity->geometry)
        ? std::optional{entity->id}
        : std::nullopt;
}

void CanvasWidget::leaveSheetView() {
    if (!activeView_) {
        return;
    }
    const auto changed = *std::exchange(activeView_, std::nullopt);
    ++activeViewRevision_;
    const auto* stored = document_ != nullptr ? document_->findEntity(changed.id) : nullptr;
    if (stored != nullptr && undoStack_ != nullptr) {
        // Only the view comes from here: the frame may have been edited meanwhile.
        auto updated = *stored;
        auto& view = std::get<core::model::SheetView>(updated.geometry);
        const auto& now = std::get<core::model::SheetView>(changed.geometry);
        if (!core::geometry::areClose(view.viewCenter, now.viewCenter, 1e-12)
            || !core::geometry::isClose(view.scale, now.scale, 1e-12)) {
            view.viewCenter = now.viewCenter;
            view.scale = now.scale;
            undoStack_->executeAndPush(
                std::make_unique<core::commands::ModifyEntitiesCommand>(
                    std::vector{*stored}, std::vector{std::move(updated)}, "View in viewport"
                ),
                *document_
            );
        }
    }
    emit selectionChanged(); // the current sheet view may be another
    emit consoleMessageRequested(tl("Command:"));
    update();
}

ActiveDrawTool CanvasWidget::activeDrawTool() const noexcept {
    return tool_ ? tool_->kind() : ActiveDrawTool::None;
}

std::span<const core::model::EntityId> CanvasWidget::selectedEntityIds() const noexcept {
    return selection_.ids();
}

bool CanvasWidget::isEntitySelected(core::model::EntityId id) const noexcept {
    return selection_.contains(id);
}

std::vector<core::model::EntityId> CanvasWidget::withGroups(std::vector<core::model::EntityId> ids) const {
    if (!wholeGroups_) {
        return ids;
    }
    auto out = core::model::withTheirGroups(*document_, ids);
    std::erase_if(out, [this](core::model::EntityId id) { return !canBeSelected(*document_->findEntity(id)); });
    return out;
}

bool CanvasWidget::canBeSelected(const core::model::Entity& entity) const {
    const auto* layer = document_->findLayer(entity.layerId); // as for picking
    return entity.space == space_ && !document_->isOutOfReach(entity) && (layer == nullptr || (layer->visible && !layer->frozen && !layer->locked));
}

void CanvasWidget::pruneInvalidSelections() {
    if (!document_) {
        selection_.clear();
        return;
    }
    selection_.removeIf([this](core::model::EntityId id) {
        const auto* entity = document_->findEntity(id);
        if (entity == nullptr || entity->space != space_) {
            return true;
        }
        const auto* layer = document_->findLayer(entity->layerId); // as for picking
        return layer != nullptr && (!layer->visible || layer->frozen || layer->locked);
    });
    if (hoveredEntityId_.has_value() && document_->findEntity(*hoveredEntityId_) == nullptr) {
        hoveredEntityId_.reset();
    }
    if (activeGrip_.has_value() && document_->findEntity(activeGrip_->entityId) == nullptr) {
        dropGrip();
    }
}

void CanvasWidget::clearSelection() {
    selection_.clear();
    hoveredGrip_.reset();
    dropGrip();
    selectionBoxActive_ = false;
    update();
}

void CanvasWidget::selectAll() {
    selection_.clear();
    if (!document_) {
        return;
    }
    for (const auto& entity : document_->entities()) {
        if (entity.space != space_ || document_->isOutOfReach(entity)) {
            continue;
        }
        if (const auto* layer = document_->findLayer(entity.layerId)) {
            if (!layer->visible || layer->frozen || layer->locked) {
                continue;
            }
        }
        selection_.add(entity.id);
    }
    emit consoleMessageRequested(
        tl("All objects selected (%1).").arg(selection_.size())
    );
    update();
}

void CanvasWidget::eraseSelection() {
    startDrawTool(ActiveDrawTool::Erase);
}

void CanvasWidget::explodeSelection() {
    pruneInvalidSelections();
    if (!document_ || !undoStack_) {
        return;
    }
    if (selection_.empty()) {
        emit consoleMessageRequested(
            tl("EXPLODE First select the blocks, polylines, regions, dimensions or hatches to explode.")
        );
        return;
    }

    std::vector<core::model::EntityId> toRemove;
    std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> toAdd;
    std::set<std::string> whole; // blocks that refuse

    for (const auto id : selection_.ids()) {
        const auto* entity = document_->findEntity(id);
        if (!entity) {
            continue;
        }
        if (const auto* insert = std::get_if<core::model::Insert>(&entity->geometry);
            insert != nullptr && insert->block && !insert->block->traits.explodable) {
            whole.insert(insert->block->name);
        }
        auto parts = core::model::explodeEntity(*entity);
        if (!parts.empty()) {
            toRemove.push_back(id);
            for (const auto& part : parts) {
                toAdd.push_back(core::commands::AddEntitiesCommand::NewEntitySpec::like(part, part.geometry));
            }
        }
    }

    for (const auto& name : whole) {
        emit consoleMessageRequested(tl("EXPLODE Block “%1” does not allow exploding.").arg(QString::fromStdString(name)));
    }
    if (toRemove.empty()) {
        emit consoleMessageRequested(
            tl("EXPLODE None of the selected objects can be exploded.")
        );
        return;
    }

    const std::size_t explodedCount = toRemove.size();
    const std::size_t createdCount = toAdd.size();
    undoStack_->executeAndPush(
        std::make_unique<core::commands::ReplaceEntitiesCommand>(
             std::move(toRemove),
            std::move(toAdd),
            "EXPLODE"
        ),
        *document_
    );
    clearSelection();
    emit consoleMessageRequested(
        tl("EXPLODE Objects exploded: %1 (%2 created).")
            .arg(explodedCount)
            .arg(createdCount)
    );
}

std::unique_ptr<core::commands::Command> CanvasWidget::makeSelectionChange(
    const std::function<bool(core::model::Entity&)>& change,
    const char* description
) {
    pruneInvalidSelections();
    if (!document_ || selection_.empty()) {
        return nullptr;
    }
    std::vector<core::model::Entity> before;
    std::vector<core::model::Entity> after;
    for (const auto id : selection_.ids()) {
        if (const auto* entity = document_->findEntity(id)) {
            auto modified = *entity;
            if (change(modified)) {
                before.push_back(*entity);
                after.push_back(std::move(modified));
            }
        }
    }
    if (after.empty()) {
        return nullptr;
    }
    return std::make_unique<core::commands::ModifyEntitiesCommand>(
        std::move(before),
        std::move(after),
        description
    );
}

std::unique_ptr<core::commands::Command> CanvasWidget::makeSelectionLayerChange(core::model::LayerId layerId) {
    return makeSelectionChange(
        [layerId](core::model::Entity& e) {
            if (e.layerId == layerId) {
                return false;
            }
            e.layerId = layerId;
            return true;
        },
        "Layer change"
    );
}

std::unique_ptr<core::commands::Command> CanvasWidget::makeSelectionColorChange(core::model::ColorRgb color) {
    return makeSelectionChange(
        [color](core::model::Entity& e) {
            if (e.color == color) {
                return false;
            }
            e.color = color;
            return true;
        },
        "Color change"
    );
}

std::unique_ptr<core::commands::Command> CanvasWidget::makeSelectionLinetypeChange(
    core::model::LinetypeId linetype
) {
    return makeSelectionChange(
        [linetype](core::model::Entity& e) {
            return std::exchange(e.linetype, linetype) != linetype;
        },
        "Linetype change"
    );
}

std::unique_ptr<core::commands::Command> CanvasWidget::makeSelectionLineweightChange(
    core::model::Lineweight weight
) {
    return makeSelectionChange(
        [weight](core::model::Entity& e) {
            return std::exchange(e.lineweight, weight) != weight;
        },
        "Lineweight change"
    );
}

const core::snap::SnapSettings& CanvasWidget::snapSettings() const noexcept {
    return snapEngine_.settings();
}

void CanvasWidget::setSnapSettings(const core::snap::SnapSettings& settings) {
    applySnap(settings);
    preferenceSet();
}

void CanvasWidget::applySnap(const core::snap::SnapSettings& settings) {
    snapEngine_.setSettings(settings);
    if (!settings.parallel && !settings.apparentIntersection) {
        heldCurves_.clear();
    }
    updateActiveSnap();
}

bool CanvasWidget::isOsnapEnabled() const noexcept {
    return snapEngine_.isEnabled();
}

void CanvasWidget::setOsnapEnabled(bool enabled) {
    snapEngine_.setEnabled(enabled);
    updateActiveSnap();
    preferenceSet();
}

bool CanvasWidget::isGridSnapEnabled() const noexcept {
    return snapEngine_.settings().gridSnapEnabled;
}

void CanvasWidget::setGridSnapEnabled(bool enabled) {
    auto s = snapEngine_.settings();
    s.gridSnapEnabled = enabled;
    snapEngine_.setSettings(s);
    updateActiveSnap();
    preferenceSet();
}

bool CanvasWidget::isPolarTrackingEnabled() const noexcept {
    return prefs_.polar;
}

void CanvasWidget::setPolarTrackingEnabled(bool enabled) {
    prefs_.polar = enabled;
    preferenceSet();
}

double CanvasWidget::polarStepDegrees() const noexcept {
    return prefs_.polarStep;
}

void CanvasWidget::setPolarStepDegrees(double degrees) {
    prefs_.polarStep = std::clamp(degrees, 1.0, 180.0);
    preferenceSet();
}

bool CanvasWidget::isPointAcquisitionActive() const noexcept {
    if (request_) {
        return !request_->object && !request_->chosen;
    }
    if (selectionBoxActive_ || awaitingToolSelection_) {
        return false;
    }
    if (tool_) {
        return tool_->acquiresPoints();
    }
    return activeGrip_.has_value();
}

std::optional<core::geometry::Vec2> CanvasWidget::referencePoint() const {
    if (request_) {
        return request_->points.empty() ? std::nullopt : std::optional{request_->points.back()};
    }
    if (tool_) {
        return tool_->lastPoint();
    }
    return activeGrip_ ? std::optional{activeGrip_->worldPos} : std::nullopt;
}

void CanvasWidget::updateActiveSnap() {
    currentSnap_ = {};
    if (!document_ || viewport_.pixelsPerUnit() <= 0.0 || !isPointAcquisitionActive()) {
        holdTimer_->stop();
        restingOn_.reset();
        onceSnap_.reset();
        return;
    }

    const auto rawWorld = screenToWorld(currentMousePos_);
    const double apertureWorld = viewport_.pixelsToWorld(prefs_.snapAperture);

    if (updateTouch(rawWorld, apertureWorld)) {
        trackingHit_.reset();
        acquireTimer_->stop();
        pendingAcquire_.reset();
        return;
    }

    const double minorStepWorld = viewport_.gridMinorStep();

    core::snap::SnapEngine engine;
    engine.setSettings(snapNow());
    engine.setPageLines([](const core::model::RasterImage& image) { return ImageStore::instance().lines(PictureSource{image}); });
    engine.setMapLines([this](const core::geometry::Vec2& at, double reach) {
        std::vector<core::model::EntityGeometry> found;
        for (const auto& layer : document_->mapContents().layers) {
            if (const auto map = objectsAt(*document_, layer, core::geometry::BoundingBox{at, at}.inflated(reach))) {
                std::ranges::move(map->near(at, reach), std::back_inserter(found));
            }
        }
        return found;
    });
    currentSnap_ = engine.findBestSnap(
        *document_,
        rawWorld,
        apertureWorld,
        referencePoint(),
        minorStepWorld
    );
    updateTracking(rawWorld, apertureWorld);
    touchBySettings(rawWorld, apertureWorld);
}

/// Gives the active tool access to the document, undo stack, selection and
/// command line of this canvas.
class CanvasWidget::ToolHostAdapter final : public tools::ToolHost {
public:
    explicit ToolHostAdapter(CanvasWidget& canvas) noexcept
        : canvas_{canvas} {}

    [[nodiscard]] const core::model::Document& document() const override {
        return *canvas_.document_;
    }

    [[nodiscard]] std::span<const core::model::EntityId> selection() const override {
        return canvas_.selection_.ids();
    }

    void execute(std::unique_ptr<core::commands::Command> command) override {
        canvas_.undoStack_->executeAndPush(std::move(command), *canvas_.document_);
    }

    void undoLast() override {
        canvas_.undoStack_->undo(*canvas_.document_);
    }

    void show(std::string_view message) override {
        emit canvas_.consoleMessageRequested(
            QString::fromUtf8(message.data(), static_cast<qsizetype>(message.size()))
        );
    }

    [[nodiscard]] std::optional<core::model::EntityId> pickEntity(
        const core::geometry::Vec2& world
    ) const override {
        return canvas_.givenObject_ ? canvas_.givenObject_ : canvas_.hitTestEntityAtScreen(canvas_.worldToScreen(world));
    }

    [[nodiscard]] std::optional<core::model::EntityId> pickEntityOnAnyLayer(
        const core::geometry::Vec2& world
    ) const override {
        return canvas_.givenObject_ ? canvas_.givenObject_ : canvas_.hitTestEntityAtScreen(canvas_.worldToScreen(world), true);
    }

    [[nodiscard]] std::optional<tools::ViewPick> pickThroughView(const core::geometry::Vec2& sheetPoint) const override {
        return canvas_.pickThroughView(sheetPoint);
    }

    void editText(const core::geometry::Text& text) override {
        canvas_.openTextEditor(text, std::nullopt);
    }

    void clearSelection() override {
        canvas_.clearSelection();
    }

    void select(std::span<const core::model::EntityId> ids) override {
        const auto& document = *canvas_.document_;
        std::vector<core::model::EntityId> able;
        std::ranges::copy_if(ids, std::back_inserter(able), [&](auto id) {
            const auto* entity = document.findEntity(id);
            return entity != nullptr && canvas_.canBeSelected(*entity);
        });
        canvas_.setSelection(able);
    }

    void hideObjects(std::span<const core::model::EntityId> ids) override {
        canvas_.document_->hideObjects(ids);
        emit canvas_.hiddenObjectsChanged();
    }

    void showHiddenObjects() override {
        canvas_.document_->showHiddenObjects();
        emit canvas_.hiddenObjectsChanged();
    }

    bool copyToClipboard(const core::model::Document& objects, const core::geometry::Vec2& base) override {
        return writeClipboard(objects, base);
    }

    [[nodiscard]] tools::ToolSettings& settings() override {
        return canvas_.toolSettings_;
    }

    [[nodiscard]] core::snap::SnapSettings snapSettings() const override {
        return canvas_.snapSettings();
    }

    void setSnapSettings(const core::snap::SnapSettings& settings) override {
        canvas_.setSnapSettings(settings);
    }

    void divideModel(std::size_t count, core::model::ViewArrangement arrangement) override {
        emit canvas_.modelDivisionRequested(count, arrangement);
    }

    [[nodiscard]] core::geometry::Angle levelDirection() const override {
        return canvas_.viewport_.rotation();
    }

private:
    CanvasWidget& canvas_;
};

void CanvasWidget::withActiveTool(const std::function<void(tools::Tool&, tools::ToolHost&)>& action) {
    if (!tool_) {
        return;
    }
    pruneInvalidSelections();
    clearFields(); // they are of one point
    onceSnap_.reset();
    touch_.reset();
    tool_->setPointedTouch({});
    tool_->setPickReach(viewport_.pixelsToWorld(pickReach()));
    ToolHostAdapter host{*this};
    action(*tool_, host);
    if (tool_ && tool_->isFinished()) {
        const auto kind = tool_->kind();
        tool_.reset();
        if (auto before = std::exchange(waiting_, std::nullopt)) {
            tool_ = std::move(before->tool);
            awaitingToolSelection_ = before->selecting;
            toolSettings_.choices = std::move(before->choices);
        }
        emit toolEnded(kind);
    } else if (tool_ && tool_->wantsMoreObjects()) {
        awaitingToolSelection_ = true;
    }
    update();
    emit toolStepped();
}

void CanvasWidget::startDrawTool(ActiveDrawTool tool) {
    startTool(tools::makeTool(tool));
}

void CanvasWidget::updateTool(const std::function<void(tools::Tool&, tools::ToolHost&)>& change) {
    awaitingToolSelection_ = false;
    setTypedInput({});
    typedText_.clear();
    withActiveTool(change);
}

void CanvasWidget::startTool(std::unique_ptr<tools::Tool> tool) {
    cancelPointRequest();
    finishTextEditing();
    leaveSheetView();
    pruneInvalidSelections();
    trackingPoints_.clear();
    heldCurves_.clear();
    trackingHit_.reset();
    waiting_.reset();
    tool_.reset();
    stroke_.clear();
    awaitingToolSelection_ = false;
    dropGrip();
    onceSnap_.reset();
    selectionBoxActive_ = false;
    setTypedInput({});
    clearFields();
    typedText_.clear();

    if (document_ && undoStack_) {
        tool_ = std::move(tool);
    }
    if (!tool_) {
        update();
        return;
    }

    if (tool_->requiresSelection() && selection_.empty()) {
        awaitingToolSelection_ = true;
        emit consoleMessageRequested(
            tl("Select objects (click, use a window or type G for a group, then press Enter/right-click):")
        );
        update();
        return;
    }
    withActiveTool([](tools::Tool& t, tools::ToolHost& host) { t.start(host); });
}

bool CanvasWidget::editText(core::model::EntityId id) {
    const auto* entity = document_ != nullptr && undoStack_ != nullptr ? document_->findEntity(id) : nullptr;
    const auto* text = entity != nullptr ? std::get_if<core::geometry::Text>(&entity->geometry) : nullptr;
    const auto* layer = entity != nullptr ? document_->findLayer(entity->layerId) : nullptr;
    if (text == nullptr || text->attribute || (layer != nullptr && layer->locked)) {
        return false;
    }
    cancelActiveTool();
    openTextEditor(*text, id);
    return true;
}

void CanvasWidget::openTextEditor(const core::geometry::Text& text, std::optional<core::model::EntityId> id) {
    finishTextEditing();
    // Colours as the object has, or will have.
    core::model::Entity like;
    like.layerId = document_->activeLayerId();
    like.color = document_->activeColor();
    if (id) {
        like = *document_->findEntity(*id);
    }
    const auto rgb = document_->resolveEntityColor(like);
    TextEditor::Look look;
    look.letters = entityPainter().shownColor({rgb.r, rgb.g, rgb.b}, false);
    look.background = isOnLight() ? QColor{0xe4, 0xe6, 0xea} : QColor{0x43, 0x45, 0x4a};
    look.toColor = [this](const auto& c) { return entityPainter().shownColor(c, false); };
    look.toCanvas = [this](const auto& p) { return worldToScreen(p); };

    clearSelection();
    hoveredEntityId_.reset();
    hoveredGrip_.reset();
    selectionBoxActive_ = false;
    setTypedInput({});
    editedText_ = id;
    textEditor_ = new TextEditor{text, document_->textStyles().styles, std::move(look), this};
    connect(textEditor_, &TextEditor::accepted, this, &CanvasWidget::finishTextEditing);
    connect(textEditor_, &TextEditor::cancelled, this, [this] {
        closeTextEditor();
        emit consoleMessageRequested(tl("Command: *Cancel*"));
    });
    connect(textEditor_, &TextEditor::fieldRequested, this, &CanvasWidget::fieldRequested);
    setCursor(Qt::ArrowCursor);
    placeTextEditor();
    textEditor_->focus();
    update();
}

void CanvasWidget::insertField(const core::geometry::TextField& field, const std::string& letters) {
    if (textEditor_ != nullptr) {
        textEditor_->insertField(field, letters);
        textEditor_->focus();
    }
}

void CanvasWidget::placeTextEditor() {
    if (textEditor_ != nullptr && !request_) {
        textEditor_->place(viewport_.pixelsPerUnit());
    }
}

void CanvasWidget::closeTextEditor() {
    if (textEditor_ == nullptr) {
        return;
    }
    // It may be the one that asked for this.
    auto* editor = std::exchange(textEditor_, nullptr);
    editor->close();
    editor->deleteLater();
    editedText_.reset();
    setCursor(Qt::BlankCursor);
    setFocus();
    update();
}

void CanvasWidget::finishTextEditing() {
    if (textEditor_ == nullptr) {
        return;
    }
    textEditor_->focus(); // a value being typed in the bar counts
    auto text = textEditor_->text();
    const bool changed = textEditor_->isChanged();
    const auto id = editedText_;
    closeTextEditor();
    const bool blank = text.content.find_first_not_of(" \n") == std::string::npos;
    std::unique_ptr<core::commands::Command> command;
    if (!id) {
        toolSettings_.textHeight = text.style.fixedHeight > 0.0 ? toolSettings_.textHeight : text.height / text.annotation.unitsPerMm();
        if (text.annotation.isOn() != text.style.annotative) { // another style was chosen meanwhile
            text.annotation = core::model::newAnnotation(*document_, text.style.annotative);
        }
        if (!blank) {
            command = std::make_unique<core::commands::AddEntityCommand>(text, "MTEXT");
        }
    } else if (const auto* entity = document_->findEntity(*id); entity != nullptr && changed) {
        if (blank) {
            command = std::make_unique<core::commands::RemoveEntitiesCommand>(std::vector{*id});
        } else {
            auto after = *entity;
            after.geometry = text;
            command = std::make_unique<core::commands::ModifyEntitiesCommand>(
                std::vector{*entity}, std::vector{std::move(after)}, "TEXTEDIT"
            );
        }
    }
    if (command) {
        undoStack_->executeAndPush(std::move(command), *document_);
    }
    emit consoleMessageRequested(tl("Command:"));
    update();
}

bool CanvasWidget::isTypingText() const noexcept {
    return tool_ && !awaitingToolSelection_ && tool_->wantsText();
}

void CanvasWidget::pasteFromClipboard(PasteMode mode) {
    if (isTypingText()) {
        // A text being typed takes the text of the clipboard, as one line.
        QString text = QGuiApplication::clipboard()->text();
        text.replace(QLatin1Char{'\r'}, QString{}).replace(QLatin1Char{'\n'}, QLatin1Char{' '});
        text.removeIf([](QChar c) { return !c.isPrint(); });
        setTypedText(typedText_ + text);
        return;
    }
    if (!document_ || !undoStack_) {
        return;
    }
    leaveSheetView();
    auto content = readClipboard();
    if (content && mode == PasteMode::AsBlock) {
        // The first name that neither drawing has.
        std::string name;
        for (int number = 1; name.empty() || document_->findBlock(name) || content->objects->findBlock(name); ++number) {
            name = std::string{core::text::shown("PASTED")} + std::to_string(number);
        }
        content->objects = std::make_shared<const core::model::Document>(
            core::commands::asOneBlock(*content->objects, content->base, std::move(name))
        );
    }
    toolSettings_.pasted = content ? content->objects : nullptr;
    toolSettings_.pastedBase = content ? content->base : core::geometry::Vec2{};
    startDrawTool(tools::ToolKind::Paste);
    if (mode == PasteMode::InPlace && tool_) {
        withActiveTool([&](tools::Tool& t, tools::ToolHost& host) {
            t.onPoint(host, content->base * core::model::insertScale(content->objects->units(), document_->units()));
        });
    }
}

void CanvasWidget::finishActiveTool() {
    if (awaitingToolSelection_) {
        pruneInvalidSelections();
        awaitingToolSelection_ = false;
        if (selection_.empty() && !(tool_ && tool_->acceptsNoObjects())) {
            tool_.reset();
            emit consoleMessageRequested(tl("Command: <No objects selected>"));
            update();
            emit toolStepped();
            return;
        }
        withActiveTool([](tools::Tool& t, tools::ToolHost& host) { t.start(host); });
        return;
    }
    withActiveTool([](tools::Tool& t, tools::ToolHost& host) { t.finish(host); });
}

void CanvasWidget::cancelActiveTool() {
    emit givenUp();
    if (!stroke_.empty()) {
        stroke_.clear();
        update();
        return;
    }
    if (activeGrip_.has_value()) {
        dropGrip();
        onceSnap_.reset();
        emit consoleMessageRequested(tl("Command: *Grip editing canceled*"));
        update();
        return;
    }
    if (selectionBoxActive_) {
        selectionBoxActive_ = false;
        update();
        return;
    }
    if (tool_) {
        awaitingToolSelection_ = false;
        withActiveTool([](tools::Tool& t, tools::ToolHost& host) { t.cancel(host); });
        return;
    }
    if (!selection_.empty()) {
        clearSelection();
        emit consoleMessageRequested(tl("Command: *Objects deselected*"));
    }
}

bool CanvasWidget::undoInCommand() {
    if (activeGrip_) {
        cancelActiveTool();
        return true;
    }
    // "U" is not Undo in every command.
    if (!tool_ || awaitingToolSelection_ || toolSettings().choices.keyword("_UNDO") != "U") {
        return false;
    }
    bool done = false;
    withActiveTool([&](tools::Tool& t, tools::ToolHost& host) { done = t.onKeyword(host, "U"); });
    if (done) {
        updateActiveSnap();
    }
    return done;
}

core::geometry::Vec2 CanvasWidget::effectiveTargetWorldPoint() const {
    const auto free = freeTargetWorldPoint();
    if (request_) {
        return free; // the fields are of the waiting command
    }
    const auto first = fieldValue(0);
    const auto second = fieldValue(1);
    if (!first && !second) {
        return free;
    }
    polarGuideActive_ = false;
    const auto ucs = document_->ucs();
    const auto toCursor = free - fields_.base;
    if (fields_.kinds[0] == tools::PreviewField::Width) {
        // A positive size goes to the side of the cursor.
        const auto side = [](std::optional<double> size, double cursor) {
            return !size ? cursor : cursor < 0.0 ? -*size : *size;
        };
        const auto across = ucs.directionFromWorld(toCursor);
        return fields_.base + ucs.directionToWorld({side(first, across.x), side(second, across.y)});
    }
    if (fields_.kinds[0] == tools::PreviewField::Turn) {
        // Any distance will do, but not none.
        const double reach = std::max(toCursor.length(), viewport_.pixelsToWorld(1.0));
        return fields_.base + core::geometry::Vec2::fromPolar(reach, core::geometry::Angle::fromRadians(*first));
    }
    auto direction = second ? core::geometry::Vec2::fromPolar(1.0, core::geometry::Angle::fromRadians(*second)) : toCursor.normalized();
    if (core::geometry::isZero(direction.lengthSquared())) {
        direction = {1.0, 0.0};
    }
    // Without a length the point is across from the cursor.
    return fields_.base + direction * first.value_or(std::abs(toCursor.dot(direction)));
}

std::optional<double> CanvasWidget::fieldValue(std::size_t index) const {
    const auto kind = fields_.kinds[index];
    if (kind == tools::PreviewField::None || document_ == nullptr || fields_.texts[index].isEmpty()) {
        return std::nullopt;
    }
    const auto text = fields_.texts[index].toStdString();
    if (kind == tools::PreviewField::Turn) {
        return core::model::parseTurn(document_->units(), text);
    }
    if (kind == tools::PreviewField::Angle) {
        return core::model::parseDirection(*document_, text);
    }
    const auto length = core::model::parseLength(document_->units(), text);
    const bool usable = length && (kind == tools::PreviewField::Length ? *length > core::geometry::kDefaultEps
                                                                        : !core::geometry::isZero(*length));
    return usable ? std::optional{*length * fields_.unit} : std::nullopt;
}

void CanvasWidget::clearFields() {
    fields_ = {};
}

void CanvasWidget::dropGrip() {
    activeGrip_.reset();
    clearFields();
}

void CanvasWidget::placeGrip(const core::geometry::Vec2& at) {
    if (const auto* entity = document_->findEntity(activeGrip_->entityId)) {
        changeGeometry(*entity, withActiveGripAt(*entity, at));
    }
    dropGrip();
    onceSnap_.reset();
    emit consoleMessageRequested(tl("Command:"));
    update();
}

tools::ToolPreview CanvasWidget::gripPreview(const core::geometry::Vec2& target) const {
    using Kind = core::model::BlockGrip::Kind;
    tools::ToolPreview out;
    const auto* entity = document_->findEntity(activeGrip_->entityId);
    const auto& block = activeGrip_->block;
    if (entity == nullptr || (block && block->kind != Kind::Place && block->kind != Kind::Align)) {
        return out;
    }
    const auto [from, isRadius] = core::model::gripReference(entity->geometry, activeGrip_->gripIndex, activeGrip_->worldPos);
    out.fieldBase = from;
    out.labels.push_back({
        core::geometry::midpoint(from, target), 10.0, -24.0,
        core::model::formatLength(document_->units(), from.distanceTo(target)), true, tools::PreviewField::Length
    });
    if (!isRadius) {
        out.labels.push_back({
            target, 18.0, -24.0, core::model::formatDirection(*document_, (target - from).angle().radians()), false,
            tools::PreviewField::Angle
        });
    }
    return out;
}

bool CanvasWidget::openFields() {
    // Only when the command shows such values now.
    const auto preview = tool_ ? tool_->preview(*document_, selection_.ids(), freeTargetWorldPoint())
                               : gripPreview(freeTargetWorldPoint());
    std::array<tools::PreviewField, 2> kinds{};
    for (const auto& label : preview.labels) {
        using enum tools::PreviewField;
        if (label.field != None) {
            kinds[label.field == Angle || label.field == Height ? 1 : 0] = label.field;
        }
    }
    if (kinds[0] == tools::PreviewField::None) {
        return false;
    }
    fields_.kinds = kinds;
    fields_.base = preview.fieldBase;
    fields_.unit = preview.fieldUnit;
    return true;
}

bool CanvasWidget::handleFieldKey(const QKeyEvent& event) {
    if ((!tool_ && !activeGrip_) || awaitingToolSelection_ || !document_) {
        return false;
    }
    const int key = event.key();
    const bool tab = key == Qt::Key_Tab || key == Qt::Key_Backtab;
    if (fields_.kinds[0] == tools::PreviewField::None) {
        if (!tab || !openFields()) {
            return false;
        }
        if (dynamicInputActive_) {
            // A number typed before Tab is the first value.
            fields_.texts[0] = dynamicInputText_.trimmed();
            if (!fieldValue(0)) {
                clearFields();
                return false;
            }
            setTypedInput({});
            fields_.active = fields_.kinds[1] == tools::PreviewField::None ? 0 : 1;
        }
        update();
        return true;
    }
    if (dynamicInputActive_) { // an option being typed
        return false;
    }
    const bool typed = !fields_.texts[0].isEmpty() || !fields_.texts[1].isEmpty();
    if (key == Qt::Key_Escape) {
        clearFields();
        update();
        return true;
    }
    if (typed && (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space)) {
        for (std::size_t i = 0; i < 2; ++i) {
            if (!fields_.texts[i].isEmpty() && !fieldValue(i)) {
                fields_.active = i; // not a number: to be typed again
                fields_.fresh = true;
                update();
                return true;
            }
        }
        const bool box = fields_.kinds[0] == tools::PreviewField::Width;
        emit toolInputTyped(
            fields_.texts[1].isEmpty() ? fields_.texts[0] : fields_.texts[0] + QLatin1Char(box ? ',' : '<') + fields_.texts[1]
        );
        const auto point = effectiveTargetWorldPoint();
        if (tool_) {
            withActiveTool([&](tools::Tool& t, tools::ToolHost& host) { t.onPoint(host, point); });
        } else {
            placeGrip(point);
        }
        return true;
    }
    auto& text = fields_.texts[fields_.active];
    if (key == Qt::Key_Backspace) {
        text.chop(fields_.fresh ? text.size() : 1);
        fields_.fresh = false;
        update();
        return true;
    }

    const QString letters = event.text();
    const QChar c = letters.isEmpty() ? QChar{} : letters.at(0).toUpper();
    const bool angle = fields_.kinds[fields_.active] == tools::PreviewField::Angle;
    const bool isAlone = fields_.kinds[1] == tools::PreviewField::None;
    if (tab || (fields_.kinds[0] == tools::PreviewField::Length && !isAlone && !angle && c == QLatin1Char('<'))) {
        if (!text.isEmpty() && !fieldValue(fields_.active)) {
            fields_.fresh = true; // not a number: to be typed again
        } else if (!isAlone) {
            fields_.active = 1 - fields_.active;
            fields_.fresh = !fields_.texts[fields_.active].isEmpty();
        }
        update();
        return true;
    }
    if (!c.isPrint()) {
        return false;
    }
    const bool bearing = angle && document_->units().angle == core::model::AngleFormat::Surveyors;
    const bool begins = c.isDigit() || c == QLatin1Char('.') || c == QLatin1Char(',') || c == QLatin1Char('-')
        || c == QLatin1Char('+') || (bearing && c.isLetter());
    const bool goesOn = !text.isEmpty() && !fields_.fresh
        && (c.isLetter() || QStringLiteral("/'\"").contains(c) || c == QChar{0x00b0});
    if (!begins && !goesOn) {
        return typed; // a command or an option, unless a value is being typed
    }
    if (fields_.fresh) {
        text.clear();
        fields_.fresh = false;
    }
    text += c == QLatin1Char(',') ? QChar{QLatin1Char('.')} : c;
    update();
    return true;
}

void CanvasWidget::setTypedInput(const QString& text) {
    if (text == dynamicInputText_) {
        return;
    }
    dynamicInputText_ = text;
    dynamicInputActive_ = !text.isEmpty();
    updateDynamicSuggestions();
    emit typedInputChanged(text);
    update();
}

core::geometry::Vec2 CanvasWidget::freeTargetWorldPoint() const noexcept {
    polarGuideActive_ = false;

    // 1. Exact geometric OSNAP takes highest priority when active
    if (isPointAcquisitionActive() &&
        currentSnap_.isValid() &&
        currentSnap_.type != core::snap::SnapType::Grid) {
        return currentSnap_.point;
    }
    if (isPointAcquisitionActive() && trackingHit_) {
        return trackingHit_->point;
    }

    core::geometry::Vec2 rawWorld = screenToWorld(currentMousePos_);
    if (isPointAcquisitionActive() &&
        currentSnap_.type == core::snap::SnapType::Grid) {
        rawWorld = currentSnap_.point;
    }

    std::optional<core::geometry::Vec2> baseOpt{};
    if (request_) {
        baseOpt = referencePoint();
    } else if (tool_ && !awaitingToolSelection_) {
        baseOpt = tool_->trackingBase();
    } else if (activeGrip_.has_value()) {
        baseOpt = activeGrip_->worldPos;
    }

    if (baseOpt.has_value()) {
        const auto& base = *baseOpt;
        if (prefs_.ortho) {
            const auto ucs = document_ ? document_->ucs() : core::model::Ucs{};
            const auto delta = ucs.directionFromWorld(rawWorld - base);
            const bool alongX = std::abs(delta.x) >= std::abs(delta.y);
            rawWorld = base + ucs.directionToWorld(alongX ? core::geometry::Vec2{delta.x, 0.0} : core::geometry::Vec2{0.0, delta.y});
        } else if (prefs_.polar && prefs_.polarStep > 0.0) {
            const auto delta = rawWorld - base;
            const double dist = delta.length();
            if (dist > core::geometry::kDefaultEps) {
                // Multiples are counted from the zero direction of the drawing.
                const double zero = document_ ? document_->units().zeroDirection + document_->ucs().angle.degrees() : 0.0;
                const double rawDeg =
                    (delta.angle() - core::geometry::Angle::fromDegrees(zero)).normalizedTwoPi().degrees();
                const double nearestMultiple =
                    std::round(rawDeg / prefs_.polarStep) * prefs_.polarStep;
                const double diffDeg = std::abs(rawDeg - nearestMultiple);
                if (diffDeg <= 3.5 || std::abs(diffDeg - 360.0) <= 3.5) {
                    const double normDeg = std::fmod(std::fmod(nearestMultiple + zero, 360.0) + 360.0, 360.0);
                    polarGuideActive_ = true;
                    polarGuideAngleDeg_ = normDeg;
                    polarGuideBaseWorld_ = base;
                    return base + core::geometry::Vec2::fromPolar(
                        dist,
                        core::geometry::Angle::fromDegrees(normDeg)
                    );
                }
            }
        }
    }

    return rawWorld;
}

bool CanvasWidget::handleToolTypedInput(const QString& input) {
    if (!tool_) {
        return false;
    }
    const QString trimmed = input.trimmed().toUpper();
    if (trimmed.isEmpty()) {
        finishActiveTool();
        return true;
    }
    if (awaitingToolSelection_) {
        return chooseWhileSelecting(trimmed);
    }

    const auto cursor = effectiveTargetWorldPoint();
    const std::string text = trimmed.toStdString();
    bool handled = false;
    const auto once = onceSnap_;
    emit toolInputTyped(trimmed);
    withActiveTool([&](tools::Tool& t, tools::ToolHost& host) {
        handled = tools::applyTypedInput(t, host, text, cursor);
    });
    if (!handled) {
        onceSnap_ = once;
        emit toolInputTyped({});
        return snapOnceByWord(trimmed);
    }
    return true;
}

bool CanvasWidget::chooseWhileSelecting(const QString& typed) {
    if (tool_->choosesWhileSelecting()) {
        bool handled = false;
        awaitingToolSelection_ = false; // comes back, unless the tool asks for something else
        withActiveTool([&](tools::Tool& t, tools::ToolHost& host) {
            handled = tools::applyTypedInput(t, host, typed.toStdString(), effectiveTargetWorldPoint());
        });
        if (handled) {
            return true;
        }
    }
    if (typed == QLatin1String{"G"} || typed == QLatin1String{"_G"}) {
        emit groupRequested();
        return true;
    }
    return false;
}

bool CanvasWidget::submitToolInput(const QString& input) {
    if (asksForWindow()) {
        if (chooseInRequest(input)) {
            return true;
        }
        cancelPointRequest(); // another command
    }
    if (!tool_ && activeGrip_) {
        return snapOnceByWord(input.trimmed().toUpper());
    }
    if (!tool_ || input.isEmpty()) {
        return false;
    }
    if (awaitingToolSelection_) {
        return chooseWhileSelecting(input.trimmed().toUpper());
    }
    if (!tool_->wantsText()) {
        return handleToolTypedInput(input);
    }
    typedText_.clear();
    emit toolInputTyped(input);
    withActiveTool([line = input.toStdString()](tools::Tool& t, tools::ToolHost& host) { t.onText(host, line); });
    return true;
}

void CanvasWidget::typeText(const QString& text) {
    if (textEditor_ != nullptr) {
        return;
    }
    if (tool_ && !awaitingToolSelection_ && tool_->wantsText()) {
        setTypedText(typedText_ + text);
    } else if (fields_.kinds[0] != tools::PreviewField::None) {
        auto& field = fields_.texts[fields_.active];
        field = std::exchange(fields_.fresh, false) ? text : field + text;
        update();
    } else {
        setTypedInput(dynamicInputText_ + text);
    }
}

void CanvasWidget::requestPoints(const QStringList& prompts, std::function<void(const std::vector<core::geometry::Vec2>&)> done) {
    cancelPointRequest();
    selectionBoxActive_ = false;
    onceSnap_.reset();
    request_ = PointRequest{prompts, {}, std::move(done)};
    updateActiveSnap();
    update();
}

void CanvasWidget::setMarked(std::vector<core::model::EntityGeometry> shapes) {
    marked_ = std::move(shapes);
    update();
}

void CanvasWidget::requestPlace(const QString& prompt, std::function<void(std::optional<core::geometry::Vec2>)> done) {
    requestPoints({prompt}, [done](const std::vector<core::geometry::Vec2>& points) {
        done(points.empty() ? std::nullopt : std::optional{points.front()});
    });
    request_->chosen = [done](const std::string&) { done(std::nullopt); }; // Enter
    updateActiveSnap();
}

void CanvasWidget::requestWindow(
    const QStringList& prompts, tools::PromptChoices choices, std::function<void(std::optional<core::model::ViewArea>)> done,
    std::function<void(const std::string&)> chosen
) {
    requestPoints(prompts, [this, done = std::move(done)](const std::vector<core::geometry::Vec2>& corners) {
        if (corners.size() != 2) {
            done(std::nullopt);
            return;
        }
        const auto level = activeView_ ? core::geometry::Vec2{1.0, 0.0} : viewport_.levelDirection();
        const auto diagonal = corners[1] - corners[0];
        done(core::model::ViewArea{
            (corners[0] + corners[1]) * 0.5, std::abs(diagonal.dot(level)), std::abs(level.cross(diagonal)), shownArea().level
        });
    });
    request_->choices = std::move(choices);
    request_->chosen = std::move(chosen);
    updateActiveSnap();
}

bool CanvasWidget::chooseInRequest(const QString& typed) {
    const auto word = typed.trimmed().toUpper().toStdString();
    const auto key = word.empty() ? std::string{} : request_->choices.keyword(word);
    if ((word.empty() || !key.empty()) && request_->points.empty()) {
        const auto given = *std::exchange(request_, std::nullopt);
        update();
        given.chosen(key);
        return true;
    }
    return word.empty(); // Enter between the corners means nothing
}

bool CanvasWidget::handleRequestKey(const QKeyEvent& event) {
    if (event.key() == Qt::Key_Escape) {
        giveUpRequest();
        return true;
    }
    if (!asksForWindow()) {
        return !event.text().isEmpty(); // not for the waiting command
    }
    auto& typed = request_->typed;
    if (event.key() == Qt::Key_Return || event.key() == Qt::Key_Enter || event.key() == Qt::Key_Space) {
        const auto line = std::exchange(typed, {});
        if (!chooseInRequest(line) && !tool_) {
            cancelPointRequest();
            emit dynamicCommandSubmitted(line);
        }
    } else if (event.key() == Qt::Key_Backspace) {
        typed.chop(1);
    } else if (!event.text().isEmpty() && event.text().at(0).isPrint()) {
        typed += event.text().toUpper();
    } else {
        return !event.text().isEmpty();
    }
    update();
    return true;
}

void CanvasWidget::requestObject(const QString& prompt, std::function<void(std::optional<core::model::EntityId>)> done) {
    cancelPointRequest();
    selectionBoxActive_ = false;
    request_ = PointRequest{{prompt}, {}, {}, std::move(done)};
    if (textEditor_ != nullptr) {
        textEditor_->hide();
        setCursor(Qt::BlankCursor);
    }
    setFocus();
    updateActiveSnap();
    update();
}

void CanvasWidget::giveUpRequest() {
    const auto object = request_ ? request_->object : nullptr;
    cancelPointRequest();
    if (object) {
        object(std::nullopt);
    }
}

void CanvasWidget::cancelPointRequest() {
    endPanning();
    if (const auto given = std::exchange(request_, std::nullopt)) {
        onceSnap_.reset();
        if (given->object) {
            hoveredEntityId_.reset();
            showTextEditorAgain();
        } else {
            given->done({});
        }
        update();
    }
}

void CanvasWidget::showTextEditorAgain() {
    if (textEditor_ != nullptr) {
        setCursor(Qt::ArrowCursor);
        placeTextEditor();
        textEditor_->focus();
    }
}

void CanvasWidget::addWindowCorner() {
    const auto corner = screenToWorld(currentMousePos_);
    if (!request_->points.empty()) {
        constexpr double kLeast = 4.0; // pixels: a double click is no window
        const auto size = worldToScreen(request_->points.front()) - currentMousePos_;
        if (std::abs(size.x()) < kLeast || std::abs(size.y()) < kLeast) {
            return;
        }
    }
    request_->points.push_back(corner);
}

void CanvasWidget::addRequestedPoint() {
    if (request_->object) {
        auto object = hitTestEntityAtScreen(currentMousePos_, true);
        const auto* entity = object ? document_->findEntity(*object) : nullptr;
        if (entity == nullptr || std::holds_alternative<core::model::SheetView>(entity->geometry)) {
            const auto seen = pickThroughView(screenToWorld(currentMousePos_));
            object = seen ? std::optional{seen->object} : object;
        }
        if (object) {
            const auto done = request_->object;
            cancelPointRequest();
            done(object);
        }
        return;
    }
    if (asksForWindow()) {
        addWindowCorner();
    } else if (missesOnceSnap()) {
        return;
    } else {
        request_->points.push_back(effectiveTargetWorldPoint());
    }
    onceSnap_.reset();
    if (std::ssize(request_->points) == request_->prompts.size()) {
        auto given = *std::exchange(request_, std::nullopt);
        if (activeView_) {
            const auto& view = std::get<core::model::SheetView>(activeView_->geometry);
            std::ranges::transform(given.points, given.points.begin(), [&](const auto& p) { return view.toModel(p); });
        }
        updateActiveSnap();
        given.done(given.points);
    }
    update();
}

void CanvasWidget::setTypedText(const QString& text) {
    typedText_ = text;
    tool_->onTextChanged(typedText_.toStdString());
    if (!tool_->showsTypedText()) {
        emit typedInputChanged(typedText_);
    }
    update();
}

bool CanvasWidget::handleTextKeyPress(const QKeyEvent& event) {
    switch (event.key()) {
        case Qt::Key_Escape:
            setTypedText({});
            cancelActiveTool();
            return true;
        case Qt::Key_Return:
        case Qt::Key_Enter: {
            emit toolInputTyped(typedText_);
            const std::string line = typedText_.toStdString();
            typedText_.clear();
            if (!tool_->showsTypedText()) {
                emit typedInputChanged({});
            }
            withActiveTool([&](tools::Tool& t, tools::ToolHost& host) { t.onText(host, line); });
            return true;
        }
        case Qt::Key_Backspace:
            setTypedText(typedText_.chopped(std::min<qsizetype>(1, typedText_.size())));
            return true;
        case Qt::Key_Delete:
            return true; // not "erase the selection" while typing
        default:
            break;
    }
    // Polish letters arrive with AltGr, i.e. Ctrl+Alt: go by the character.
    const QString text = event.text();
    if (text.isEmpty() || !text.at(0).isPrint()) {
        return false;
    }
    setTypedText(typedText_ + text);
    return true;
}

void CanvasWidget::panByScreenDelta(double dx, double dy) {
    if (!isPanning_) {
        rememberMove();
    }
    if (activeView_) {
        auto& view = std::get<core::model::SheetView>(activeView_->geometry);
        view.viewCenter += core::geometry::Vec2{-dx, dy} * (viewport_.pixelsToWorld(1.0) / view.scale);
        ++activeViewRevision_;
    } else {
        viewport_.panByScreenDelta(dx, dy);
        placeTextEditor();
    }
    update();
}

core::geometry::BoundingBox CanvasWidget::mapExtents() const {
    core::geometry::BoundingBox out;
    if (document_ == nullptr) {
        return out;
    }
    for (const auto& layer : document_->mapContents().layers) {
        if (const auto reading = layer.visible && layer.isFile() ? MapStore::instance().map({*document_, layer}) : MapStore::Reading{}; reading.map) {
            out.expandToInclude(reading.map->boundingBox());
        }
    }
    return out;
}

void CanvasWidget::zoomExtents() {
    if (activeView_) {
        auto& view = std::get<core::model::SheetView>(activeView_->geometry);
        view = view.showing(document_->computeExtents(core::model::SpaceId::model()));
        ++activeViewRevision_;
        update();
        return;
    }
    if (const auto* layout = document_ != nullptr ? document_->findLayout(space_) : nullptr) {
        viewport_.fitBox(layout->sheet(), 30.0);
        placeTextEditor();
        update();
        return;
    }
    if (const auto extents = document_ != nullptr ? document_->computeExtents() : core::geometry::BoundingBox{};
        extents.isValid()) {
        viewport_.zoomToBox(extents);
    } else if (const auto maps = mapExtents(); maps.isValid()) {
        viewport_.zoomToBox(maps);
    } else {
        viewport_.resetView();
    }
    placeTextEditor();
    update();
}

void CanvasWidget::zoomTo(const core::geometry::BoundingBox& box) {
    const bool small = box.width() + box.height() <= core::geometry::kDefaultEps;
    viewport_.zoomToBox(small ? box.inflated(10.0) : box);
    placeTextEditor();
    update();
}

core::model::ViewArea CanvasWidget::shownArea() const {
    if (activeView_) {
        const auto& view = std::get<core::model::SheetView>(activeView_->geometry);
        return {view.viewCenter, view.width / view.scale, view.height / view.scale, {}};
    }
    return viewport_.area();
}

void CanvasWidget::showArea(const core::model::ViewArea& area) {
    if (activeView_) {
        auto& view = std::get<core::model::SheetView>(activeView_->geometry);
        view.viewCenter = area.center;
        view.scale = std::clamp(std::min(view.width / std::max(area.width, 1e-9), view.height / std::max(area.height, 1e-9)), 1e-9, 1e9);
        ++activeViewRevision_;
        update();
        return;
    }
    const bool turned = !isPaperSpace() && !core::geometry::isClose(area.level.radians(), viewport_.rotation().radians(), 1e-12);
    if (turned) {
        viewport_.turnTo(area.level);
    }
    viewport_.showArea(area);
    if (turned) {
        keepViewRotation();
    }
    placeTextEditor();
    update();
}

void CanvasWidget::showBox(const core::geometry::BoundingBox& box) {
    constexpr double kMargin = 1.1;
    const auto level = activeView_ ? core::geometry::Vec2{1.0, 0.0} : viewport_.levelDirection();
    const double across = std::abs(level.x);
    const double along = std::abs(level.y);
    const double width = (across * box.width() + along * box.height()) * kMargin;
    const double height = (along * box.width() + across * box.height()) * kMargin;
    if (std::max(width, height) <= core::geometry::kDefaultEps) { // a point: only to the middle
        const auto now = shownArea();
        showArea({box.center(), now.width, now.height, now.level});
        return;
    }
    showArea({box.center(), width, height, shownArea().level});
}

void CanvasWidget::rememberView() {
    constexpr std::size_t kMost = 30;
    if (seenViews_.size() == kMost) {
        seenViews_.erase(seenViews_.begin());
    }
    seenViews_.push_back({space_, activeView_ ? std::optional{activeView_->id} : std::nullopt, shownArea()});
}

void CanvasWidget::rememberMove() {
    constexpr qint64 kPause = 700; // ms
    if (!sinceMoved_.isValid() || sinceMoved_.elapsed() > kPause) {
        rememberView();
    }
    sinceMoved_.start();
}

bool CanvasWidget::zoomPrevious() {
    sinceMoved_.invalidate();
    const auto now = shownArea();
    const auto id = activeView_ ? std::optional{activeView_->id} : std::nullopt;
    for (auto i = seenViews_.size(); i-- > 0;) {
        const auto seen = seenViews_[i];
        if (seen.space != space_ || seen.view != id) {
            continue;
        }
        seenViews_.erase(seenViews_.begin() + static_cast<std::ptrdiff_t>(i));
        // To a thousandth of what is seen: smaller differences do not show.
        const double least = 1e-3 * now.height;
        const bool same = core::geometry::areClose(seen.area.center, now.center, least)
            && core::geometry::isClose(seen.area.height, now.height, least)
            && core::geometry::isClose(seen.area.level.radians(), now.level.radians(), 1e-6);
        if (!same) {
            showArea(seen.area);
            return true;
        }
    }
    return false;
}

void CanvasWidget::startPanning() {
    cancelPointRequest();
    panHand_ = true;
    hoveringViewCube_ = false;
    setCursor(Qt::OpenHandCursor);
    update();
}

void CanvasWidget::endPanning() {
    if (std::exchange(panHand_, false)) {
        isPanning_ = false;
        setCursor(Qt::BlankCursor);
        update();
    }
}

void CanvasWidget::redraw() {
    drawScenesAnew();
    update();
}

void CanvasWidget::setDraftLook(std::optional<DraftLook> look) {
    draftLook_ = std::move(look);
    update();
}

void CanvasWidget::rotateView90(int deltaQuarterTurns) {
    if (isPaperSpace()) {
        return; // sheets stay upright
    }
    viewport_.rotateQuarterTurns(deltaQuarterTurns);
    keepViewRotation();
}

void CanvasWidget::turnView(core::geometry::Angle level) {
    if (isPaperSpace()) {
        return;
    }
    viewport_.turnTo(level);
    keepViewRotation();
}

void CanvasWidget::restoreViewRotation() {
    turnView(document_ != nullptr ? document_->viewRotation() : core::geometry::Angle{});
}

void CanvasWidget::keepViewRotation() {
    placeTextEditor();
    update();
    // The contents of a block are looked at only for a while.
    if (document_ != nullptr && document_->blockBehavior() == nullptr) {
        document_->setViewRotation(viewport_.rotation());
        emit viewTurned();
    }
}

QRectF CanvasWidget::viewCubeFaceRect() const noexcept {
    return {static_cast<double>(width()) - 87.0, 49.0, 38.0, 38.0};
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

core::model::EntityGeometry CanvasWidget::withActiveGripAt(const core::model::Entity& entity, const core::geometry::Vec2& target) const {
    auto moved = core::model::applyGripMove(entity.geometry, activeGrip_->gripIndex, target);
    if (activeGrip_->block && activeGrip_->block->kind == core::model::BlockGrip::Kind::Align) {
        const double reach = viewport_.pixelsToWorld(pickReach());
        if (auto turned = core::model::alignedInDrawing(*document_, std::get<core::model::Insert>(moved), target, reach, entity.id)) {
            return std::move(*turned);
        }
    }
    return moved;
}

std::optional<core::model::EntityId> CanvasWidget::hitTestEntityAtScreen(
    const QPointF& screenPos, bool lockedToo
) const {
    if (!document_ || viewport_.pixelsPerUnit() <= 0.0) {
        return std::nullopt;
    }
    return hitTest(
        screenToWorld(screenPos), viewport_.pixelsToWorld(pickReach()), document_->currentSpace(), lockedToo, {}
    );
}

std::optional<tools::ViewPick> CanvasWidget::pickThroughView(const core::geometry::Vec2& sheetPoint) const {
    if (!document_ || space_.isModel()) {
        return std::nullopt;
    }
    const auto shown = entityPainter().inDrawOrder(space_);
    for (auto it = shown.rbegin(); it != shown.rend(); ++it) {
        const auto* view = std::get_if<core::model::SheetView>(&(*it)->geometry);
        if (view != nullptr && view->contains(sheetPoint)) {
            const auto object = hitTest(
                view->toModel(sheetPoint), viewport_.pixelsToWorld(pickReach()) / view->scale, core::model::SpaceId::model(), true,
                view->frozenLayers
            );
            return object ? std::optional{tools::ViewPick{(*it)->id, *object}} : std::nullopt;
        }
    }
    return std::nullopt;
}

std::optional<core::model::EntityId> CanvasWidget::hitTest(
    const core::geometry::Vec2& worldPt, double pickTolWorld, core::model::SpaceId space, bool lockedToo,
    std::span<const core::model::LayerId> hiddenLayers
) const {
    double bestDist = pickTolWorld;
    std::optional<core::model::EntityId> bestId{};
    bool bestIsHatch = false;

    const core::geometry::Vec2 margin{pickTolWorld, pickTolWorld};
    auto candidates = document_->queryEntities(
        core::geometry::BoundingBox{worldPt - margin, worldPt + margin}, space
    );
    core::model::sortForDrawing(candidates); // the one on top wins
    for (const auto* entity : candidates) {
        if (std::ranges::contains(hiddenLayers, entity->layerId)) {
            continue;
        }
        if (const auto* layer = document_->findLayer(entity->layerId)) {
            if (!layer->visible || layer->frozen || (layer->locked && !lockedToo)) {
                continue;
            }
        }
        if (const auto* hatch = std::get_if<core::geometry::Hatch>(&entity->geometry); hatch != nullptr && hatch->cover && hatch->contains(worldPt)) {
            bestDist = pickTolWorld; // what is under it cannot be seen
            bestId = entity->id;
            bestIsHatch = true;
            continue;
        }
        double d = entity->distanceToPoint(worldPt);
        bool isHatch = std::holds_alternative<core::geometry::Hatch>(entity->geometry);
        if (const auto* line = std::get_if<core::geometry::Polyline>(&entity->geometry); line != nullptr && core::geometry::isWide(*line)) {
            isHatch = d > pickTolWorld; // filled, only its middle is a line
            d = std::min(d, core::geometry::distanceToWide(*line, worldPt));
        }
        // A hatch gives way to anything else within reach.
        if (d > pickTolWorld || (isHatch && bestId && !bestIsHatch)) {
            continue;
        }
        if (d <= bestDist || (bestIsHatch && !isHatch)) {
            bestIsHatch = isHatch;
            bestDist = d;
            bestId = entity->id;
        }
    }
    return bestId;
}

std::optional<CanvasWidget::GripHandle> CanvasWidget::hitTestGripAtScreen(
    const QPointF& screenPos
) const {
    if (!hasGrips()) {
        return std::nullopt;
    }

    const double reach = prefs_.grip / 2.0 + 4.0;
    double bestDistSq = reach * reach;
    std::optional<GripHandle> bestGrip{};

    for (const auto id : selection_.ids()) {
        const auto* entity = document_->findEntity(id);
        if (!entity) {
            continue;
        }
        for (const auto& grip : gripsOf(*entity)) {
            const QPointF gs = worldToScreen(grip.worldPos);
            const double dx = gs.x() - screenPos.x();
            const double dy = gs.y() - screenPos.y();
            const double distSq = dx * dx + dy * dy;
            if (distSq <= bestDistSq) {
                bestDistSq = distSq;
                bestGrip = grip;
            }
        }
    }
    return bestGrip;
}

std::optional<core::geometry::Vec2> CanvasWidget::blockListAt(const QPointF& screenPos) const {
    const auto* behavior = document_ != nullptr ? document_->blockBehavior() : nullptr;
    if (behavior == nullptr || isPaperSpace()) {
        return std::nullopt;
    }
    constexpr double kReach = 7.0;
    const auto hit = [&](const core::geometry::Vec2& position) { return QLineF{worldToScreen(position), screenPos}.length() <= kReach; };
    for (const auto& choice : behavior->choices) {
        if ((document_->othersShown() || (choice.offIn & document_->shownLook()) == 0) && hit(choice.position)) {
            return choice.position;
        }
    }
    return !behavior->looks.empty() && hit(behavior->looks.position) ? std::optional{behavior->looks.position} : std::nullopt;
}

void CanvasWidget::changeGeometry(const core::model::Entity& entity, core::model::EntityGeometry geometry) {
    auto updated = entity;
    updated.geometry = std::move(geometry);
    undoStack_->executeAndPush(
        std::make_unique<core::commands::ModifyEntitiesCommand>(
            std::vector<core::model::Entity>{entity}, std::vector<core::model::Entity>{std::move(updated)}, "Grip editing"
        ),
        *document_
    );
}

void CanvasWidget::showBlockChoice(const GripHandle& grip, const QPoint& at) {
    const auto held = std::get<core::model::Insert>(document_->findEntity(grip.entityId)->geometry).block;
    const auto& behavior = held->traits.behavior;
    const bool looks = grip.block->kind == core::model::BlockGrip::Kind::Look;
    std::vector<std::string> names;
    std::optional<std::size_t> current;
    if (looks) {
        std::ranges::transform(behavior.looks.all, std::back_inserter(names), &core::model::BlockLooks::Look::name);
        current = held->look;
    } else {
        const auto& choice = behavior.choices.at(grip.block->at);
        std::ranges::transform(choice.rows, std::back_inserter(names), &core::model::BlockChoice::Row::name);
        current = core::model::chosenRow(*held, choice);
    }
    auto* menu = new QMenu{this};
    menu->setObjectName(QStringLiteral("blockChoice"));
    menu->setAttribute(Qt::WA_DeleteOnClose);
    for (std::size_t row = 0; row < names.size(); ++row) {
        // The drawing may change while the menu is open.
        const auto choose = [this, held, looks, id = grip.entityId, list = grip.block->at, row] {
            const auto* entity = document_ != nullptr ? document_->findEntity(id) : nullptr;
            const auto* shown = entity != nullptr ? std::get_if<core::model::Insert>(&entity->geometry) : nullptr;
            if (shown == nullptr || shown->block != held) {
                return;
            }
            auto changed = *shown;
            changed.block = looks ? core::model::withLook(held, row) : core::model::withRow(held, held->traits.behavior.choices[list], row);
            if (changed.block != held) {
                changeGeometry(*entity, std::move(changed));
            }
        };
        auto name = QString::fromStdString(names[row]);
        auto* action = menu->addAction(name.replace(QLatin1Char{'&'}, QStringLiteral("&&")), this, choose);
        action->setCheckable(true);
        action->setChecked(current == row);
    }
    menu->popup(at);
}

void CanvasWidget::finalizeSelectionWindow(const QPointF& endScreenPos, bool shiftHeld) {
    selectionBoxActive_ = false;
    if (!document_) {
        update();
        return;
    }

    const auto endWorld = screenToWorld(endScreenPos);
    // The window is level on the screen, so in a turned view the objects are
    // turned to it.
    const auto unturned = -viewport_.rotation();
    const bool isTurned = viewport_.levelDirection().x * viewport_.levelDirection().y != 0.0;
    const auto onScreen = [&](const core::geometry::Vec2& p) { return isTurned ? p.rotated(unturned) : p; };
    const auto box = core::geometry::BoundingBox::fromTwoPoints(onScreen(selectionBoxStartWorld_), onScreen(endWorld));
    const auto reach = isTurned
        ? core::geometry::BoundingBox::fromPoints(std::array{
              selectionBoxStartWorld_, endWorld,
              screenToWorld({selectionBoxStartScreen_.x(), endScreenPos.y()}),
              screenToWorld({endScreenPos.x(), selectionBoxStartScreen_.y()})
          })
        : box;
    const bool isWindowMode = (endScreenPos.x() >= selectionBoxStartScreen_.x());

    selectMatching(reach, isWindowMode, shiftHeld, [&](const core::model::EntityGeometry& geometry) {
        const auto matches = [&](const core::model::EntityGeometry& level) {
            return isWindowMode ? core::model::isGeometryInsideWindow(level, box) : core::model::doesGeometryCrossOrInsideBox(level, box);
        };
        return matches(isTurned ? core::model::rotateGeometry(geometry, {}, unturned) : geometry);
    });
}

void CanvasWidget::extendLasso(const QPointF& to) {
    if (lasso_.empty()) {
        if (QLineF{selectionBoxStartScreen_, to}.length() < kLassoFrom) {
            return;
        }
        lasso_.push_back(selectionBoxStartWorld_);
    }
    if (const double across = to.x() - selectionBoxStartScreen_.x(); !lassoIsWindow_ && std::abs(across) >= kLassoFrom) {
        lassoIsWindow_ = across > 0.0;
    }
    constexpr double kStep = 3.0;
    if (QLineF{worldToScreen(lasso_.back()), to}.length() >= kStep) {
        lasso_.push_back(screenToWorld(to));
    }
}

void CanvasWidget::extendStroke(const QPointF& to) {
    if (stroke_.empty()) {
        return;
    }
    const double step = stroke_.size() == 1 ? kLassoFrom : 3.0;
    if (QLineF{worldToScreen(stroke_.back()), to}.length() >= step) {
        stroke_.push_back(screenToWorld(to));
    }
}

void CanvasWidget::finishStroke() {
    const auto stroke = std::exchange(stroke_, {});
    withActiveTool([&](tools::Tool& t, tools::ToolHost& host) {
        stroke.size() > 1 ? t.onStroke(host, stroke) : t.onPoint(host, stroke.front());
    });
}

void CanvasWidget::finalizeLasso(bool shiftHeld) {
    selectionBoxActive_ = false;
    const auto outline = std::exchange(lasso_, {});
    if (!document_) {
        update();
        return;
    }
    const bool isWindow = lassoIsWindow_.value_or(true);
    selectMatching(core::geometry::BoundingBox::fromPoints(outline), isWindow, shiftHeld, [&](const core::model::EntityGeometry& geometry) {
        return isWindow ? core::model::isInsideLasso(geometry, outline) : core::model::touchesLasso(geometry, outline);
    });
}

void CanvasWidget::selectMatching(
    const core::geometry::BoundingBox& reach, bool isWindow, bool shiftHeld,
    const std::function<bool(const core::model::EntityGeometry&)>& matches
) {
    std::vector<core::model::EntityId> found;
    // Both window and crossing matches must touch the box, so the index
    // query yields every possible match.
    for (const auto* entity : document_->queryEntities(reach)) {
        if (const auto* layer = document_->findLayer(entity->layerId)) {
            if (!layer->visible || layer->frozen || layer->locked) {
                continue;
            }
        }
        if (matches(entity->geometry)) {
            found.push_back(entity->id);
        }
    }
    found = withGroups(std::move(found));
    if (shiftHeld) {
        selection_.removeAll(found);
    } else {
        std::ranges::for_each(found, [this](auto id) { selection_.add(id); });
    }

    emit consoleMessageRequested(
        tl("%1: %2 found, %3 selected in total")
            .arg(isWindow ? tl("Window") : tl("Crossing"))
            .arg(found.size())
            .arg(selection_.size())
    );
    update();
}

void CanvasWidget::contextMenuEvent(QContextMenuEvent* event) {
    event->accept();
    if (event->reason() == QContextMenuEvent::Mouse && std::exchange(menuUnwanted_, false)) {
        return;
    }
    if (event->reason() == QContextMenuEvent::Mouse && gesture_.isPressed()) {
        menuWaits_ = event->globalPos();
        return;
    }
    rightClicked(event->globalPos(), event->modifiers());
}

void CanvasWidget::rightClicked(const QPoint& globalPos, Qt::KeyboardModifiers modifiers) {
    if ((modifiers & Qt::ShiftModifier) != 0 && isPointAcquisitionActive()) {
        emit snapMenuRequested(globalPos);
    } else if (panHand_) {
        endPanning();
    } else if (request_) {
        giveUpRequest();
    } else if (awaitingToolSelection_ || (tool_ && tool_->lastPoint().has_value())) {
        finishActiveTool();
    } else if (isOnUcsIcon(mapFromGlobal(globalPos))) {
        emit ucsMenuRequested(globalPos);
    } else {
        emit canvasContextMenuRequested(globalPos);
    }
}

bool CanvasWidget::canBeginGesture(const QMouseEvent& event) const {
    return prefs_.gestures && event.button() == Qt::RightButton && event.buttons() == Qt::RightButton && event.modifiers() == Qt::NoModifier
        && document_ != nullptr && textEditor_ == nullptr && !request_ && !panHand_ && !isPanning_ && !activeGrip_ && !selectionBoxActive_;
}

void CanvasWidget::beginGesture(const QPointF& at) {
    constexpr int kHeldFor = 400; // milliseconds; for those who do not know the sides yet
    gesture_.press(at);
    if (gestureTimer_ == nullptr) {
        gestureTimer_ = new QTimer{this};
        gestureTimer_->setSingleShot(true);
        gestureTimer_->setInterval(kHeldFor);
        connect(gestureTimer_, &QTimer::timeout, this, &CanvasWidget::showGesture);
    }
    gestureTimer_->start();
}

void CanvasWidget::showGesture() {
    gestureTimer_->stop();
    gesture_.show();
    shownTitles_ = gestureTitles_ ? gestureTitles_() : MouseGestures::Actions{};
    update();
}

void CanvasWidget::endGesture() {
    gestureTimer_->stop();
    gesture_.end();
    update();
}

void CanvasWidget::mouseMoveEvent(QMouseEvent* event) {
    if (textEditor_ != nullptr && !isPanning_ && !request_) {
        event->accept();
        return;
    }
    cursorInside_ = true;
    currentMousePos_ = event->position();
    if (gesture_.isPressed()) {
        if (!event->buttons().testFlag(Qt::RightButton)) { // let go where it could not be seen
            endGesture();
        } else {
            const bool wasShown = gesture_.isShown();
            gesture_.moveTo(event->position());
            if (gesture_.isShown() && !wasShown) {
                showGesture();
            }
            update();
            event->accept();
            return;
        }
    }

    if (isPanning_) {
        const QPointF delta = currentMousePos_ - lastMousePos_;
        panByScreenDelta(delta.x(), delta.y());
        lastMousePos_ = currentMousePos_;
    } else if (panHand_) {
        setCursor(Qt::OpenHandCursor);
    } else {
        if ((event->buttons() & Qt::LeftButton) != 0) {
            if (selectionBoxActive_) {
                extendLasso(currentMousePos_);
            }
            extendStroke(currentMousePos_);
        }
        hoveringViewCube_ = !isPaperSpace() && prefs_.viewCube && viewCubeHoverZone().contains(currentMousePos_);
        if (hoveringViewCube_) {
            const bool overArrow =
                rollLeftButtonRect().contains(currentMousePos_) ||
                rollRightButtonRect().contains(currentMousePos_) ||
                ucsLabelRect().contains(currentMousePos_) ||
                viewCubeFaceRect().contains(currentMousePos_);
            setCursor(overArrow ? Qt::PointingHandCursor : Qt::ArrowCursor);
        } else {
            setCursor(Qt::BlankCursor);
        }

        // Update hovered grip and hovered entity when in selection mode
        if (!selectionBoxActive_ && !activeGrip_.has_value() && !asksForWindow() &&
            (!tool_ || awaitingToolSelection_ || !tool_->acquiresPoints() || asksForObject())) {
            if (!tool_ && !asksForObject()) {
                hoveredGrip_ = hitTestGripAtScreen(currentMousePos_);
            } else {
                hoveredGrip_.reset();
            }
            if (!hoveredGrip_.has_value()) {
                hoveredEntityId_ = hitTestEntityAtScreen(currentMousePos_, asksForObject());
            } else {
                hoveredEntityId_.reset();
            }
        } else {
            hoveredGrip_.reset();
            hoveredEntityId_.reset();
        }
        updateActiveSnap();
        if (tool_ && !awaitingToolSelection_ && tool_->followsCursor()) {
            tool_->setPickReach(viewport_.pixelsToWorld(pickReach()));
            tool_->onMove(screenToWorld(currentMousePos_));
        }
    }

    const auto worldPos = isPointAcquisitionActive()
        ? effectiveTargetWorldPoint()
        : screenToWorld(currentMousePos_);
    emit cursorWorldPositionChanged(worldPos.x, worldPos.y);
    update();
}

void CanvasWidget::mousePressEvent(QMouseEvent* event) {
    if (gesture_.isPressed()) { // another button gives it up
        menuUnwanted_ = true;
        endGesture();
        event->accept();
        return;
    }
    menuWaits_.reset();
    menuUnwanted_ = false;
    if (canBeginGesture(*event)) {
        beginGesture(event->position());
        event->accept();
        return;
    }
    if (event->button() == Qt::MiddleButton || (panHand_ && event->button() == Qt::LeftButton)) {
        rememberView();
        isPanning_ = true;
        lastMousePos_ = event->position();
        setCursor(Qt::ClosedHandCursor);
        update();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        dropPastChange();
    }
    if (textEditor_ != nullptr && !request_ && event->button() == Qt::LeftButton) {
        finishTextEditing(); // a click beside the text only ends the editing
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton) {
        const QPointF clickPos = event->position();
        currentMousePos_ = clickPos;
        updateActiveSnap();
        if (request_ && !hoveringViewCube_) {
            addRequestedPoint();
            event->accept();
            return;
        }

        if (const auto note = isResting() ? noteAt(clickPos) : std::nullopt) {
            emit noteRequested(*note);
            event->accept();
            return;
        }
        if (event->modifiers() == Qt::ControlModifier && !tool_ && !activeGrip_ && !selectionBoxActive_) {
            if (const auto hit = hitTestEntityAtScreen(clickPos); hit && hyperlinkAt(*hit)) {
                emit hyperlinkRequested(*hit);
                event->accept();
                return;
            }
        }

        // Check ViewCube 90-degree rotation buttons when hovering ViewCube in Model Space
        if (!isPaperSpace() && hoveringViewCube_) {
            if (rollLeftButtonRect().contains(clickPos)) {
                rotateView90(-1);
                event->accept();
                return;
            }
            if (viewCubeFaceRect().contains(clickPos)) {
                turnView({});
                event->accept();
                return;
            }
            if (ucsLabelRect().contains(clickPos)) {
                emit ucsMenuRequested(mapToGlobal(ucsLabelRect().bottomLeft()).toPoint());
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
            setTypedInput({});
        }

        if (activeView_) {
            const auto& view = std::get<core::model::SheetView>(activeView_->geometry);
            if (!view.contains(screenToWorld(clickPos))) {
                leaveSheetView();
            }
            event->accept();
            return;
        }

        if (!hoveringViewCube_) {
            // 1. If currently dragging a grip, commit the grip modification!
            if (missesOnceSnap()) {
                event->accept();
                return;
            }
            if (activeGrip_.has_value() && document_ && undoStack_) {
                placeGrip(effectiveTargetWorldPoint());
                event->accept();
                return;
            }

            // 2. If selection window is active (2nd click of Window/Crossing box)
            if (selectionBoxActive_) {
                const bool shiftHeld = (event->modifiers() & Qt::ShiftModifier) != 0;
                finalizeSelectionWindow(clickPos, shiftHeld);
                event->accept();
                return;
            }

            // 3. If in active drawing/modify tool (not awaiting object selection), commit point
            if (tool_ && !awaitingToolSelection_) {
                if (tool_->takesStrokes()) {
                    stroke_ = {screenToWorld(clickPos)};
                    event->accept();
                    return;
                }
                const auto point = effectiveTargetWorldPoint();
                const auto touch = touch_;
                withActiveTool([&](tools::Tool& t, tools::ToolHost& host) {
                    touch ? t.onTouch(host, *touch) : t.onPoint(host, point);
                });
                event->accept();
                return;
            }

            // 4. In normal selection mode or awaitingToolSelection_:
            //    Check if user clicked on a grip of an already-selected entity
            if (!tool_) {
                if (const auto list = blockListAt(clickPos)) { // in the block editor
                    startDrawTool(tools::ToolKind::BlockListGrip);
                    if (tool_ && !tool_->acquiresPoints()) { // it asks which one
                        withActiveTool([&](tools::Tool& t, tools::ToolHost& host) { t.onPoint(host, *list); });
                    }
                    event->accept();
                    return;
                }
                if (auto gripHit = hitTestGripAtScreen(clickPos)) {
                    using Kind = core::model::BlockGrip::Kind;
                    const auto kind = gripHit->block ? std::optional{gripHit->block->kind} : std::nullopt;
                    if (kind == Kind::Flip) { // done at once
                        const auto* entity = document_->findEntity(gripHit->entityId);
                        changeGeometry(*entity, core::model::applyGripMove(entity->geometry, gripHit->gripIndex, gripHit->worldPos));
                        hoveredGrip_.reset();
                        event->accept();
                        return;
                    }
                    if (kind == Kind::Choice || kind == Kind::Look) {
                        showBlockChoice(*gripHit, event->globalPosition().toPoint());
                        event->accept();
                        return;
                    }
                    activeGrip_ = *gripHit;
                    emit consoleMessageRequested(
                        kind == Kind::Pair    ? tl("** SIZE ** Specify how far the corner or the end goes [or Esc to cancel]:")
                        : kind == Kind::Length  ? tl("** LENGTH ** Specify how far the end goes [or Esc to cancel]:")
                        : kind == Kind::Turn  ? tl("** TURN ** Specify the direction [or Esc to cancel]:")
                        : kind == Kind::Align ? tl("** ALIGN ** Specify the new location, on a line the block turns to it [or Esc to cancel]:")
                        : kind == Kind::Place ? tl("** MOVE ** Specify the new location [or Esc to cancel]:")
                                              : tl("** GRIP STRETCH ** Specify the new location [or Esc to cancel]:")
                    );
                    update();
                    event->accept();
                    return;
                }
            }

            //    Check if user clicked on an entity
            if (auto hitId = hitTestEntityAtScreen(clickPos)) {
                const bool shiftHeld = (event->modifiers() & Qt::ShiftModifier) != 0;
                const auto hit = withGroups({*hitId});
                if (shiftHeld && selection_.contains(*hitId)) {
                    selection_.removeAll(hit);
                } else {
                    std::ranges::for_each(hit, [this](auto id) { selection_.add(id); });
                }
                emit consoleMessageRequested(
                    tl("Objects selected: %1").arg(selection_.size())
                );
                update();
                event->accept();
                return;
            }

            //    Otherwise clicked on empty canvas -> start Window/Crossing selection box!
            selectionBoxActive_ = true;
            selectionBoxStartScreen_ = clickPos;
            selectionBoxStartWorld_ = screenToWorld(clickPos);
            lasso_.clear();
            lassoIsWindow_.reset();
            update();
            event->accept();
            return;
        }
    }

    QWidget::mousePressEvent(event);
}

void CanvasWidget::mouseReleaseEvent(QMouseEvent* event) {
    if (event->button() == Qt::RightButton && gesture_.isPressed()) {
        gesture_.moveTo(event->position());
        const auto side = gesture_.side();
        menuUnwanted_ = gesture_.hasLeftMiddle();
        const auto menuAt = std::exchange(menuWaits_, std::nullopt);
        endGesture();
        event->accept();
        if (side) {
            emit gestureMade(*side);
        } else if (menuAt && !std::exchange(menuUnwanted_, false)) {
            rightClicked(*menuAt, event->modifiers());
        }
        return;
    }
    if (event->button() == Qt::LeftButton && !stroke_.empty()) {
        extendStroke(event->position());
        finishStroke();
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && selectionBoxActive_) {
        // A click begins a box; dragging draws a lasso.
        extendLasso(event->position());
        if (!lasso_.empty()) {
            finalizeLasso((event->modifiers() & Qt::ShiftModifier) != 0);
            event->accept();
            return;
        }
    }
    if (event->button() == Qt::LeftButton && asksForWindow() && request_->points.size() == 1
        && (event->position() - worldToScreen(request_->points.front())).manhattanLength() >= 12.0) {
        currentMousePos_ = event->position(); // dragged from corner to corner
        addRequestedPoint();
        event->accept();
        return;
    }
    if (isPanning_ && panHand_) {
        isPanning_ = false;
        setCursor(Qt::OpenHandCursor);
        update();
        return;
    }
    if (event->button() == Qt::MiddleButton) {
        isPanning_ = false;
        hoveringViewCube_ = !isPaperSpace() && prefs_.viewCube && viewCubeHoverZone().contains(currentMousePos_);
        setCursor(hoveringViewCube_ ? Qt::ArrowCursor : Qt::BlankCursor);
        update();
    }
    QWidget::mouseReleaseEvent(event);
}

void CanvasWidget::mouseDoubleClickEvent(QMouseEvent* event) {
    if (request_ || panHand_ || event->button() == Qt::RightButton) {
        mousePressEvent(event); // two quick clicks
        return;
    }
    if (const auto name = measureAt(event->position()); event->button() == Qt::LeftButton && document_ && !tool_ && !name.empty()) {
        // A table of a block sets the value itself.
        const auto isSet = std::ranges::any_of(document_->ties().choices, [&](const auto& c) { return std::ranges::contains(c.parameters, name); });
        if (!isSet) {
            startTool(tools::makeMeasureValueTool(name));
        }
        event->accept();
        return;
    }
    if (event->button() == Qt::LeftButton && document_ && !tool_ && !activeView_) {
        const auto id = hitTestEntityAtScreen(event->position());
        const auto* entity = id ? document_->findEntity(*id) : nullptr;
        if (entity != nullptr && std::holds_alternative<core::geometry::Table>(entity->geometry)) {
            selectionBoxActive_ = false;
            dropGrip();
            event->accept();
            emit tableEditRequested(*id);
            return;
        }
        if (entity != nullptr && std::holds_alternative<core::geometry::Text>(entity->geometry) && editText(*id)) {
            dropGrip();
            event->accept();
            return;
        }
        const auto* insert = entity != nullptr ? std::get_if<core::model::Insert>(&entity->geometry) : nullptr;
        if (insert != nullptr && insert->block) {
            // The first click selected it, or took its grip.
            selectionBoxActive_ = false;
            dropGrip();
            event->accept();
            emit blockEditRequested(QString::fromStdString(insert->blockName()));
            return; // the document may be another one now
        }
    }
    if (event->button() == Qt::LeftButton && isPaperSpace() && document_ && !tool_ && !activeGrip_) {
        // The first click may have started a selection window.
        selectionBoxActive_ = false;
        const auto point = screenToWorld(event->position());
        const auto objects = document_->queryEntities(core::geometry::BoundingBox::fromTwoPoints(point, point), space_);
        for (const auto* entity : objects | std::views::reverse) {
            if (const auto* view = std::get_if<core::model::SheetView>(&entity->geometry);
                view != nullptr && view->contains(point) && enterSheetView(entity->id)) {
                break;
            }
        }
        event->accept();
        return;
    }
    QWidget::mouseDoubleClickEvent(event); // a second press
}

double CanvasWidget::wheelFactor(const QWheelEvent& event) const noexcept {
    const double step = 1.0 + prefs_.zoomStep / 100.0;
    return (event.angleDelta().y() > 0) != prefs_.wheelReversed ? step : 1.0 / step;
}

void CanvasWidget::wheelEvent(QWheelEvent* event) {
    const QPointF cursorPos = event->position();
    const double zoomFactor = wheelFactor(*event);
    rememberMove();

    if (activeView_) {
        auto& view = std::get<core::model::SheetView>(activeView_->geometry);
        const auto onSheet = screenToWorld(cursorPos);
        const auto held = view.toModel(onSheet); // stays under the cursor
        view.scale = std::clamp(view.scale * zoomFactor, 1e-9, 1e9);
        view.viewCenter = held - (onSheet - view.center) / view.scale;
        ++activeViewRevision_;
        update();
        event->accept();
        return;
    }

    viewport_.zoomAt(cursorPos, zoomFactor);
    zoomTimer_->start();
    placeTextEditor();

    const auto updatedWorld = screenToWorld(cursorPos);
    emit cursorWorldPositionChanged(updatedWorld.x, updatedWorld.y);
    update();
}

bool CanvasWidget::event(QEvent* event) {
    if (event->type() == QEvent::KeyPress) {
        auto* key = static_cast<QKeyEvent*>(event);
        if (key->key() == Qt::Key_Tab || key->key() == Qt::Key_Backtab) {
            handleDynamicKeyPress(key);
            event->accept();
            return true;
        }
    }
    if (event->type() == QEvent::ToolTip) {
        const auto* help = static_cast<QHelpEvent*>(event);
        const auto link = hoveredEntityId_ && !tool_ && !request_ ? hyperlinkAt(*hoveredEntityId_) : nullptr;
        if (link) {
            // The address is always told: the description may say something else.
            QStringList lines;
            for (const auto* text : {&link->description, &link->address, &link->place}) {
                if (!text->empty()) {
                    lines << QString::fromStdString(*text).toHtmlEscaped();
                }
            }
            lines << QStringLiteral("<i>%1</i>").arg(tl("Ctrl+click opens it"));
            QToolTip::showText(help->globalPos(), lines.join(QStringLiteral("<br>")), this);
        } else {
            QToolTip::hideText();
        }
        event->accept();
        return true;
    }
    return QWidget::event(event);
}

std::shared_ptr<const core::model::Hyperlink> CanvasWidget::hyperlinkAt(core::model::EntityId id) const {
    const auto* entity = document_ != nullptr ? document_->findEntity(id) : nullptr;
    return entity != nullptr ? entity->hyperlink : nullptr;
}

void CanvasWidget::keyPressEvent(QKeyEvent* event) {
    if (handleDynamicKeyPress(event)) {
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

bool CanvasWidget::handleDynamicKeyPress(QKeyEvent* event) {
    if (!event || (textEditor_ != nullptr && !request_)) { // the keys are for the text
        return false;
    }
    if (gesture_.isPressed() && event->key() == Qt::Key_Escape) {
        menuUnwanted_ = true;
        endGesture();
        return true;
    }

    if (request_) {
        if (event->modifiers() & Qt::ControlModifier) {
            return false;
        }
        return handleRequestKey(*event);
    }
    if (panHand_) {
        endPanning();
        if (event->key() == Qt::Key_Escape || event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Space) {
            return true;
        }
    }

    if (tool_ && !awaitingToolSelection_ && tool_->wantsText()) {
        return handleTextKeyPress(*event);
    }

    const int key = event->key();
    const Qt::KeyboardModifiers mods = event->modifiers();

    // Ignore Ctrl / Alt shortcuts so standard menus/shortcuts continue to work
    if ((mods & Qt::ControlModifier) || (mods & Qt::AltModifier)) {
        return false;
    }

    if (handleFieldKey(*event)) {
        return true;
    }
    const QString text = event->text();
    if (dynamicInputActive_) {
        if (key == Qt::Key_Escape) {
            setTypedInput({});
            return true;
        }
        if (dynamicInputText_.startsWith(QLatin1Char{'('}) && !text.isEmpty() && text.at(0).isPrint()) {
            setTypedInput(dynamicInputText_ + text); // AutoLISP: with spaces, and letters as they are
            return true;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
            submitDynamicInput();
            return true;
        }
        if (key == Qt::Key_Backspace) {
            setTypedInput(dynamicInputText_.chopped(1));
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
                setTypedInput(
                    dynamicSuggestions_[static_cast<std::size_t>(dynamicSelectedIndex_)].command
                );
            }
            return true;
        }
    } else {
        if (key == Qt::Key_Escape && activeView_) {
            leaveSheetView();
            return true;
        }
        if (key == Qt::Key_Escape) {
            dropPastChange();
            cancelActiveTool();
            return true;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
            if (tool_) {
                finishActiveTool();
            } else if (!activeGrip_.has_value() && !selectionBoxActive_) {
                // Repeat last command on Enter / Space when idle
                emit dynamicCommandSubmitted(QString{});
            }
            return true;
        }
    }

    // Check if the pressed key is a printable command or coordinate character
    if (!text.isEmpty()) {
        const QChar ch = text.at(0);
        const bool isAllowedChar =
            ch.isLetterOrNumber() ||
            ch == QLatin1Char('_') || ch == QLatin1Char('(') ||
            ch == QLatin1Char('-') ||
            ch == QLatin1Char('+') ||
            ch == QLatin1Char('.') ||
            ch == QLatin1Char(',') ||
            ch == QLatin1Char('@') ||
            ch == QLatin1Char('*') ||
            ch == QLatin1Char('/') || ch == QLatin1Char('\'') || ch == QLatin1Char('"') ||
            ch == QChar{0x00b0} || // a degree sign
            ch == QLatin1Char('<');

        if (isAllowedChar) {
            if (!cursorInside_) {
                const QPoint localCursor = mapFromGlobal(QCursor::pos());
                if (rect().contains(localCursor)) {
                    currentMousePos_ = QPointF{localCursor};
                    cursorInside_ = true;
                } else {
                    currentMousePos_ = QPointF{width() * 0.5, height() * 0.5};
                }
            }
            setTypedInput(dynamicInputText_ + text.toUpper());
            setFocus();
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

    // Do not show command suggestions when the user is typing numeric coordinates/lengths
    // ... or a bearing, such as N45E.
    if (tool_ && document_ && document_->units().angle == core::model::AngleFormat::Surveyors
        && tool_->numberKind() != tools::NumberKind::Length) {
        return;
    }
    if (query.at(0).isDigit() || query.startsWith(QLatin1Char('(')) || query.startsWith(QLatin1Char('@')) || query.startsWith(QLatin1Char('-')) ||
        query.startsWith(QLatin1Char('+')) || query.startsWith(QLatin1Char('*'))) {
        return;
    }

    const bool isOption = std::ranges::any_of(promptOptions_, [&](const auto& option) { return option.key == query; });
    if (const auto flag = isPointAcquisitionActive() && !isOption ? tools::snapOfWord(query.toStdString()) : std::nullopt) {
        dynamicSuggestions_.push_back({query, tl("%1 - for one point").arg(osnapLabel(*flag)), static_cast<int>(CadIconId::StatusOSnap), QRectF{}});
        return;
    }
    if (tool_ && (!awaitingToolSelection_ || tool_->choosesWhileSelecting())) {
        for (const auto& [label, key] : promptOptions_) {
            if (!key.isEmpty() && (key == query || label.startsWith(query, Qt::CaseInsensitive))) {
                dynamicSuggestions_.push_back(DynamicSuggestion{key, label, static_cast<int>(CadIconId::CommandLineIcon), QRectF{}});
            }
        }
        // The one typed whole goes first.
        std::ranges::stable_partition(dynamicSuggestions_, [&](const auto& item) { return item.command == query; });
        if (!dynamicSuggestions_.empty()) {
            return;
        }
    }

    constexpr std::size_t kMaxSuggestions = 7;
    const auto utf8Query = query.toStdString();
    for (const auto* info : tools::suggestCommands(tools::standardCommands(), utf8Query, kMaxSuggestions)) {
        const auto toQString = [](std::string_view s) {
            return QString::fromUtf8(s.data(), static_cast<qsizetype>(s.size()));
        };
        const auto title = QString::fromStdString(tools::shownTitle(*info, commandKeys_ ? commandKeys_(toQString(info->name)).toStdString() : std::string{}));
        dynamicSuggestions_.push_back(DynamicSuggestion{
            query.startsWith(QLatin1Char{'_'}) ? QLatin1Char{'_'} + toQString(info->name) : shownCommand(*info),
            core::text::language() == core::text::Language::English
                ? title
                : QStringLiteral("%1   [_%2]").arg(title, toQString(info->name)),
            static_cast<int>(commandIcon(info->name)),
            QRectF{}
        });
    }

    // Commands of scripts come last, so that no built-in one gets longer to
    // type, but always find room; the one typed whole goes first.
    constexpr std::size_t kMaxOwn = 3;
    std::vector<DynamicSuggestion> own;
    for (const auto& command : ownCommands_) {
        if (own.size() < kMaxOwn && command.name.contains(query)) {
            const QString label = command.title.isEmpty() ? command.name : QStringLiteral("%1   [%2]").arg(command.name, command.title);
            const DynamicSuggestion item{command.name, label, static_cast<int>(CadIconId::ScriptRun), QRectF{}};
            own.insert(command.name == query ? own.begin() : own.end(), item);
        }
    }
    dynamicSuggestions_.resize(std::min(dynamicSuggestions_.size(), kMaxSuggestions - own.size()));
    const bool whole = !own.empty() && own.front().command == query;
    dynamicSuggestions_.insert(whole ? dynamicSuggestions_.begin() : dynamicSuggestions_.end(), own.begin(), own.end());
}

QStringList CanvasWidget::suggestedCommands() const {
    QStringList out;
    for (const auto& item : dynamicSuggestions_) {
        out.append(item.command);
    }
    return out;
}

void CanvasWidget::submitDynamicInput() {
    const QString rawInput = dynamicInputText_.trimmed();
    QString cmdToExecute = rawInput;
    if (!dynamicSuggestions_.empty() &&
        dynamicSelectedIndex_ >= 0 &&
        dynamicSelectedIndex_ < static_cast<int>(dynamicSuggestions_.size())) {
        cmdToExecute =
            dynamicSuggestions_[static_cast<std::size_t>(dynamicSelectedIndex_)].command;
    }

    setTypedInput({});
    update();

    // A choice picked by its name or from the list.
    const bool choice = tool_ && std::ranges::any_of(promptOptions_, [&](const auto& option) {
        return !option.key.isEmpty() && option.key == cmdToExecute;
    });
    if (tool_ ? handleToolTypedInput(choice ? cmdToExecute : rawInput) : snapOnceByWord(rawInput.toUpper())) {
        return;
    }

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

} // namespace pongocad::ui

namespace pongocad::ui {

bool CanvasWidget::selectToo(std::span<const core::model::EntityId> ids) {
    std::vector<core::model::EntityId> all{selection_.ids().begin(), selection_.ids().end()};
    const auto before = all.size();
    std::ranges::copy_if(ids, std::back_inserter(all), [this](auto id) {
        const auto* entity = document_ != nullptr ? document_->findEntity(id) : nullptr;
        return entity != nullptr && canBeSelected(*entity);
    });
    if (all.size() == before) {
        return false;
    }
    setSelection(all);
    return true;
}

void CanvasWidget::setSelection(std::span<const core::model::EntityId> ids) {
    selection_.clear();
    if (document_) {
        for (const auto id : ids) {
            if (document_->findEntity(id) != nullptr) {
                selection_.add(id);
            }
        }
    }
    hoveredGrip_.reset();
    dropGrip();
    update();
}

} // namespace pongocad::ui

// --- Object snap tracking and Extension (stage 6) ---------------------------

namespace pongocad::ui {

bool CanvasWidget::isObjectTrackingEnabled() const noexcept {
    return prefs_.tracking;
}

void CanvasWidget::setObjectTrackingEnabled(bool enabled) {
    prefs_.tracking = enabled;
    if (!enabled && !snapEngine_.settings().extension) {
        trackingPoints_.clear();
    }
    updateActiveSnap();
    preferenceSet();
}

std::span<const core::snap::TrackedPoint> CanvasWidget::trackingPoints() const noexcept {
    return trackingPoints_.points();
}

void CanvasWidget::acquireTrackingPoint(const core::geometry::Vec2& point) {
    const double tolerance = viewport_.pixelsPerUnit() > 0.0 ? viewport_.pixelsToWorld(1.0) : 1e-6;
    core::snap::TrackedPoint tracked{point, {}};
    if (document_) {
        tracked.extensions = core::snap::extensionDirectionsAt(*document_, point, tolerance);
    }
    trackingPoints_.toggle(tracked, tolerance);
    pendingAcquire_.reset();
}

void CanvasWidget::holdCurve(const core::snap::HeldCurve& curve) {
    core::snap::holdCurve(heldCurves_, curve);
}

/// Resting on a line or an arc keeps it for the Parallel and Apparent Intersection modes.
void CanvasWidget::updateHeldCurves(const core::geometry::Vec2& rawWorld, double apertureWorld) {
    const auto settings = snapNow();
    // At an end or a crossing it would be a guess which of the lines is meant.
    const bool atCorner = currentSnap_.type == core::snap::SnapType::Endpoint || currentSnap_.type == core::snap::SnapType::Intersection;
    const bool wanted = settings.osnapEnabled && (settings.parallel || settings.apparentIntersection) && !atCorner;
    const auto under = wanted ? core::snap::curveAt(*document_, rawWorld, 0.5 * apertureWorld) : std::nullopt;
    if (!under) {
        holdTimer_->stop();
        restingOn_.reset();
    } else if (!restingOn_ || !restingOn_->sameAs(*under)) {
        restingOn_ = under;
        holdTimer_->start();
    }
}

void CanvasWidget::updateTracking(const core::geometry::Vec2& rawWorld, double apertureWorld) {
    trackingHit_.reset();
    const auto settings = snapNow();
    updateHeldCurves(rawWorld, apertureWorld);
    if (!settings.osnapEnabled) {
        acquireTimer_->stop();
        pendingAcquire_.reset();
        return;
    }
    const bool tracking = prefs_.tracking && !onceSnap_;
    const bool acquiring = tracking || settings.extension;

    // Resting on an exact OSNAP point starts (or keeps) the acquire timer.
    const bool exact = currentSnap_.isValid() && currentSnap_.type != core::snap::SnapType::Grid
        && currentSnap_.type != core::snap::SnapType::Nearest;
    if (exact) {
        if (acquiring && (!pendingAcquire_ || pendingAcquire_->distanceTo(currentSnap_.point) > 1e-9)) {
            pendingAcquire_ = currentSnap_.point;
            acquireTimer_->start();
        }
        return; // the OSNAP point itself wins over tracking
    }
    acquireTimer_->stop();
    pendingAcquire_.reset();

    if (settings.apparentIntersection) {
        trackingHit_ = core::snap::findApparentIntersection(heldCurves_, rawWorld, apertureWorld);
        if (trackingHit_) {
            return;
        }
    }
    core::snap::TrackingOptions options;
    options.alignment = tracking;
    options.extension = settings.extension;
    options.polarStepDegrees = prefs_.polar ? prefs_.polarStep : 0.0;
    options.axisDegrees = document_->ucs().angle.degrees();
    if (settings.parallel) {
        options.parallelTo = heldCurves_;
        options.from = referencePoint();
    }
    trackingHit_ = core::snap::findTracking(trackingPoints_.points(), rawWorld, apertureWorld, options);
}

} // namespace pongocad::ui
