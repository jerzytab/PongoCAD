#include "ModelPanes.hpp"

#include <microcad/ui/Theme.hpp>

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <utility>

namespace microcad::ui {

namespace {

constexpr int kBorder = 2; // px around every part, so twice as much between two
constexpr double kLeastShare = 0.1;

bool isSame(double a, double b) { return std::abs(a - b) < 1e-6; }

QRectF transposed(const QRectF& frame) { return {frame.y(), frame.x(), frame.height(), frame.width()}; }

/// Moves the sides that lie at `from` across, as far as the parts allow; tells where they are then.
double moveSides(std::vector<QRectF>& frames, double from, double to) {
    double least = 0.0;
    double most = 1.0;
    for (const auto& frame : frames) {
        if (isSame(frame.right(), from)) {
            least = std::max(least, frame.left() + kLeastShare);
        } else if (isSame(frame.left(), from)) {
            most = std::min(most, frame.right() - kLeastShare);
        }
    }
    to = std::max(least, std::min(most, to));
    for (auto& frame : frames) {
        if (isSame(frame.right(), from)) {
            frame.setRight(to);
        } else if (isSame(frame.left(), from)) {
            frame.setLeft(to);
        }
    }
    return to;
}

core::model::ScreenPart partOf(const QRectF& frame, const Viewport& viewport) {
    return {{{frame.left(), 1.0 - frame.bottom()}, {frame.right(), 1.0 - frame.top()}}, viewport.area()};
}

} // namespace

std::vector<core::model::ScreenPart> partsOf(const ModelDivision& division, const Viewport& own) {
    std::vector<core::model::ScreenPart> out{partOf(division.frames.front(), own)};
    for (std::size_t i = 0; i < division.others.size(); ++i) {
        out.push_back(partOf(division.frames[i + 1], division.others[i].viewport));
    }
    return out;
}

/// A part without the canvas: it can be looked around, and any other click chooses it.
class ModelPanes::Pane final : public QWidget {
public:
    Pane(ModelPanes& panes, CanvasWidget::OtherView view) : QWidget{&panes}, view{std::move(view)}, panes_{panes} {
        setObjectName(QStringLiteral("modelPane"));
        setCursor(Qt::ArrowCursor);
        setContextMenuPolicy(Qt::PreventContextMenu);
        connect(&panes.canvas_, &CanvasWidget::repainted, this, qOverload<>(&QWidget::update));
    }

    CanvasWidget::OtherView view;

protected:
    void paintEvent(QPaintEvent* /*event*/) override {
        QPainter painter{this};
        panes_.canvas_.paintOther(painter, view);
    }
    void resizeEvent(QResizeEvent* event) override {
        if (view.viewport.screenSize() != QSizeF{size()}) {
            view.viewport.resizeAroundMiddle(QSizeF{size()});
        }
        QWidget::resizeEvent(event);
    }
    void wheelEvent(QWheelEvent* event) override {
        panes_.canvas_.zoomOther(view, *event);
        update();
        event->accept();
    }
    void mousePressEvent(QMouseEvent* event) override {
        if (event->button() == Qt::MiddleButton) {
            grabbed_ = event->position();
        } else if (event->button() == Qt::LeftButton) {
            panes_.activate(*this, event->position().toPoint());
        }
        event->accept();
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (event->buttons().testFlag(Qt::MiddleButton)) {
            panes_.canvas_.panOther(view, event->position() - std::exchange(grabbed_, event->position()));
            update();
        }
        event->accept();
    }
    void mouseReleaseEvent(QMouseEvent* event) override { event->accept(); }
    void mouseDoubleClickEvent(QMouseEvent* event) override {
        if (event->button() == Qt::MiddleButton) {
            panes_.canvas_.zoomOtherToExtents(view);
            update();
        }
        event->accept();
    }

private:
    ModelPanes& panes_;
    QPointF grabbed_{};
};

ModelPanes::ModelPanes(CanvasWidget& canvas, QWidget* parent) : QWidget{parent}, canvas_{canvas} {
    canvas.setParent(this);
    setMouseTracking(true);
    connect(&canvas, &CanvasWidget::spaceShown, this, [this] {
        if (!panes_.empty()) {
            arrange();
        }
    });
}

bool ModelPanes::isDivided() const { return !panes_.empty() && !canvas_.isPaperSpace(); }

QRect ModelPanes::placeOf(const QRectF& frame) const {
    const QRectF place{frame.x() * width(), frame.y() * height(), frame.width() * width(), frame.height() * height()};
    // Both corners are rounded, so that parts side by side always meet.
    const QPoint from{qRound(place.left()), qRound(place.top())};
    const QSize size{qRound(place.right()) - from.x(), qRound(place.bottom()) - from.y()};
    return QRect{from, size}.adjusted(kBorder, kBorder, -kBorder, -kBorder);
}

void ModelPanes::arrange() {
    const bool divided = isDivided();
    canvas_.setDivided(divided);
    canvas_.setGeometry(divided ? placeOf(frames_.front()) : rect());
    for (std::size_t i = 0; i < panes_.size(); ++i) {
        panes_[i]->setGeometry(placeOf(frames_[i + 1]));
        panes_[i]->setVisible(divided);
    }
    update();
}

void ModelPanes::divide(std::size_t count, core::model::ViewArrangement arrangement) {
    if (count == 1 && panes_.empty()) {
        return;
    }
    auto whole = canvas_.viewport();
    whole.resizeKeepingHeight(QSizeF{size()});

    ModelDivision division;
    if (count > 1) {
        // The gaps left for sheets are closed by taking the parts of a frame this large.
        constexpr double kSide = 1e6;
        division.frames.clear();
        for (const auto& box : core::model::dividedFrame({{0.0, 0.0}, {kSide, kSide}}, count, arrangement)) {
            const auto share = [](double at) { return std::round(at / kSide * 1000.0) / 1000.0; };
            division.frames.emplace_back(
                QPointF{share(box.min.x), 1.0 - share(box.max.y)}, QPointF{share(box.max.x), 1.0 - share(box.min.y)}
            );
        }
    }
    const auto seenIn = [&](const QRectF& frame) {
        auto seen = whole;
        seen.resizeKeepingHeight(count > 1 ? QSizeF{placeOf(frame).size()} : QSizeF{size()});
        return seen;
    };
    for (std::size_t i = 1; i < division.frames.size(); ++i) {
        division.others.push_back({.viewport = seenIn(division.frames[i])});
    }
    const auto own = seenIn(division.frames.front());
    set(std::move(division));
    canvas_.setViewport(own);
    emit divisionChanged();
}

std::vector<core::model::ScreenPart> ModelPanes::parts() const {
    const auto own = canvas_.modelViewport();
    if (!own) {
        return {};
    }
    std::vector<core::model::ScreenPart> out{partOf(frames_.front(), *own)};
    for (std::size_t i = 0; i < panes_.size(); ++i) {
        out.push_back(partOf(frames_[i + 1], panes_[i]->view.viewport));
    }
    return out;
}

void ModelPanes::show(std::span<const core::model::ScreenPart> parts) {
    ModelDivision division;
    division.frames.clear();
    std::vector<Viewport> views;
    for (const auto& [frame, area] : parts) {
        division.frames.emplace_back(QPointF{frame.min.x, 1.0 - frame.max.y}, QPointF{frame.max.x, 1.0 - frame.min.y});
        Viewport view;
        view.setScreenSize(QSizeF{parts.size() > 1 ? placeOf(division.frames.back()).size() : size()});
        view.turnTo(area.level);
        view.showArea(area);
        views.push_back(view);
    }
    if (views.empty()) {
        return;
    }
    for (std::size_t i = 1; i < views.size(); ++i) {
        division.others.push_back({.viewport = views[i]});
    }
    set(std::move(division));
    canvas_.setModelViewport(views.front());
}

ModelDivision ModelPanes::take() {
    if (panes_.empty()) {
        return {};
    }
    ModelDivision division{std::exchange(frames_, {QRectF{0.0, 0.0, 1.0, 1.0}}), {}};
    for (auto* pane : std::exchange(panes_, {})) {
        division.others.push_back(std::move(pane->view));
        division.others.back().scene = {}; // a large picture
        pane->hide();
        pane->deleteLater();
    }
    arrange();
    return division;
}

void ModelPanes::set(ModelDivision division) {
    static_cast<void>(take());
    if (division.others.empty()) {
        return;
    }
    frames_ = std::move(division.frames);
    for (auto& view : division.others) {
        panes_.push_back(new Pane{*this, std::move(view)});
    }
    arrange();
}

void ModelPanes::activate(Pane& pane, const QPoint& clicked) {
    const auto cursor = pane.mapToGlobal(clicked);
    const auto at = static_cast<std::size_t>(std::ranges::find(panes_, &pane) - panes_.begin());
    canvas_.exchangeView(pane.view);
    std::swap(frames_.front(), frames_[at + 1]);
    arrange();
    canvas_.setFocus();
    // The cursor is over the canvas now: what follows it moves there at once.
    const auto here = canvas_.mapFromGlobal(cursor);
    QMouseEvent move{QEvent::MouseMove, QPointF{here}, QPointF{cursor}, Qt::NoButton, Qt::NoButton, Qt::NoModifier};
    QApplication::sendEvent(&canvas_, &move);
}

void ModelPanes::resizeEvent(QResizeEvent* event) {
    arrange();
    QWidget::resizeEvent(event);
}

void ModelPanes::paintEvent(QPaintEvent* /*event*/) {
    if (!isDivided()) {
        return;
    }
    QPainter painter{this};
    painter.fillRect(rect(), QColor{Shade{0xff2b2d30}});
    painter.fillRect(canvas_.geometry().adjusted(-kBorder, -kBorder, kBorder, kBorder), QColor{0x35, 0x74, 0xf0});
}

ModelPanes::Edges ModelPanes::edgesAt(const QPointF& at) const {
    constexpr double kReach = 4.0;
    Edges edges;
    if (!isDivided()) {
        return edges;
    }
    for (const auto& frame : frames_) { // every inner line is the left or upper side of some part
        const QRectF place{frame.x() * width(), frame.y() * height(), frame.width() * width(), frame.height() * height()};
        if (!place.adjusted(-kReach, -kReach, kReach, kReach).contains(at)) {
            continue;
        }
        if (frame.left() > 0.0 && std::abs(at.x() - place.left()) <= kReach) {
            edges.x = frame.left();
        }
        if (frame.top() > 0.0 && std::abs(at.y() - place.top()) <= kReach) {
            edges.y = frame.top();
        }
    }
    return edges;
}

void ModelPanes::mousePressEvent(QMouseEvent* event) {
    moved_ = event->button() == Qt::LeftButton ? edgesAt(event->position()) : Edges{};
}

void ModelPanes::mouseMoveEvent(QMouseEvent* event) {
    if (!event->buttons().testFlag(Qt::LeftButton)) {
        const auto edges = edgesAt(event->position());
        setCursor(
            edges.x && edges.y ? Qt::SizeAllCursor : edges.x ? Qt::SplitHCursor : edges.y ? Qt::SplitVCursor : Qt::ArrowCursor
        );
        return;
    }
    if (moved_.x) {
        moved_.x = moveSides(frames_, *moved_.x, event->position().x() / width());
    }
    if (moved_.y) {
        std::ranges::transform(frames_, frames_.begin(), transposed);
        moved_.y = moveSides(frames_, *moved_.y, event->position().y() / height());
        std::ranges::transform(frames_, frames_.begin(), transposed);
    }
    arrange();
}

void ModelPanes::mouseReleaseEvent(QMouseEvent* /*event*/) {
    if (const auto moved = std::exchange(moved_, {}); moved.x || moved.y) {
        emit divisionChanged();
    }
}

} // namespace microcad::ui
