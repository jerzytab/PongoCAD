#pragma once

#include <opencad2d/core/geometry/Vec2.hpp>

#include <QPointF>
#include <QRectF>
#include <QString>
#include <QWidget>
#include <vector>

class QKeyEvent;

namespace opencad2d::ui {

class CanvasWidget final : public QWidget {
    Q_OBJECT

public:
    struct DynamicSuggestion {
        QString command;
        QString displayLabel;
        int iconId{0};
        QRectF itemRect{};
    };

    explicit CanvasWidget(QWidget* parent = nullptr);
    ~CanvasWidget() override = default;

    [[nodiscard]] core::geometry::Vec2 screenToWorld(const QPointF& screenPos) const noexcept;
    [[nodiscard]] QPointF worldToScreen(const core::geometry::Vec2& worldPos) const noexcept;

    [[nodiscard]] bool isGridVisible() const noexcept;
    void setGridVisible(bool visible);

    [[nodiscard]] bool isPaperSpace() const noexcept;
    void setPaperSpace(bool paperSpace);

    void panByScreenDelta(double dx, double dy);
    void zoomExtents();
    void rotateView90(int deltaQuarterTurns);

    bool handleDynamicKeyPress(QKeyEvent* event);

signals:
    void cursorWorldPositionChanged(double worldX, double worldY);
    void canvasContextMenuRequested(const QPoint& globalPos);
    void dynamicCommandSubmitted(const QString& commandText);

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
    void drawPaperSpace(QPainter& painter) const;
    void drawPaperSpaceUcsIcon(QPainter& painter) const;
    void drawViewportHeader(QPainter& painter) const;
    void drawUcsIcon(QPainter& painter) const;
    void drawViewCube(QPainter& painter) const;
    void drawCrosshair(QPainter& painter) const;
    void drawDynamicInput(QPainter& painter);
    void updateDynamicSuggestions();
    void submitDynamicInput();

    [[nodiscard]] QRectF viewCubeHoverZone() const noexcept;
    [[nodiscard]] QRectF rollLeftButtonRect() const noexcept;
    [[nodiscard]] QRectF rollRightButtonRect() const noexcept;

    core::geometry::Vec2 panOffsetWorld_{50.0, 15.0};
    double pixelsPerUnit_{2.4};
    int viewRotationQuarterTurns_{0};
    bool gridVisible_{true};
    bool paperSpaceMode_{false};
    core::geometry::Vec2 paperPanOffset_{0.0, 0.0};
    double paperZoomFactor_{1.0};
    bool isPanning_{false};
    bool cursorInside_{false};
    bool hoveringViewCube_{false};
    QPointF lastMousePos_{};
    QPointF currentMousePos_{};

    bool dynamicInputActive_{false};
    QString dynamicInputText_{};
    int dynamicSelectedIndex_{0};
    std::vector<DynamicSuggestion> dynamicSuggestions_{};
};

} // namespace opencad2d::ui
