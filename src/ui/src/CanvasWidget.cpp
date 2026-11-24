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

void CanvasWidget::setDocumentAndUndoStack(
    core::model::Document* document,
    core::commands::UndoStack* undoStack
) noexcept {
    document_ = document;
    undoStack_ = undoStack;
    update();
}

bool CanvasWidget::isOrthoEnabled() const noexcept {
    return orthoEnabled_;
}

void CanvasWidget::setOrthoEnabled(bool enabled) {
    orthoEnabled_ = enabled;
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

ActiveDrawTool CanvasWidget::activeDrawTool() const noexcept {
    return activeTool_;
}

const std::vector<core::model::EntityId>& CanvasWidget::selectedEntityIds() const noexcept {
    return selectedIds_;
}

bool CanvasWidget::isEntitySelected(core::model::EntityId id) const noexcept {
    return std::find(selectedIds_.begin(), selectedIds_.end(), id) != selectedIds_.end();
}

void CanvasWidget::pruneInvalidSelections() {
    if (!document_) {
        selectedIds_.clear();
        return;
    }
    std::erase_if(selectedIds_, [this](core::model::EntityId id) {
        return document_->findEntity(id) == nullptr;
    });
    if (hoveredEntityId_.has_value() && document_->findEntity(*hoveredEntityId_) == nullptr) {
        hoveredEntityId_.reset();
    }
    if (activeGrip_.has_value() && document_->findEntity(activeGrip_->entityId) == nullptr) {
        activeGrip_.reset();
    }
}

void CanvasWidget::clearSelection() {
    selectedIds_.clear();
    hoveredGrip_.reset();
    activeGrip_.reset();
    selectionBoxActive_ = false;
    update();
}

void CanvasWidget::selectAll() {
    selectedIds_.clear();
    if (!document_) {
        return;
    }
    for (const auto& entity : document_->entities()) {
        if (const auto* layer = document_->findLayer(entity.layerId)) {
            if (!layer->visible || layer->frozen || layer->locked) {
                continue;
            }
        }
        selectedIds_.push_back(entity.id);
    }
    emit consoleMessageRequested(
        QStringLiteral("Zaznaczono wszystkie obiekty (%1).").arg(selectedIds_.size())
    );
    update();
}

void CanvasWidget::eraseSelection() {
    pruneInvalidSelections();
    if (selectedIds_.empty()) {
        startDrawTool(ActiveDrawTool::Erase);
        return;
    }
    if (document_ && undoStack_) {
        const std::size_t count = selectedIds_.size();
        undoStack_->executeAndPush(
            std::make_unique<core::commands::RemoveEntitiesCommand>(
                selectedIds_,
                "WYMAŻ"
            ),
            *document_
        );
        selectedIds_.clear();
        activeGrip_.reset();
        hoveredGrip_.reset();
        activeTool_ = ActiveDrawTool::None;
        awaitingToolSelection_ = false;
        emit consoleMessageRequested(
            QStringLiteral("WYMAŻ Usunięto obiektów: %1").arg(count)
        );
        update();
    }
}

void CanvasWidget::explodeSelection() {
    pruneInvalidSelections();
    if (!document_ || !undoStack_) {
        return;
    }
    if (selectedIds_.empty()) {
        emit consoleMessageRequested(
            QStringLiteral("ROZBIJ Najpierw zaznacz polilinie, prostokąty lub wieloboki do rozbicia.")
        );
        return;
    }

    std::vector<core::model::EntityId> toRemove;
    std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> toAdd;

    for (const auto id : selectedIds_) {
        const auto* entity = document_->findEntity(id);
        if (!entity) {
            continue;
        }
        auto parts = core::model::explodeGeometry(entity->geometry);
        if (!parts.empty()) {
            toRemove.push_back(id);
            for (auto& part : parts) {
                toAdd.push_back(core::commands::AddEntitiesCommand::NewEntitySpec{
                    std::move(part),
                    entity->layerId,
                    entity->color
                });
            }
        }
    }

    if (toRemove.empty()) {
        emit consoleMessageRequested(
            QStringLiteral("ROZBIJ Żaden z wybranych obiektów nie może zostać rozbity.")
        );
        return;
    }

    const std::size_t explodedCount = toRemove.size();
    const std::size_t createdCount = toAdd.size();
    undoStack_->executeAndPush(
        std::make_unique<core::commands::ReplaceEntitiesCommand>(
             std::move(toRemove),
            std::move(toAdd),
            "ROZBIJ"
        ),
        *document_
    );
    clearSelection();
    emit consoleMessageRequested(
        QStringLiteral("ROZBIJ Rozbito obiektów: %1 (utworzono %2 segmentów).")
            .arg(explodedCount)
            .arg(createdCount)
    );
}

void CanvasWidget::applyLayerToSelection(core::model::LayerId layerId) {
    pruneInvalidSelections();
    if (!document_ || !undoStack_ || selectedIds_.empty()) {
        return;
    }
    std::vector<core::model::Entity> before;
    std::vector<core::model::Entity> after;
    for (const auto id : selectedIds_) {
        if (const auto* entity = document_->findEntity(id)) {
            if (entity->layerId != layerId) {
                before.push_back(*entity);
                auto modified = *entity;
                modified.layerId = layerId;
                after.push_back(std::move(modified));
            }
        }
    }
    if (!after.empty()) {
        undoStack_->executeAndPush(
            std::make_unique<core::commands::ModifyEntitiesCommand>(
                std::move(before),
                std::move(after),
                "Zmiana warstwy"
            ),
            *document_
        );
        update();
    }
}

void CanvasWidget::applyColorToSelection(core::model::ColorRgb color) {
    pruneInvalidSelections();
    if (!document_ || !undoStack_ || selectedIds_.empty()) {
        return;
    }
    std::vector<core::model::Entity> before;
    std::vector<core::model::Entity> after;
    for (const auto id : selectedIds_) {
        if (const auto* entity = document_->findEntity(id)) {
            if (entity->color != color) {
                before.push_back(*entity);
                auto modified = *entity;
                modified.color = color;
                after.push_back(std::move(modified));
            }
        }
    }
    if (!after.empty()) {
        undoStack_->executeAndPush(
            std::make_unique<core::commands::ModifyEntitiesCommand>(
                std::move(before),
                std::move(after),
                "Zmiana koloru"
            ),
            *document_
        );
        update();
    }
}

const core::snap::SnapSettings& CanvasWidget::snapSettings() const noexcept {
    return snapEngine_.settings();
}

void CanvasWidget::setSnapSettings(const core::snap::SnapSettings& settings) {
    snapEngine_.setSettings(settings);
    updateActiveSnap();
    update();
}

bool CanvasWidget::isOsnapEnabled() const noexcept {
    return snapEngine_.isEnabled();
}

void CanvasWidget::setOsnapEnabled(bool enabled) {
    snapEngine_.setEnabled(enabled);
    updateActiveSnap();
    update();
}

bool CanvasWidget::isGridSnapEnabled() const noexcept {
    return snapEngine_.settings().gridSnapEnabled;
}

void CanvasWidget::setGridSnapEnabled(bool enabled) {
    auto s = snapEngine_.settings();
    s.gridSnapEnabled = enabled;
    snapEngine_.setSettings(s);
    updateActiveSnap();
    update();
}

bool CanvasWidget::isPolarTrackingEnabled() const noexcept {
    return polarTrackingEnabled_;
}

void CanvasWidget::setPolarTrackingEnabled(bool enabled) {
    polarTrackingEnabled_ = enabled;
    update();
}

double CanvasWidget::polarStepDegrees() const noexcept {
    return polarStepDegrees_;
}

void CanvasWidget::setPolarStepDegrees(double degrees) {
    polarStepDegrees_ = std::clamp(degrees, 1.0, 180.0);
    update();
}

bool CanvasWidget::isPointAcquisitionActive() const noexcept {
    if (paperSpaceMode_ || selectionBoxActive_ || awaitingToolSelection_) {
        return false;
    }
    if (activeTool_ == ActiveDrawTool::Erase) {
        return false;
    }
    if (activeTool_ == ActiveDrawTool::Offset && !offsetTargetId_.has_value()) {
        return false;
    }
    return activeTool_ != ActiveDrawTool::None || activeGrip_.has_value();
}

void CanvasWidget::updateActiveSnap() {
    currentSnap_ = {};
    if (!document_ || pixelsPerUnit_ <= 0.0 || !isPointAcquisitionActive()) {
        return;
    }

    const auto rawWorld = screenToWorld(currentMousePos_);
    const double apertureWorld = 11.0 / pixelsPerUnit_;

    std::optional<core::geometry::Vec2> refPt{};
    if (!toolPoints_.empty()) {
        refPt = toolPoints_.back();
    } else if (activeGrip_.has_value()) {
        refPt = activeGrip_->worldPos;
    }

    constexpr double kBaseMinorWorld = 10.0;
    constexpr double kMinMinorPx = 14.0;
    const double rawScale = kMinMinorPx / (kBaseMinorWorld * pixelsPerUnit_);
    const double exponent = std::ceil(std::log(rawScale) / std::log(5.0));
    const double minorStepWorld = kBaseMinorWorld * std::pow(5.0, exponent);

    currentSnap_ = snapEngine_.findBestSnap(
        *document_,
        rawWorld,
        apertureWorld,
        refPt,
        minorStepWorld
    );
}

void CanvasWidget::promptModifyBasePoint() {
    switch (activeTool_) {
        case ActiveDrawTool::Move:
            emit consoleMessageRequested(QStringLiteral("PRZESUŃ Określ punkt bazowy:"));
            break;
        case ActiveDrawTool::Copy:
            emit consoleMessageRequested(QStringLiteral("KOPIUJ Określ punkt bazowy:"));
            break;
        case ActiveDrawTool::Rotate:
            emit consoleMessageRequested(QStringLiteral("OBRÓĆ Określ punkt bazowy obrotu:"));
            break;
        case ActiveDrawTool::Scale:
            emit consoleMessageRequested(QStringLiteral("SKALA Określ punkt bazowy skali:"));
            break;
        case ActiveDrawTool::Mirror:
            emit consoleMessageRequested(QStringLiteral("LUSTRO Określ pierwszy punkt linii odbicia:"));
            break;
        default:
            break;
    }
}

void CanvasWidget::startDrawTool(ActiveDrawTool tool) {
    pruneInvalidSelections();
    activeTool_ = tool;
    toolPoints_.clear();
    awaitingToolSelection_ = false;
    offsetTargetId_.reset();
    activeGrip_.reset();
    selectionBoxActive_ = false;
    dynamicInputActive_ = false;
    dynamicInputText_.clear();
    dynamicSuggestions_.clear();

    const bool isModifySelectionTool =
        (tool == ActiveDrawTool::Move ||
         tool == ActiveDrawTool::Copy ||
         tool == ActiveDrawTool::Rotate ||
         tool == ActiveDrawTool::Scale ||
         tool == ActiveDrawTool::Mirror ||
         tool == ActiveDrawTool::Erase);

    if (isModifySelectionTool) {
        if (tool == ActiveDrawTool::Erase && !selectedIds_.empty()) {
            eraseSelection();
            return;
        }
        if (selectedIds_.empty()) {
            awaitingToolSelection_ = true;
            emit consoleMessageRequested(
                QStringLiteral("Wybierz obiekty (kliknij lub zaznacz oknem, po czym naciśnij Enter/Prawoklik):")
            );
        } else {
            promptModifyBasePoint();
        }
    } else if (tool == ActiveDrawTool::Offset) {
        if (selectedIds_.size() == 1) {
            offsetTargetId_ = selectedIds_.front();
            emit consoleMessageRequested(
                QStringLiteral("ODSUNIĘCIE (d = %1) Określ punkt po stronie odsunięcia lub wpisz nową odległość:")
                    .arg(offsetDistance_, 0, 'f', 2)
            );
        } else {
            emit consoleMessageRequested(
                QStringLiteral("ODSUNIĘCIE (d = %1) Wybierz obiekt do odsunięcia lub wpisz odległość:")
                    .arg(offsetDistance_, 0, 'f', 2)
            );
        }
    }
    update();
}

void CanvasWidget::finishActiveTool() {
    if (awaitingToolSelection_) {
        pruneInvalidSelections();
        if (selectedIds_.empty()) {
            activeTool_ = ActiveDrawTool::None;
            awaitingToolSelection_ = false;
            emit consoleMessageRequested(QStringLiteral("Polecenie: <Brak wybranych obiektów>"));
            update();
            return;
        }
        awaitingToolSelection_ = false;
        if (activeTool_ == ActiveDrawTool::Erase) {
            eraseSelection();
            return;
        }
        promptModifyBasePoint();
        update();
        return;
    }

    if (activeTool_ == ActiveDrawTool::Polyline && toolPoints_.size() >= 2) {
        core::geometry::Polyline poly;
        poly.closed = false;
        poly.vertices.reserve(toolPoints_.size());
        for (const auto& pt : toolPoints_) {
            poly.vertices.emplace_back(pt, 0.0);
        }
        commitEntity(std::move(poly), "PLINIA");
        emit consoleMessageRequested(QStringLiteral("Polecenie: <PLINIA zakończona>"));
    } else if (activeTool_ != ActiveDrawTool::None) {
        emit consoleMessageRequested(QStringLiteral("Polecenie:"));
    }
    activeTool_ = ActiveDrawTool::None;
    toolPoints_.clear();
    awaitingToolSelection_ = false;
    offsetTargetId_.reset();
    update();
}

void CanvasWidget::cancelActiveTool() {
    if (activeGrip_.has_value()) {
        activeGrip_.reset();
        emit consoleMessageRequested(QStringLiteral("Polecenie: *Edycja uchwytu anulowana*"));
        update();
        return;
    }
    if (selectionBoxActive_) {
        selectionBoxActive_ = false;
        update();
        return;
    }
    if (activeTool_ == ActiveDrawTool::Polyline && toolPoints_.size() >= 2) {
        finishActiveTool();
        return;
    }
    if (activeTool_ != ActiveDrawTool::None) {
        activeTool_ = ActiveDrawTool::None;
        toolPoints_.clear();
        awaitingToolSelection_ = false;
        offsetTargetId_.reset();
        emit consoleMessageRequested(QStringLiteral("Polecenie: *Anulowano*"));
        update();
        return;
    }
    if (!selectedIds_.empty()) {
        clearSelection();
        emit consoleMessageRequested(QStringLiteral("Polecenie: *Odznaczono obiekty*"));
    }
}

void CanvasWidget::commitEntity(core::model::EntityGeometry geom, const char* description) {
    if (document_ && undoStack_) {
        undoStack_->executeAndPush(
            std::make_unique<core::commands::AddEntityCommand>(
                std::move(geom),
                std::string{description}
            ),
            *document_
        );
    } else if (document_) {
        document_->addEntity(std::move(geom));
    }
}

core::geometry::Vec2 CanvasWidget::effectiveTargetWorldPoint() const noexcept {
    polarGuideActive_ = false;

    // 1. Exact geometric OSNAP takes highest priority when active
    if (isPointAcquisitionActive() &&
        currentSnap_.isValid() &&
        currentSnap_.type != core::snap::SnapType::Grid) {
        return currentSnap_.point;
    }

    core::geometry::Vec2 rawWorld = screenToWorld(currentMousePos_);
    if (isPointAcquisitionActive() &&
        currentSnap_.type == core::snap::SnapType::Grid) {
        rawWorld = currentSnap_.point;
    }

    std::optional<core::geometry::Vec2> baseOpt{};
    if (!toolPoints_.empty() &&
        (activeTool_ == ActiveDrawTool::Line ||
         activeTool_ == ActiveDrawTool::Polyline ||
         activeTool_ == ActiveDrawTool::Move ||
         activeTool_ == ActiveDrawTool::Copy ||
         activeTool_ == ActiveDrawTool::Mirror)) {
        baseOpt = toolPoints_.back();
    } else if (activeGrip_.has_value()) {
        baseOpt = activeGrip_->worldPos;
    }

    if (baseOpt.has_value()) {
        const auto& base = *baseOpt;
        if (orthoEnabled_) {
            const double dx = rawWorld.x - base.x;
            const double dy = rawWorld.y - base.y;
            if (std::abs(dx) >= std::abs(dy)) {
                rawWorld.y = base.y;
            } else {
                rawWorld.x = base.x;
            }
        } else if (polarTrackingEnabled_ && polarStepDegrees_ > 0.0) {
            const auto delta = rawWorld - base;
            const double dist = delta.length();
            if (dist > core::geometry::kDefaultEps) {
                const double rawDeg = delta.angle().normalizedTwoPi().degrees();
                const double nearestMultiple =
                    std::round(rawDeg / polarStepDegrees_) * polarStepDegrees_;
                const double diffDeg = std::abs(rawDeg - nearestMultiple);
                if (diffDeg <= 3.5 || std::abs(diffDeg - 360.0) <= 3.5) {
                    const double normDeg = std::fmod(nearestMultiple + 360.0, 360.0);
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

void CanvasWidget::handleToolPointCommitted(const core::geometry::Vec2& worldPt) {
    pruneInvalidSelections();

    switch (activeTool_) {
        case ActiveDrawTool::None:
        case ActiveDrawTool::Erase:
            break;

        case ActiveDrawTool::Line: {
            if (!toolPoints_.empty()) {
                const auto prevPt = toolPoints_.back();
                if (!core::geometry::areClose(prevPt, worldPt)) {
                    commitEntity(core::geometry::LineSegment{prevPt, worldPt}, "LINIA");
                }
            }
            toolPoints_.push_back(worldPt);
            emit consoleMessageRequested(
                QStringLiteral("Określ następny punkt lub [Enter/Esc aby zakończyć]:")
            );
            break;
        }

        case ActiveDrawTool::Polyline: {
            toolPoints_.push_back(worldPt);
            emit consoleMessageRequested(
                QStringLiteral("Określ następny punkt lub [Zamknij (Z)/Zakończ (Enter)]:")
            );
            break;
        }

        case ActiveDrawTool::Rectangle: {
            if (toolPoints_.empty()) {
                toolPoints_.push_back(worldPt);
                emit consoleMessageRequested(
                    QStringLiteral("Określ drugi narożnik lub wpisz wymiary [szerokość,wysokość]:")
                );
            } else {
                const auto cornerA = toolPoints_.front();
                if (!core::geometry::areClose(cornerA, worldPt)) {
                    commitEntity(
                        core::geometry::Polyline::makeRectangle(cornerA, worldPt),
                        "PROSTOKĄT"
                    );
                }
                activeTool_ = ActiveDrawTool::None;
                toolPoints_.clear();
                emit consoleMessageRequested(QStringLiteral("Polecenie:"));
            }
            break;
        }

        case ActiveDrawTool::Polygon: {
            if (toolPoints_.empty()) {
                toolPoints_.push_back(worldPt);
                emit consoleMessageRequested(
                    QStringLiteral("Określ promień wieloboku:")
                );
            } else {
                const auto center = toolPoints_.front();
                const double r = center.distanceTo(worldPt);
                if (r > core::geometry::kDefaultEps) {
                    const auto angle = (worldPt - center).angle();
                    commitEntity(
                        core::geometry::Polyline::makeRegularPolygon(center, r, 6, angle, true),
                        "WIELOBOK"
                    );
                }
                activeTool_ = ActiveDrawTool::None;
                toolPoints_.clear();
                emit consoleMessageRequested(QStringLiteral("Polecenie:"));
            }
            break;
        }

        case ActiveDrawTool::Circle: {
            if (toolPoints_.empty()) {
                toolPoints_.push_back(worldPt);
                emit consoleMessageRequested(
                    QStringLiteral("Określ promień okręgu:")
                );
            } else {
                const auto center = toolPoints_.front();
                const double r = center.distanceTo(worldPt);
                if (r > core::geometry::kDefaultEps) {
                    commitEntity(core::geometry::Circle{center, r}, "OKRĄG");
                }
                activeTool_ = ActiveDrawTool::None;
                toolPoints_.clear();
                emit consoleMessageRequested(QStringLiteral("Polecenie:"));
            }
            break;
        }

        case ActiveDrawTool::Arc: {
            toolPoints_.push_back(worldPt);
            if (toolPoints_.size() == 1) {
                emit consoleMessageRequested(QStringLiteral("Określ drugi punkt łuku:"));
            } else if (toolPoints_.size() == 2) {
                emit consoleMessageRequested(QStringLiteral("Określ punkt końcowy łuku:"));
            } else if (toolPoints_.size() >= 3) {
                if (auto arcOpt = core::geometry::Arc::fromThreePoints(
                        toolPoints_[0], toolPoints_[1], toolPoints_[2])) {
                    commitEntity(*arcOpt, "ŁUK");
                }
                activeTool_ = ActiveDrawTool::None;
                toolPoints_.clear();
                emit consoleMessageRequested(QStringLiteral("Polecenie:"));
            }
            break;
        }

        case ActiveDrawTool::Move: {
            if (toolPoints_.empty()) {
                toolPoints_.push_back(worldPt);
                emit consoleMessageRequested(
                    QStringLiteral("PRZESUŃ Określ drugi punkt przemieszczenia lub wpisz odległość:")
                );
            } else if (document_ && undoStack_) {
                const auto delta = worldPt - toolPoints_.front();
                std::vector<core::model::Entity> before;
                std::vector<core::model::Entity> after;
                for (const auto id : selectedIds_) {
                    if (const auto* entity = document_->findEntity(id)) {
                        before.push_back(*entity);
                        auto updated = *entity;
                        updated.geometry = core::model::translateGeometry(entity->geometry, delta);
                        after.push_back(std::move(updated));
                    }
                }
                if (!after.empty()) {
                    undoStack_->executeAndPush(
                        std::make_unique<core::commands::ModifyEntitiesCommand>(
                            std::move(before),
                            std::move(after),
                            "PRZESUŃ"
                        ),
                        *document_
                    );
                }
                activeTool_ = ActiveDrawTool::None;
                toolPoints_.clear();
                emit consoleMessageRequested(QStringLiteral("Polecenie:"));
            }
            break;
        }

        case ActiveDrawTool::Copy: {
            if (toolPoints_.empty()) {
                toolPoints_.push_back(worldPt);
                emit consoleMessageRequested(
                    QStringLiteral("KOPIUJ Określ drugi punkt [lub Enter/Esc aby zakończyć]:")
                );
            } else if (document_ && undoStack_) {
                const auto delta = worldPt - toolPoints_.front();
                std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> specs;
                for (const auto id : selectedIds_) {
                    if (const auto* entity = document_->findEntity(id)) {
                        specs.push_back(core::commands::AddEntitiesCommand::NewEntitySpec{
                            core::model::translateGeometry(entity->geometry, delta),
                            entity->layerId,
                            entity->color
                        });
                    }
                }
                if (!specs.empty()) {
                    undoStack_->executeAndPush(
                        std::make_unique<core::commands::AddEntitiesCommand>(
                            std::move(specs),
                            "KOPIUJ"
                        ),
                        *document_
                    );
                }
                emit consoleMessageRequested(
                    QStringLiteral("KOPIUJ Określ kolejny punkt wstawienia [lub Enter/Esc aby zakończyć]:")
                );
            }
            break;
        }

        case ActiveDrawTool::Rotate: {
            if (toolPoints_.empty()) {
                toolPoints_.push_back(worldPt);
                emit consoleMessageRequested(
                    QStringLiteral("OBRÓĆ Określ kąt obrotu kursorem lub wpisz kąt w stopniach:")
                );
            } else if (document_ && undoStack_) {
                const auto basePt = toolPoints_.front();
                const auto deltaAngle = (worldPt - basePt).angle();
                std::vector<core::model::Entity> before;
                std::vector<core::model::Entity> after;
                for (const auto id : selectedIds_) {
                    if (const auto* entity = document_->findEntity(id)) {
                        before.push_back(*entity);
                        auto updated = *entity;
                        updated.geometry = core::model::rotateGeometry(
                            entity->geometry, basePt, deltaAngle
                        );
                        after.push_back(std::move(updated));
                    }
                }
                if (!after.empty()) {
                    undoStack_->executeAndPush(
                        std::make_unique<core::commands::ModifyEntitiesCommand>(
                            std::move(before),
                            std::move(after),
                            "OBRÓĆ"
                        ),
                        *document_
                    );
                }
                activeTool_ = ActiveDrawTool::None;
                toolPoints_.clear();
                emit consoleMessageRequested(QStringLiteral("Polecenie:"));
            }
            break;
        }

        case ActiveDrawTool::Scale: {
            if (toolPoints_.empty()) {
                toolPoints_.push_back(worldPt);
                emit consoleMessageRequested(
                    QStringLiteral("SKALA Określ współczynnik skali (np. 2 lub 0.5) lub wskaż odległość:")
                );
            } else if (document_ && undoStack_) {
                const auto basePt = toolPoints_.front();
                const double dist = basePt.distanceTo(worldPt);
                const double factor = std::clamp(dist / 50.0, 0.05, 100.0);
                std::vector<core::model::Entity> before;
                std::vector<core::model::Entity> after;
                for (const auto id : selectedIds_) {
                    if (const auto* entity = document_->findEntity(id)) {
                        before.push_back(*entity);
                        auto updated = *entity;
                        updated.geometry = core::model::scaleGeometry(
                            entity->geometry, basePt, factor
                        );
                        after.push_back(std::move(updated));
                    }
                }
                if (!after.empty()) {
                    undoStack_->executeAndPush(
                        std::make_unique<core::commands::ModifyEntitiesCommand>(
                            std::move(before),
                            std::move(after),
                            "SKALA"
                        ),
                        *document_
                    );
                }
                activeTool_ = ActiveDrawTool::None;
                toolPoints_.clear();
                emit consoleMessageRequested(QStringLiteral("Polecenie:"));
            }
            break;
        }

        case ActiveDrawTool::Mirror: {
            if (toolPoints_.empty()) {
                toolPoints_.push_back(worldPt);
                emit consoleMessageRequested(
                    QStringLiteral("LUSTRO Określ drugi punkt linii odbicia:")
                );
            } else if (document_ && undoStack_) {
                const auto p1 = toolPoints_.front();
                if (!core::geometry::areClose(p1, worldPt)) {
                    std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> specs;
                    for (const auto id : selectedIds_) {
                        if (const auto* entity = document_->findEntity(id)) {
                            specs.push_back(core::commands::AddEntitiesCommand::NewEntitySpec{
                                core::model::mirrorGeometry(entity->geometry, p1, worldPt),
                                entity->layerId,
                                entity->color
                            });
                        }
                    }
                    if (!specs.empty()) {
                        undoStack_->executeAndPush(
                            std::make_unique<core::commands::AddEntitiesCommand>(
                                std::move(specs),
                                "LUSTRO"
                            ),
                            *document_
                        );
                    }
                }
                activeTool_ = ActiveDrawTool::None;
                toolPoints_.clear();
                emit consoleMessageRequested(QStringLiteral("Polecenie:"));
            }
            break;
        }

        case ActiveDrawTool::Offset: {
            if (!offsetTargetId_.has_value()) {
                if (auto hitId = hitTestEntityAtScreen(worldToScreen(worldPt))) {
                    offsetTargetId_ = *hitId;
                    emit consoleMessageRequested(
                        QStringLiteral("ODSUNIĘCIE (d = %1) Określ punkt po stronie odsunięcia lub wpisz odległość:")
                            .arg(offsetDistance_, 0, 'f', 2)
                    );
                } else {
                    emit consoleMessageRequested(
                        QStringLiteral("ODSUNIĘCIE Kliknij bezpośrednio w obiekt (linię, okrąg, łuk, prostokąt):")
                    );
                }
            } else if (document_ && undoStack_) {
                if (const auto* entity = document_->findEntity(*offsetTargetId_)) {
                    if (auto offsetGeom = core::model::offsetGeometry(
                            entity->geometry, offsetDistance_, worldPt)) {
                        std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> specs{
                            core::commands::AddEntitiesCommand::NewEntitySpec{
                                std::move(*offsetGeom),
                                entity->layerId,
                                entity->color
                            }
                        };
                        undoStack_->executeAndPush(
                            std::make_unique<core::commands::AddEntitiesCommand>(
                                std::move(specs),
                                "ODSUNIĘCIE"
                            ),
                            *document_
                        );
                    }
                }
                offsetTargetId_.reset();
                emit consoleMessageRequested(
                    QStringLiteral("ODSUNIĘCIE (d = %1) Wybierz kolejny obiekt do odsunięcia [lub Enter/Esc]:")
                        .arg(offsetDistance_, 0, 'f', 2)
                );
            }
            break;
        }
    }
    update();
}

bool CanvasWidget::handleToolTypedInput(const QString& input) {
    if (activeTool_ == ActiveDrawTool::None && !activeGrip_.has_value()) {
        return false;
    }

    const QString trimmed = input.trimmed().toUpper();
    if (trimmed.isEmpty()) {
        finishActiveTool();
        return true;
    }

    // Close polyline with 'Z' (Zamknij) or 'C' (Close)
    if (activeTool_ == ActiveDrawTool::Polyline &&
        (trimmed == QStringLiteral("Z") || trimmed == QStringLiteral("C")) &&
        toolPoints_.size() >= 3) {
        core::geometry::Polyline poly;
        poly.closed = true;
        for (const auto& pt : toolPoints_) {
            poly.vertices.emplace_back(pt, 0.0);
        }
        commitEntity(std::move(poly), "PLINIA");
        activeTool_ = ActiveDrawTool::None;
        toolPoints_.clear();
        emit consoleMessageRequested(QStringLiteral("Polecenie: <PLINIA zamknięta>"));
        update();
        return true;
    }

    // 1. Relative polar input: @dist<angle_deg or dist<angle_deg
    if (trimmed.contains(QLatin1Char('<')) && !toolPoints_.empty()) {
        QString clean = trimmed;
        if (clean.startsWith(QLatin1Char('@'))) {
            clean.remove(0, 1);
        }
        const QStringList parts = clean.split(QLatin1Char('<'));
        if (parts.size() == 2) {
            bool okDist = false;
            bool okAng = false;
            const double dist = parts[0].toDouble(&okDist);
            const double deg = parts[1].toDouble(&okAng);
            if (okDist && okAng) {
                const auto offset = core::geometry::Vec2::fromPolar(
                    dist,
                    core::geometry::Angle::fromDegrees(deg)
                );
                handleToolPointCommitted(toolPoints_.back() + offset);
                return true;
            }
        }
    }

    // 2. Coordinate pair: @dx,dy or x,y
    if (trimmed.contains(QLatin1Char(','))) {
        const bool isRelative =
            trimmed.startsWith(QLatin1Char('@')) ||
            (activeTool_ == ActiveDrawTool::Rectangle && !toolPoints_.empty()) ||
            ((activeTool_ == ActiveDrawTool::Move || activeTool_ == ActiveDrawTool::Copy) && !toolPoints_.empty());
        QString clean = trimmed;
        if (clean.startsWith(QLatin1Char('@'))) {
            clean.remove(0, 1);
        }
        const QStringList parts = clean.split(QLatin1Char(','));
        if (parts.size() == 2) {
            bool okX = false;
            bool okY = false;
            const double valX = parts[0].toDouble(&okX);
            const double valY = parts[1].toDouble(&okY);
            if (okX && okY) {
                if (isRelative && !toolPoints_.empty()) {
                    handleToolPointCommitted(
                        toolPoints_.back() + core::geometry::Vec2{valX, valY}
                    );
                } else {
                    handleToolPointCommitted(core::geometry::Vec2{valX, valY});
                }
                return true;
            }
        }
    }

    // 3. Single numeric value (length, radius, rotation angle, scale factor, or offset distance)
    bool okNum = false;
    const double numVal = trimmed.toDouble(&okNum);
    if (okNum) {
        if (activeTool_ == ActiveDrawTool::Offset && numVal > core::geometry::kDefaultEps) {
            offsetDistance_ = numVal;
            if (offsetTargetId_.has_value()) {
                handleToolPointCommitted(effectiveTargetWorldPoint());
            } else {
                emit consoleMessageRequested(
                    QStringLiteral("ODSUNIĘCIE Ustawiono d = %1. Wybierz obiekt do odsunięcia:")
                        .arg(offsetDistance_, 0, 'f', 2)
                );
                update();
            }
            return true;
        }

        if (activeTool_ == ActiveDrawTool::Rotate && !toolPoints_.empty() && document_ && undoStack_) {
            const auto basePt = toolPoints_.front();
            const auto deltaAngle = core::geometry::Angle::fromDegrees(numVal);
            std::vector<core::model::Entity> before;
            std::vector<core::model::Entity> after;
            for (const auto id : selectedIds_) {
                if (const auto* entity = document_->findEntity(id)) {
                    before.push_back(*entity);
                    auto updated = *entity;
                    updated.geometry = core::model::rotateGeometry(entity->geometry, basePt, deltaAngle);
                    after.push_back(std::move(updated));
                }
            }
            if (!after.empty()) {
                undoStack_->executeAndPush(
                    std::make_unique<core::commands::ModifyEntitiesCommand>(
                        std::move(before),
                        std::move(after),
                        "OBRÓĆ"
                    ),
                    *document_
                );
            }
            activeTool_ = ActiveDrawTool::None;
            toolPoints_.clear();
            emit consoleMessageRequested(
                QStringLiteral("OBRÓĆ Obrócono o %1°.").arg(numVal, 0, 'f', 2)
            );
            update();
            return true;
        }

        if (activeTool_ == ActiveDrawTool::Scale && !toolPoints_.empty() &&
            std::abs(numVal) > core::geometry::kDefaultEps && document_ && undoStack_) {
            const auto basePt = toolPoints_.front();
            std::vector<core::model::Entity> before;
            std::vector<core::model::Entity> after;
            for (const auto id : selectedIds_) {
                if (const auto* entity = document_->findEntity(id)) {
                    before.push_back(*entity);
                    auto updated = *entity;
                    updated.geometry = core::model::scaleGeometry(entity->geometry, basePt, numVal);
                    after.push_back(std::move(updated));
                }
            }
            if (!after.empty()) {
                undoStack_->executeAndPush(
                    std::make_unique<core::commands::ModifyEntitiesCommand>(
                        std::move(before),
                        std::move(after),
                        "SKALA"
                    ),
                    *document_
                );
            }
            activeTool_ = ActiveDrawTool::None;
            toolPoints_.clear();
            emit consoleMessageRequested(
                QStringLiteral("SKALA Przeskalowano ze współczynnikiem %1.").arg(numVal, 0, 'f', 3)
            );
            update();
            return true;
        }

        if (numVal > core::geometry::kDefaultEps && !toolPoints_.empty()) {
            if (activeTool_ == ActiveDrawTool::Circle) {
                commitEntity(core::geometry::Circle{toolPoints_.front(), numVal}, "OKRĄG");
                activeTool_ = ActiveDrawTool::None;
                toolPoints_.clear();
                emit consoleMessageRequested(QStringLiteral("Polecenie:"));
                update();
                return true;
            }
            if (activeTool_ == ActiveDrawTool::Polygon) {
                const auto center = toolPoints_.front();
                const auto target = effectiveTargetWorldPoint();
                const auto angle = (target - center).angle();
                commitEntity(
                    core::geometry::Polyline::makeRegularPolygon(center, numVal, 6, angle, true),
                    "WIELOBOK"
                );
                activeTool_ = ActiveDrawTool::None;
                toolPoints_.clear();
                emit consoleMessageRequested(QStringLiteral("Polecenie:"));
                update();
                return true;
            }
            if (activeTool_ == ActiveDrawTool::Line ||
                activeTool_ == ActiveDrawTool::Polyline ||
                activeTool_ == ActiveDrawTool::Move ||
                activeTool_ == ActiveDrawTool::Copy) {
                const auto base = toolPoints_.back();
                const auto target = effectiveTargetWorldPoint();
                auto dir = (target - base).normalized();
                if (core::geometry::isZero(dir.lengthSquared())) {
                    dir = core::geometry::Vec2{1.0, 0.0};
                }
                handleToolPointCommitted(base + dir * numVal);
                return true;
            }
        }
    }

    return false;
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
        update();
        return;
    }

    viewRotationQuarterTurns_ = 0;
    if (document_ && document_->entityCount() > 0) {
        const auto box = document_->computeExtents();
        if (box.isValid()) {
            const double w = std::max(100.0, static_cast<double>(width()) - 80.0);
            const double h = std::max(100.0, static_cast<double>(height()) - 80.0);
            const double boxW = std::max(10.0, box.width());
            const double boxH = std::max(10.0, box.height());
            pixelsPerUnit_ = std::clamp(std::min(w / boxW, h / boxH) * 0.82, 1e-6, 1e6);

            const auto center = box.center();
            const QPointF screenCenter{
                static_cast<double>(width()) * 0.5,
                static_cast<double>(height()) * 0.5
            };
            panOffsetWorld_ = {0.0, 0.0};
            const QPointF currentCenterScreen = worldToScreen(center);
            panOffsetWorld_.x -= (currentCenterScreen.x() - screenCenter.x()) / pixelsPerUnit_;
            panOffsetWorld_.y += (currentCenterScreen.y() - screenCenter.y()) / pixelsPerUnit_;
            update();
            return;
        }
    }

    panOffsetWorld_ = {50.0, 15.0};
    pixelsPerUnit_ = 2.4;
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

std::optional<core::model::EntityId> CanvasWidget::hitTestEntityAtScreen(
    const QPointF& screenPos
) const noexcept {
    if (!document_ || pixelsPerUnit_ <= 0.0) {
        return std::nullopt;
    }

    const auto worldPt = screenToWorld(screenPos);
    const double pickTolWorld = 7.0 / pixelsPerUnit_;
    double bestDist = pickTolWorld;
    std::optional<core::model::EntityId> bestId{};

    for (const auto& entity : document_->entities()) {
        if (const auto* layer = document_->findLayer(entity.layerId)) {
            if (!layer->visible || layer->frozen || layer->locked) {
                continue;
            }
        }
        const double d = entity.distanceToPoint(worldPt);
        if (d <= bestDist) {
            bestDist = d;
            bestId = entity.id;
        }
    }
    return bestId;
}

std::optional<CanvasWidget::GripHandle> CanvasWidget::hitTestGripAtScreen(
    const QPointF& screenPos
) const {
    if (!document_ || selectedIds_.empty()) {
        return std::nullopt;
    }

    constexpr double kGripHitRadiusPx = 7.5;
    double bestDistSq = kGripHitRadiusPx * kGripHitRadiusPx;
    std::optional<GripHandle> bestGrip{};

    for (const auto id : selectedIds_) {
        const auto* entity = document_->findEntity(id);
        if (!entity) {
            continue;
        }
        const auto grips = entity->gripPoints();
        for (std::size_t idx = 0; idx < grips.size(); ++idx) {
            const QPointF gs = worldToScreen(grips[idx]);
            const double dx = gs.x() - screenPos.x();
            const double dy = gs.y() - screenPos.y();
            const double distSq = dx * dx + dy * dy;
            if (distSq <= bestDistSq) {
                bestDistSq = distSq;
                bestGrip = GripHandle{id, idx, grips[idx]};
            }
        }
    }
    return bestGrip;
}

void CanvasWidget::finalizeSelectionWindow(const QPointF& endScreenPos, bool shiftHeld) {
    selectionBoxActive_ = false;
    if (!document_) {
        update();
        return;
    }

    const auto endWorld = screenToWorld(endScreenPos);
    const auto box = core::geometry::BoundingBox::fromTwoPoints(selectionBoxStartWorld_, endWorld);
    const bool isWindowMode = (endScreenPos.x() >= selectionBoxStartScreen_.x());

    std::size_t newlyMatched = 0;
    for (const auto& entity : document_->entities()) {
        if (const auto* layer = document_->findLayer(entity.layerId)) {
            if (!layer->visible || layer->frozen || layer->locked) {
                continue;
            }
        }
        const bool matched = isWindowMode
            ? core::model::isGeometryInsideWindow(entity.geometry, box)
            : core::model::doesGeometryCrossOrInsideBox(entity.geometry, box);

        if (matched) {
            ++newlyMatched;
            const auto it = std::find(selectedIds_.begin(), selectedIds_.end(), entity.id);
            if (shiftHeld) {
                if (it != selectedIds_.end()) {
                    selectedIds_.erase(it);
                }
            } else if (it == selectedIds_.end()) {
                selectedIds_.push_back(entity.id);
            }
        }
    }

    emit consoleMessageRequested(
        QStringLiteral("%1: znaleziono %2, łącznie zaznaczonych: %3")
            .arg(isWindowMode ? QStringLiteral("Okno (Window)") : QStringLiteral("Przecinające (Crossing)"))
            .arg(newlyMatched)
            .arg(selectedIds_.size())
    );
    update();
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

    drawEntities(painter);
    drawSelectionGrips(painter);
    drawSelectionWindow(painter);
    drawActiveToolPreview(painter);
    drawPolarTrackingGuide(painter);
    drawOsnapMarker(painter);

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
    if (awaitingToolSelection_ ||
        (activeTool_ != ActiveDrawTool::None && !toolPoints_.empty())) {
        finishActiveTool();
        event->accept();
        return;
    }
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

        // Update hovered grip and hovered entity when in selection mode
        if (!selectionBoxActive_ && !activeGrip_.has_value() &&
            (activeTool_ == ActiveDrawTool::None || awaitingToolSelection_ || activeTool_ == ActiveDrawTool::Offset)) {
            if (activeTool_ == ActiveDrawTool::None && !awaitingToolSelection_) {
                hoveredGrip_ = hitTestGripAtScreen(currentMousePos_);
            } else {
                hoveredGrip_.reset();
            }
            if (!hoveredGrip_.has_value()) {
                hoveredEntityId_ = hitTestEntityAtScreen(currentMousePos_);
            } else {
                hoveredEntityId_.reset();
            }
        } else {
            hoveredGrip_.reset();
            hoveredEntityId_.reset();
        }
        updateActiveSnap();
    } else {
        hoveringViewCube_ = false;
        setCursor(Qt::BlankCursor);
        currentSnap_ = {};
    }

    const auto worldPos = isPointAcquisitionActive()
        ? effectiveTargetWorldPoint()
        : screenToWorld(currentMousePos_);
    emit cursorWorldPositionChanged(worldPos.x, worldPos.y);
    update();
}

void CanvasWidget::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) {
        const QPointF clickPos = event->position();
        currentMousePos_ = clickPos;
        updateActiveSnap();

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

        if (!paperSpaceMode_ && !hoveringViewCube_) {
            // 1. If currently dragging a grip, commit the grip modification!
            if (activeGrip_.has_value() && document_ && undoStack_) {
                if (const auto* entity = document_->findEntity(activeGrip_->entityId)) {
                    const auto targetWorld = effectiveTargetWorldPoint();
                    auto updated = *entity;
                    updated.geometry = core::model::applyGripMove(
                        entity->geometry, activeGrip_->gripIndex, targetWorld
                    );
                    undoStack_->executeAndPush(
                        std::make_unique<core::commands::ModifyEntitiesCommand>(
                            std::vector<core::model::Entity>{*entity},
                            std::vector<core::model::Entity>{std::move(updated)},
                            "Edycja uchwytu"
                        ),
                        *document_
                    );
                }
                activeGrip_.reset();
                emit consoleMessageRequested(QStringLiteral("Polecenie:"));
                update();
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
            if (activeTool_ != ActiveDrawTool::None && !awaitingToolSelection_) {
                handleToolPointCommitted(effectiveTargetWorldPoint());
                event->accept();
                return;
            }

            // 4. In normal selection mode or awaitingToolSelection_:
            //    Check if user clicked on a grip of an already-selected entity
            if (activeTool_ == ActiveDrawTool::None && !awaitingToolSelection_) {
                if (auto gripHit = hitTestGripAtScreen(clickPos)) {
                    activeGrip_ = *gripHit;
                    emit consoleMessageRequested(
                        QStringLiteral("** ROZCIĄGNIJ UCHWYT ** Określ nowy punkt docelowy [lub Esc aby anulować]:")
                    );
                    update();
                    event->accept();
                    return;
                }
            }

            //    Check if user clicked on an entity
            if (auto hitId = hitTestEntityAtScreen(clickPos)) {
                const bool shiftHeld = (event->modifiers() & Qt::ShiftModifier) != 0;
                const auto it = std::find(selectedIds_.begin(), selectedIds_.end(), *hitId);
                if (shiftHeld && it != selectedIds_.end()) {
                    selectedIds_.erase(it);
                } else if (it == selectedIds_.end()) {
                    selectedIds_.push_back(*hitId);
                }
                emit consoleMessageRequested(
                    QStringLiteral("Zaznaczono obiektów: %1").arg(selectedIds_.size())
                );
                update();
                event->accept();
                return;
            }

            //    Otherwise clicked on empty canvas -> start Window/Crossing selection box!
            selectionBoxActive_ = true;
            selectionBoxStartScreen_ = clickPos;
            selectionBoxStartWorld_ = screenToWorld(clickPos);
            update();
            event->accept();
            return;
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
    if (event->button() == Qt::LeftButton && selectionBoxActive_) {
        const QPointF releasePos = event->position();
        const double dragDist = QLineF{selectionBoxStartScreen_, releasePos}.length();
        // If user dragged the mouse while holding LeftButton, finish the Window/Crossing box on release
        if (dragDist >= 6.0) {
            const bool shiftHeld = (event->modifiers() & Qt::ShiftModifier) != 0;
            finalizeSelectionWindow(releasePos, shiftHeld);
            event->accept();
            return;
        }
    }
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
    } else {
        if (key == Qt::Key_Escape) {
            cancelActiveTool();
            return true;
        }
        if (key == Qt::Key_Delete && !selectedIds_.empty()) {
            eraseSelection();
            return true;
        }
        if (key == Qt::Key_Return || key == Qt::Key_Enter || key == Qt::Key_Space) {
            if (activeTool_ != ActiveDrawTool::None) {
                finishActiveTool();
            } else if (!activeGrip_.has_value() && !selectionBoxActive_) {
                // Repeat last command on Enter / Space when idle
                emit dynamicCommandSubmitted(QString{});
            }
            return true;
        }
    }

    // Check if the pressed key is a printable command or coordinate character
    const QString text = event->text();
    if (!text.isEmpty()) {
        const QChar ch = text.at(0);
        const bool isAllowedChar =
            ch.isLetterOrNumber() ||
            ch == QLatin1Char('_') ||
            ch == QLatin1Char('-') ||
            ch == QLatin1Char('.') ||
            ch == QLatin1Char(',') ||
            ch == QLatin1Char('@') ||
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

    // Do not show command suggestions when the user is typing numeric coordinates/lengths
    if (query.at(0).isDigit() || query.startsWith(QLatin1Char('@')) || query.startsWith(QLatin1Char('-'))) {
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
    const QString rawInput = dynamicInputText_.trimmed();
    QString cmdToExecute = rawInput;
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

    if (activeTool_ != ActiveDrawTool::None && handleToolTypedInput(rawInput)) {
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

void CanvasWidget::drawArcWorld(QPainter& painter, const core::geometry::Arc& arc) const {
    const double sweepRad = arc.sweepAngle().radians();
    const double startRad = arc.startAngle.normalizedTwoPi().radians();
    const int steps = std::clamp(static_cast<int>(std::ceil(sweepRad * 32.0)), 16, 144);

    QPainterPath path;
    for (int i = 0; i <= steps; ++i) {
        const double t = static_cast<double>(i) / static_cast<double>(steps);
        const auto a = core::geometry::Angle::fromRadians(startRad + t * sweepRad);
        const auto worldPt = arc.center + core::geometry::Vec2::fromPolar(arc.radius, a);
        const QPointF screenPt = worldToScreen(worldPt);
        if (i == 0) {
            path.moveTo(screenPt);
        } else {
            path.lineTo(screenPt);
        }
    }
    painter.setBrush(Qt::NoBrush);
    painter.drawPath(path);
}

void CanvasWidget::drawEntityGeometry(
    QPainter& painter,
    const core::model::EntityGeometry& geom,
    const QPen& pen
) const {
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    std::visit(
        [&](const auto& item) {
            using T = std::decay_t<decltype(item)>;
            if constexpr (std::is_same_v<T, core::geometry::LineSegment>) {
                painter.drawLine(worldToScreen(item.start), worldToScreen(item.end));
            } else if constexpr (std::is_same_v<T, core::geometry::Circle>) {
                const QPointF centerScreen = worldToScreen(item.center);
                const double rPx = item.radius * pixelsPerUnit_;
                painter.drawEllipse(centerScreen, rPx, rPx);
            } else if constexpr (std::is_same_v<T, core::geometry::Arc>) {
                drawArcWorld(painter, item);
            } else if constexpr (std::is_same_v<T, core::geometry::Polyline>) {
                const std::size_t segCount = item.segmentCount();
                for (std::size_t i = 0; i < segCount; ++i) {
                    const auto& v1 = item.vertices[i];
                    const auto& v2 = item.vertices[(i + 1) % item.vertices.size()];
                    if (auto arcOpt = core::geometry::bulgeToArc(v1.position, v2.position, v1.bulge)) {
                        drawArcWorld(painter, *arcOpt);
                    } else {
                        painter.drawLine(
                            worldToScreen(v1.position),
                            worldToScreen(v2.position)
                        );
                    }
                }
            }
        },
        geom
    );
}

void CanvasWidget::drawEntities(QPainter& painter) const {
    if (!document_) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    for (const auto& entity : document_->entities()) {
        if (const auto* layer = document_->findLayer(entity.layerId)) {
            if (!layer->visible || layer->frozen) {
                continue;
            }
        }
        const bool isSelected = isEntitySelected(entity.id);
        const bool isHovered =
            hoveredEntityId_.has_value() && (*hoveredEntityId_ == entity.id) && !isSelected;

        if (isSelected) {
            // AutoCAD 2027 selection glow + dashed blue highlight
            const QPen glowPen{QColor{0x2b, 0x78, 0xe4, 95}, 3.6};
            drawEntityGeometry(painter, entity.geometry, glowPen);

            QPen selPen{QColor{0x66, 0xb2, 0xff}, 1.5, Qt::DashLine};
            selPen.setDashPattern({5.0, 3.0});
            drawEntityGeometry(painter, entity.geometry, selPen);
        } else {
            if (isHovered) {
                const QPen hoverGlow{QColor{0x66, 0xb2, 0xff, 80}, 3.2};
                drawEntityGeometry(painter, entity.geometry, hoverGlow);
            }
            const auto rgb = document_->resolveEntityColor(entity);
            const QPen pen{QColor{rgb.r, rgb.g, rgb.b}, 1.35};
            drawEntityGeometry(painter, entity.geometry, pen);
        }
    }

    painter.restore();
}

void CanvasWidget::drawSelectionGrips(QPainter& painter) const {
    if (!document_ || selectedIds_.empty()) {
        return;
    }
    if (activeTool_ != ActiveDrawTool::None && !awaitingToolSelection_) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);

    // If currently dragging a grip, draw live preview of the modified entity
    if (activeGrip_.has_value()) {
        if (const auto* entity = document_->findEntity(activeGrip_->entityId)) {
            painter.setRenderHint(QPainter::Antialiasing, true);
            const auto targetWorld = effectiveTargetWorldPoint();
            const auto previewGeom = core::model::applyGripMove(
                entity->geometry, activeGrip_->gripIndex, targetWorld
            );
            const QPen previewPen{QColor{0xff, 0xb4, 0x54}, 1.5};
            drawEntityGeometry(painter, previewGeom, previewPen);

            QPen dashPen{QColor{0xf0, 0x9a, 0x3e, 210}, 1.0, Qt::DashLine};
            dashPen.setDashPattern({5.0, 4.0});
            painter.setPen(dashPen);
            const QPointF s1 = worldToScreen(activeGrip_->worldPos);
            const QPointF s2 = worldToScreen(targetWorld);
            painter.drawLine(s1, s2);

            const double dist = activeGrip_->worldPos.distanceTo(targetWorld);
            drawDimensionBadge(
                painter,
                (s1 + s2) * 0.5 + QPointF{10.0, -24.0},
                QStringLiteral("%1").arg(dist, 0, 'f', 4),
                true
            );
            painter.setRenderHint(QPainter::Antialiasing, false);
        }
    }

    constexpr double kGripHalfSize = 3.5;

    for (const auto id : selectedIds_) {
        const auto* entity = document_->findEntity(id);
        if (!entity) {
            continue;
        }
        const auto grips = entity->gripPoints();
        for (std::size_t idx = 0; idx < grips.size(); ++idx) {
            const QPointF gs = worldToScreen(grips[idx]);
            const QRectF gripRect{
                std::round(gs.x()) - kGripHalfSize,
                std::round(gs.y()) - kGripHalfSize,
                kGripHalfSize * 2.0,
                kGripHalfSize * 2.0
            };

            const bool isActiveGrip =
                activeGrip_.has_value() &&
                activeGrip_->entityId == id &&
                activeGrip_->gripIndex == idx;
            const bool isHoveredGrip =
                hoveredGrip_.has_value() &&
                hoveredGrip_->entityId == id &&
                hoveredGrip_->gripIndex == idx;

            if (isActiveGrip || isHoveredGrip) {
                painter.setPen(QPen{QColor{0xff, 0xff, 0xff}, 1.0});
                painter.setBrush(QColor{0xff, 0x45, 0x38});
            } else {
                painter.setPen(QPen{QColor{0xc8, 0xe4, 0xff}, 1.0});
                painter.setBrush(QColor{0x00, 0x78, 0xff});
            }
            painter.drawRect(gripRect);
        }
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
        painter.setPen(QPen{QColor{0x58, 0xa6, 0xff}, 1.0, Qt::SolidLine});
        painter.setBrush(QColor{0x1e, 0x69, 0xd2, 58});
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
    const QRectF boxRect{screenPos.x(), screenPos.y(), textW, boxH};

    painter.setPen(QPen{highlightBlue ? QColor{0x38, 0x8b, 0xf2} : QColor{0x6c, 0x74, 0x82}, 1.2});
    painter.setBrush(highlightBlue ? QColor{0x2b, 0x5c, 0x9e, 230} : QColor{0x2d, 0x33, 0x3d, 230});
    painter.drawRoundedRect(boxRect, 2.0, 2.0);

    painter.setPen(QColor{0xff, 0xff, 0xff});
    painter.drawText(boxRect, Qt::AlignCenter, text);
    painter.restore();
}

void CanvasWidget::drawActiveToolPreview(QPainter& painter) const {
    if (activeTool_ == ActiveDrawTool::None || awaitingToolSelection_) {
        return;
    }
    if (activeTool_ != ActiveDrawTool::Offset && toolPoints_.empty()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const auto targetWorld = effectiveTargetWorldPoint();
    const QPen previewPen{QColor{0xe6, 0xeb, 0xf2}, 1.35};
    const QPen modifyGhostPen{QColor{0x66, 0xb2, 0xff, 215}, 1.4};
    QPen guideDashPen{QColor{0xf0, 0x9a, 0x3e, 210}, 1.0, Qt::DashLine};
    guideDashPen.setDashPattern({5.0, 4.0});

    switch (activeTool_) {
        case ActiveDrawTool::None:
        case ActiveDrawTool::Erase:
            break;

        case ActiveDrawTool::Line: {
            const auto p1 = toolPoints_.back();
            const QPointF s1 = worldToScreen(p1);
            const QPointF s2 = worldToScreen(targetWorld);
            painter.setPen(previewPen);
            painter.drawLine(s1, s2);

            const double len = p1.distanceTo(targetWorld);
            const double deg = (targetWorld - p1).angle().normalizedTwoPi().degrees();
            const QPointF midScreen = (s1 + s2) * 0.5;
            drawDimensionBadge(
                painter,
                midScreen + QPointF{10.0, -24.0},
                QStringLiteral("%1").arg(len, 0, 'f', 4),
                true
            );
            drawDimensionBadge(
                painter,
                 s2 + QPointF{18.0, -24.0},
                QStringLiteral("%1°").arg(deg, 0, 'f', 1),
                false
            );
            break;
        }

        case ActiveDrawTool::Polyline: {
            painter.setPen(previewPen);
            for (std::size_t i = 0; i + 1 < toolPoints_.size(); ++i) {
                painter.drawLine(
                    worldToScreen(toolPoints_[i]),
                    worldToScreen(toolPoints_[i + 1])
                );
            }
            const auto pLast = toolPoints_.back();
            const QPointF s1 = worldToScreen(pLast);
            const QPointF s2 = worldToScreen(targetWorld);
            painter.drawLine(s1, s2);

            const double len = pLast.distanceTo(targetWorld);
            drawDimensionBadge(
                painter,
                (s1 + s2) * 0.5 + QPointF{10.0, -24.0},
                QStringLiteral("%1").arg(len, 0, 'f', 4),
                true
            );
            break;
        }

        case ActiveDrawTool::Rectangle: {
            const auto p1 = toolPoints_.front();
            const auto poly = core::geometry::Polyline::makeRectangle(p1, targetWorld);
            drawEntityGeometry(painter, poly, previewPen);

            const QPointF s1 = worldToScreen(p1);
            const QPointF s2 = worldToScreen(targetWorld);
            painter.setPen(guideDashPen);
            painter.drawLine(s1, s2);

            const double wVal = std::abs(targetWorld.x - p1.x);
            const double hVal = std::abs(targetWorld.y - p1.y);
            drawDimensionBadge(
                painter,
                QPointF{(s1.x() + s2.x()) * 0.5 - 28.0, std::min(s1.y(), s2.y()) - 24.0},
                QStringLiteral("%1").arg(wVal, 0, 'f', 4),
                true
            );
            drawDimensionBadge(
                painter,
                QPointF{std::max(s1.x(), s2.x()) + 8.0, (s1.y() + s2.y()) * 0.5 - 10.0},
                QStringLiteral("%1").arg(hVal, 0, 'f', 4),
                false
            );
            break;
        }

        case ActiveDrawTool::Polygon: {
            const auto center = toolPoints_.front();
            const double r = center.distanceTo(targetWorld);
            if (r > core::geometry::kDefaultEps) {
                const auto angle = (targetWorld - center).angle();
                const auto poly = core::geometry::Polyline::makeRegularPolygon(
                    center, r, 6, angle, true
                );
                drawEntityGeometry(painter, poly, previewPen);

                const QPointF sc = worldToScreen(center);
                const QPointF st = worldToScreen(targetWorld);
                painter.setPen(guideDashPen);
                painter.drawLine(sc, st);
                drawDimensionBadge(
                    painter,
                    (sc + st) * 0.5 + QPointF{8.0, -22.0},
                    QStringLiteral("R = %1").arg(r, 0, 'f', 4),
                    true
                );
            }
            break;
        }

        case ActiveDrawTool::Circle: {
            const auto center = toolPoints_.front();
            const double r = center.distanceTo(targetWorld);
            if (r > core::geometry::kDefaultEps) {
                drawEntityGeometry(painter, core::geometry::Circle{center, r}, previewPen);
                const QPointF sc = worldToScreen(center);
                const QPointF st = worldToScreen(targetWorld);
                painter.setPen(guideDashPen);
                painter.drawLine(sc, st);
                drawDimensionBadge(
                    painter,
                    (sc + st) * 0.5 + QPointF{8.0, -22.0},
                    QStringLiteral("%1").arg(r, 0, 'f', 4),
                    true
                );
            }
            break;
        }

        case ActiveDrawTool::Arc: {
            if (toolPoints_.size() == 1) {
                painter.setPen(guideDashPen);
                painter.drawLine(worldToScreen(toolPoints_[0]), worldToScreen(targetWorld));
            } else if (toolPoints_.size() == 2) {
                painter.setPen(guideDashPen);
                painter.drawLine(worldToScreen(toolPoints_[0]), worldToScreen(toolPoints_[1]));
                if (auto arcOpt = core::geometry::Arc::fromThreePoints(
                        toolPoints_[0], toolPoints_[1], targetWorld)) {
                    drawEntityGeometry(painter, *arcOpt, previewPen);
                } else {
                    painter.setPen(previewPen);
                    painter.drawLine(worldToScreen(toolPoints_[1]), worldToScreen(targetWorld));
                }
            }
            break;
        }

        case ActiveDrawTool::Move:
        case ActiveDrawTool::Copy: {
            if (document_) {
                const auto basePt = toolPoints_.front();
                const auto delta = targetWorld - basePt;
                for (const auto id : selectedIds_) {
                    if (const auto* entity = document_->findEntity(id)) {
                        drawEntityGeometry(
                            painter,
                            core::model::translateGeometry(entity->geometry, delta),
                            modifyGhostPen
                        );
                    }
                }
                const QPointF s1 = worldToScreen(basePt);
                const QPointF s2 = worldToScreen(targetWorld);
                painter.setPen(guideDashPen);
                painter.drawLine(s1, s2);
                drawDimensionBadge(
                    painter,
                    (s1 + s2) * 0.5 + QPointF{10.0, -24.0},
                    QStringLiteral("%1").arg(basePt.distanceTo(targetWorld), 0, 'f', 4),
                    true
                );
            }
            break;
        }

        case ActiveDrawTool::Rotate: {
            if (document_) {
                const auto basePt = toolPoints_.front();
                const auto deltaAngle = (targetWorld - basePt).angle();
                for (const auto id : selectedIds_) {
                    if (const auto* entity = document_->findEntity(id)) {
                        drawEntityGeometry(
                            painter,
                            core::model::rotateGeometry(entity->geometry, basePt, deltaAngle),
                            modifyGhostPen
                        );
                    }
                }
                const QPointF s1 = worldToScreen(basePt);
                const QPointF s2 = worldToScreen(targetWorld);
                painter.setPen(guideDashPen);
                painter.drawLine(s1, s2);
                drawDimensionBadge(
                    painter,
                    s2 + QPointF{18.0, -24.0},
                    QStringLiteral("%1°").arg(deltaAngle.normalizedTwoPi().degrees(), 0, 'f', 1),
                    true
                );
            }
            break;
        }

        case ActiveDrawTool::Scale: {
            if (document_) {
                const auto basePt = toolPoints_.front();
                const double factor = std::clamp(basePt.distanceTo(targetWorld) / 50.0, 0.05, 100.0);
                for (const auto id : selectedIds_) {
                    if (const auto* entity = document_->findEntity(id)) {
                        drawEntityGeometry(
                            painter,
                            core::model::scaleGeometry(entity->geometry, basePt, factor),
                            modifyGhostPen
                        );
                    }
                }
                const QPointF s1 = worldToScreen(basePt);
                const QPointF s2 = worldToScreen(targetWorld);
                painter.setPen(guideDashPen);
                painter.drawLine(s1, s2);
                drawDimensionBadge(
                    painter,
                    s2 + QPointF{18.0, -24.0},
                    QStringLiteral("×%1").arg(factor, 0, 'f', 3),
                    true
                );
            }
            break;
        }

        case ActiveDrawTool::Mirror: {
            if (document_) {
                const auto p1 = toolPoints_.front();
                if (!core::geometry::areClose(p1, targetWorld)) {
                    for (const auto id : selectedIds_) {
                        if (const auto* entity = document_->findEntity(id)) {
                            drawEntityGeometry(
                                painter,
                                core::model::mirrorGeometry(entity->geometry, p1, targetWorld),
                                modifyGhostPen
                            );
                        }
                    }
                }
                const QPointF s1 = worldToScreen(p1);
                const QPointF s2 = worldToScreen(targetWorld);
                painter.setPen(guideDashPen);
                painter.drawLine(s1, s2);
            }
            break;
        }

        case ActiveDrawTool::Offset: {
            if (document_ && offsetTargetId_.has_value()) {
                if (const auto* entity = document_->findEntity(*offsetTargetId_)) {
                    if (auto offsetGeom = core::model::offsetGeometry(
                            entity->geometry, offsetDistance_, targetWorld)) {
                        drawEntityGeometry(painter, *offsetGeom, modifyGhostPen);
                    }
                    drawDimensionBadge(
                        painter,
                        currentMousePos_ + QPointF{16.0, -24.0},
                        QStringLiteral("d = %1").arg(offsetDistance_, 0, 'f', 2),
                        true
                    );
                }
            }
            break;
        }
    }

    painter.restore();
}

void CanvasWidget::drawPolarTrackingGuide(QPainter& painter) const {
    if (!polarGuideActive_ || !isPointAcquisitionActive()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const QPointF baseScreen = worldToScreen(polarGuideBaseWorld_);
    const auto farWorld = polarGuideBaseWorld_ + core::geometry::Vec2::fromPolar(
        50000.0 / std::max(pixelsPerUnit_, 1e-6),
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
        QStringLiteral("Biegunowe: %1 < %2°")
            .arg(dist, 0, 'f', 4)
            .arg(polarGuideAngleDeg_, 0, 'f', 0),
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
    constexpr double r = 5.5;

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
    const QString label = QString::fromUtf8(core::snap::snapTypePolishName(currentSnap_.type));
    if (!label.isEmpty()) {
        QFont font{QStringLiteral("Segoe UI")};
        font.setPixelSize(11);
        painter.setFont(font);
        const QFontMetricsF fm{font};
        const double badgeW = fm.horizontalAdvance(label) + 12.0;
        const double badgeH = 19.0;
        const QRectF badgeRect{x + 11.0, y + 10.0, badgeW, badgeH};

        painter.setPen(QPen{markerGreen, 1.0});
        painter.setBrush(QColor{0x23, 0x28, 0x30, 235});
        painter.drawRect(badgeRect);

        painter.setPen(QColor{0xee, 0xf2, 0xf7});
        painter.drawText(badgeRect, Qt::AlignCenter, label);
    }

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
        activeTool_ == ActiveDrawTool::Erase ||
        (activeTool_ == ActiveDrawTool::Offset && !offsetTargetId_.has_value());

    // 2) Point-acquisition mode ('+' crosshair arms only, no central square):
    //    - when actively specifying points in a Draw/Modify tool or dragging a grip.
    const bool pointAcquisitionMode =
        !pickboxOnlyMode &&
        (activeTool_ != ActiveDrawTool::None || activeGrip_.has_value());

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
