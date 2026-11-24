#pragma once

#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/geometry/Vec2.hpp>
#include <opencad2d/core/model/Document.hpp>
#include <opencad2d/core/snap/SnapEngine.hpp>

#include <QColor>
#include <QPointF>
#include <QRectF>
#include <QString>
#include <QWidget>
#include <vector>

class QKeyEvent;

namespace opencad2d::ui {

enum class ActiveDrawTool {
    None,
    Line,
    Polyline,
    Rectangle,
    Polygon,
    Circle,
    Arc,
    Move,
    Copy,
    Rotate,
    Scale,
    Mirror,
    Offset,
    Erase
};

class CanvasWidget final : public QWidget {
    Q_OBJECT

public:
    struct DynamicSuggestion {
        QString command;
        QString displayLabel;
        int iconId{0};
        QRectF itemRect{};
    };

    struct GripHandle {
        core::model::EntityId entityId{};
        std::size_t gripIndex{0};
        core::geometry::Vec2 worldPos{};
    };

    explicit CanvasWidget(QWidget* parent = nullptr);
    ~CanvasWidget() override = default;

    void setDocumentAndUndoStack(
        core::model::Document* document,
        core::commands::UndoStack* undoStack
    ) noexcept;

    [[nodiscard]] core::geometry::Vec2 screenToWorld(const QPointF& screenPos) const noexcept;
    [[nodiscard]] QPointF worldToScreen(const core::geometry::Vec2& worldPos) const noexcept;

    [[nodiscard]] bool isGridVisible() const noexcept;
    void setGridVisible(bool visible);

    [[nodiscard]] bool isOrthoEnabled() const noexcept;
    void setOrthoEnabled(bool enabled);

    [[nodiscard]] bool isPaperSpace() const noexcept;
    void setPaperSpace(bool paperSpace);

    [[nodiscard]] ActiveDrawTool activeDrawTool() const noexcept;
    void startDrawTool(ActiveDrawTool tool);
    void finishActiveTool();
    void cancelActiveTool();

    // Selection & Modify operations (Stage 4)
    [[nodiscard]] const std::vector<core::model::EntityId>& selectedEntityIds() const noexcept;
    [[nodiscard]] bool isEntitySelected(core::model::EntityId id) const noexcept;
    void clearSelection();
    void selectAll();
    void eraseSelection();
    void explodeSelection();
    void applyLayerToSelection(core::model::LayerId layerId);
    void applyColorToSelection(core::model::ColorRgb color);

    // OSNAP, Grid Snap & Polar Tracking (Stage 6)
    [[nodiscard]] const core::snap::SnapSettings& snapSettings() const noexcept;
    void setSnapSettings(const core::snap::SnapSettings& settings);
    [[nodiscard]] bool isOsnapEnabled() const noexcept;
    void setOsnapEnabled(bool enabled);
    [[nodiscard]] bool isGridSnapEnabled() const noexcept;
    void setGridSnapEnabled(bool enabled);
    [[nodiscard]] bool isPolarTrackingEnabled() const noexcept;
    void setPolarTrackingEnabled(bool enabled);
    [[nodiscard]] double polarStepDegrees() const noexcept;
    void setPolarStepDegrees(double degrees);

    void panByScreenDelta(double dx, double dy);
    void zoomExtents();
    void rotateView90(int deltaQuarterTurns);

    bool handleDynamicKeyPress(QKeyEvent* event);

signals:
    void cursorWorldPositionChanged(double worldX, double worldY);
    void canvasContextMenuRequested(const QPoint& globalPos);
    void dynamicCommandSubmitted(const QString& commandText);
    void consoleMessageRequested(const QString& message);

protected:
    void paintEvent(QPaintEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void leaveEvent(QEvent* event) override;

private:
    void drawGrid(QPainter& painter) const;
    void drawEntities(QPainter& painter) const;
    void drawSelectionGrips(QPainter& painter) const;
    void drawSelectionWindow(QPainter& painter) const;
    void drawActiveToolPreview(QPainter& painter) const;
    void drawPolarTrackingGuide(QPainter& painter) const;
    void drawOsnapMarker(QPainter& painter) const;
    void drawEntityGeometry(
        QPainter& painter,
        const core::model::EntityGeometry& geom,
        const QPen& pen
    ) const;
    void drawArcWorld(QPainter& painter, const core::geometry::Arc& arc) const;
    void drawDimensionBadge(
        QPainter& painter,
        const QPointF& screenPos,
        const QString& text,
        bool highlightBlue = true
    ) const;

    void drawPaperSpace(QPainter& painter) const;
    void drawPaperSpaceUcsIcon(QPainter& painter) const;
    void drawViewportHeader(QPainter& painter) const;
    void drawUcsIcon(QPainter& painter) const;
    void drawViewCube(QPainter& painter) const;
    void drawCrosshair(QPainter& painter) const;
    void drawDynamicInput(QPainter& painter);
    void updateDynamicSuggestions();
    void submitDynamicInput();

    [[nodiscard]] core::geometry::Vec2 effectiveTargetWorldPoint() const noexcept;
    void handleToolPointCommitted(const core::geometry::Vec2& worldPt);
    bool handleToolTypedInput(const QString& input);
    void commitEntity(core::model::EntityGeometry geom, const char* description);

    [[nodiscard]] std::optional<core::model::EntityId> hitTestEntityAtScreen(
        const QPointF& screenPos
    ) const noexcept;
    [[nodiscard]] std::optional<GripHandle> hitTestGripAtScreen(
        const QPointF& screenPos
    ) const;
    void finalizeSelectionWindow(const QPointF& endScreenPos, bool shiftHeld);
    void pruneInvalidSelections();
    void promptModifyBasePoint();
    [[nodiscard]] bool isPointAcquisitionActive() const noexcept;
    void updateActiveSnap();

    [[nodiscard]] QRectF viewCubeHoverZone() const noexcept;
    [[nodiscard]] QRectF rollLeftButtonRect() const noexcept;
    [[nodiscard]] QRectF rollRightButtonRect() const noexcept;

    core::model::Document* document_{nullptr};
    core::commands::UndoStack* undoStack_{nullptr};

    core::geometry::Vec2 panOffsetWorld_{50.0, 15.0};
    double pixelsPerUnit_{2.4};
    int viewRotationQuarterTurns_{0};
    bool gridVisible_{true};
    bool orthoEnabled_{false};
    bool paperSpaceMode_{false};
    core::geometry::Vec2 paperPanOffset_{0.0, 0.0};
    double paperZoomFactor_{1.0};
    bool isPanning_{false};
    bool cursorInside_{false};
    bool hoveringViewCube_{false};
    QPointF lastMousePos_{};
    QPointF currentMousePos_{};

    ActiveDrawTool activeTool_{ActiveDrawTool::None};
    std::vector<core::geometry::Vec2> toolPoints_{};
    bool awaitingToolSelection_{false};
    double offsetDistance_{15.0};
    std::optional<core::model::EntityId> offsetTargetId_{};

    std::vector<core::model::EntityId> selectedIds_{};
    std::optional<core::model::EntityId> hoveredEntityId_{};
    std::optional<GripHandle> hoveredGrip_{};
    std::optional<GripHandle> activeGrip_{};

    bool selectionBoxActive_{false};
    QPointF selectionBoxStartScreen_{};
    core::geometry::Vec2 selectionBoxStartWorld_{};

    core::snap::SnapEngine snapEngine_{};
    core::snap::SnapResult currentSnap_{};
    bool polarTrackingEnabled_{true};
    double polarStepDegrees_{90.0};
    mutable bool polarGuideActive_{false};
    mutable double polarGuideAngleDeg_{0.0};
    mutable core::geometry::Vec2 polarGuideBaseWorld_{};

    bool dynamicInputActive_{false};
    QString dynamicInputText_{};
    int dynamicSelectedIndex_{0};
    std::vector<DynamicSuggestion> dynamicSuggestions_{};
};

} // namespace opencad2d::ui
