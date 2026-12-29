#pragma once

#include <pongocad/core/model/Layout.hpp>
#include <pongocad/ui/ModelDivision.hpp>

#include <QWidget>

#include <optional>
#include <span>
#include <vector>

namespace pongocad::ui {

/// The same in shares and coordinates of the drawing. `own` is what the canvas shows.
[[nodiscard]] std::vector<core::model::ScreenPart> partsOf(const ModelDivision& division, const Viewport& own);

/// Shows the model in several parts of the screen, each with its own zoom.
///
/// The canvas is in one of them, and all work goes on there. The others are
/// painted by the canvas; after a click it changes places with one of them.
/// Sheets take the whole space.
class ModelPanes final : public QWidget {
    Q_OBJECT

public:
    ModelPanes(CanvasWidget& canvas, QWidget* parent);

    /// All the parts begin with what the canvas shows now.
    void divide(std::size_t count, core::model::ViewArrangement arrangement);
    /// Leaves one part.
    [[nodiscard]] ModelDivision take();
    void set(ModelDivision division);

    /// None when what is seen of the model is not known yet.
    [[nodiscard]] std::vector<core::model::ScreenPart> parts() const;
    void show(std::span<const core::model::ScreenPart> parts);

signals:
    /// The user has divided the screen in another way.
    void divisionChanged();

protected:
    void resizeEvent(QResizeEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    class Pane;
    /// The lines between the parts that are moved together, in shares of the whole.
    struct Edges {
        std::optional<double> x{};
        std::optional<double> y{};
    };

    [[nodiscard]] bool isDivided() const;
    [[nodiscard]] QRect placeOf(const QRectF& frame) const;
    [[nodiscard]] Edges edgesAt(const QPointF& at) const;
    void arrange();
    void activate(Pane& pane, const QPoint& clicked);

    CanvasWidget& canvas_;
    std::vector<QRectF> frames_{QRectF{0.0, 0.0, 1.0, 1.0}}; ///< in shares of the whole; of the canvas first
    std::vector<Pane*> panes_{};                             ///< for the other frames
    Edges moved_{};
};

} // namespace pongocad::ui
