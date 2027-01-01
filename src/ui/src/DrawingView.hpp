#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/GlyphPainter.hpp>
#include <pongocad/ui/Viewport.hpp>

#include <QColor>
#include <QPixmap>
#include <QPointF>
#include <QWidget>

#include <functional>
#include <utility>
#include <vector>

class QPainter;

namespace pongocad::ui {

/// A drawing only to be looked at: the wheel zooms, a drag moves, a double click shows all.
class DrawingView final : public QWidget {
public:
    struct Seen {
        const core::model::Document* document{nullptr};
        core::model::SpaceId space{};
        std::vector<std::pair<core::model::EntityId, QColor>> marked{}; ///< over the rest, which is then paler
    };

    struct Told {
        std::function<void()> moved;
        std::function<void()> resized;
        std::function<void()> wantsAll;
    };

    DrawingView(const char* name, Told told, QWidget* parent);

    void see(Seen seen);
    void drawAnew();
    [[nodiscard]] Viewport& view() noexcept { return view_; }
    [[nodiscard]] const Viewport& view() const noexcept { return view_; }
    /// Looks at the same place as another one.
    void follow(const DrawingView& moved);

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private:
    void draw(QPainter& painter);

    Seen seen_{};
    Viewport view_{};
    GlyphPainter glyphs_{};
    QPixmap picture_{};
    QPointF from_{};
    Told told_;
};

} // namespace pongocad::ui
