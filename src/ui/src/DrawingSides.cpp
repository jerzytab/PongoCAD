#include "DrawingSides.hpp"

#include <pongocad/core/model/Layout.hpp>
#include <pongocad/ui/CanvasColors.hpp>
#include <pongocad/ui/EntityPainter.hpp>
#include <pongocad/ui/GlyphPainter.hpp>
#include <pongocad/ui/Viewport.hpp>

#include <QHBoxLayout>
#include <QMouseEvent>
#include <QPainter>
#include <QPixmap>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

namespace pongocad::ui {

namespace model = core::model;
using core::commands::Change;
using core::commands::Difference;

/// Only to be looked at: the wheel zooms, a drag moves, a double click shows all.
class DrawingSides::Side final : public QWidget {
public:
    struct Seen {
        const model::Document* document{nullptr};
        model::SpaceId space{};
        std::vector<std::pair<model::EntityId, QColor>> marked{};
    };

    struct Told {
        std::function<void()> moved;
        std::function<void()> resized;
        std::function<void()> wantsAll;
    };

    Side(const char* name, Told told, QWidget* parent) : QWidget{parent}, told_{std::move(told)} {
        setObjectName(QLatin1String{name});
        setMinimumSize(80, 80);
        setCursor(Qt::OpenHandCursor);
        setAttribute(Qt::WA_OpaquePaintEvent);
    }

    void see(Seen seen) {
        seen_ = std::move(seen);
        drawAnew();
    }
    void drawAnew() {
        picture_ = {};
        update();
    }
    [[nodiscard]] Viewport& view() noexcept { return view_; }
    [[nodiscard]] const Viewport& view() const noexcept { return view_; }

protected:
    void paintEvent(QPaintEvent*) override {
        const qreal dpr = devicePixelRatioF();
        const QSize wanted = (QSizeF{size()} * dpr).toSize();
        if (picture_.size() != wanted) {
            picture_ = QPixmap{wanted};
            picture_.setDevicePixelRatio(dpr);
            QPainter into{&picture_};
            draw(into);
        }
        QPainter{this}.drawPixmap(0, 0, picture_);
    }
    void resizeEvent(QResizeEvent*) override {
        view_.resizeAroundMiddle(size());
        told_.resized();
    }
    void wheelEvent(QWheelEvent* event) override {
        constexpr double kNotch = 120.0;
        constexpr double kStep = 1.2;
        view_.zoomAt(event->position(), std::pow(kStep, event->angleDelta().y() / kNotch));
        drawAnew();
        told_.moved();
        event->accept();
    }
    void mousePressEvent(QMouseEvent* event) override {
        from_ = event->position();
        setCursor(Qt::ClosedHandCursor);
    }
    void mouseMoveEvent(QMouseEvent* event) override {
        if (event->buttons() == Qt::NoButton) {
            return;
        }
        const auto by = event->position() - std::exchange(from_, event->position());
        view_.panByScreenDelta(by.x(), by.y());
        drawAnew();
        told_.moved();
    }
    void mouseReleaseEvent(QMouseEvent*) override { setCursor(Qt::OpenHandCursor); }
    void mouseDoubleClickEvent(QMouseEvent*) override { told_.wantsAll(); }

private:
    void draw(QPainter& painter) {
        const auto* layout = seen_.document != nullptr ? seen_.document->findLayout(seen_.space) : nullptr;
        const bool onPaper = layout != nullptr;
        const auto defaults = DefaultCanvasColors::load();
        const auto ground = seen_.document != nullptr ? CanvasColors::of(seen_.document->project(), defaults).background : CanvasColors::of({}, defaults).background;
        painter.fillRect(rect(), ground);
        if (seen_.document == nullptr) {
            return;
        }
        if (onPaper) {
            const auto sheet = layout->sheet();
            painter.fillRect(QRectF{view_.worldToScreen(sheet.min), view_.worldToScreen(sheet.max)}.normalized(), Qt::white);
        }
        DrawStyle style;
        style.background = ground;
        style.onPaper = onPaper;
        const EntityPainter objects{*seen_.document, view_, glyphs_, style};
        painter.setRenderHint(QPainter::Antialiasing);
        objects.drawSpace(painter, seen_.space);
        if (seen_.marked.empty()) {
            return;
        }
        QColor veil = onPaper ? QColor{Qt::white} : ground;
        constexpr int kVeil = 130;
        veil.setAlpha(kVeil);
        painter.fillRect(rect(), veil);
        const auto visible = view_.visibleWorldBounds();
        for (const auto& [id, color] : seen_.marked) {
            const auto* entity = seen_.document->findEntity(id);
            if (entity != nullptr && entity->space == seen_.space && model::searchBounds(entity->geometry).intersects(visible)) {
                constexpr double kWidth = 2.0;
                objects.drawShape(painter, entity->geometry, QPen{color, kWidth});
            }
        }
    }

    Seen seen_{};
    Viewport view_{};
    GlyphPainter glyphs_{};
    QPixmap picture_{};
    QPointF from_{};
    Told told_;
};

DrawingSides::DrawingSides(QWidget* parent) : QWidget{parent} {
    auto* layout = new QHBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);
    const auto sideOf = [this](const char* name, Side*& side) {
        const auto moved = [this, &side] {
            whole_ = false;
            follow(*side);
        };
        const auto resized = [this] {
            if (whole_) {
                showWhole();
            }
        };
        return new Side{name, {.moved = moved, .resized = resized, .wantsAll = [this] { showWhole(); }}, this};
    };
    before_ = sideOf("drawingBefore", before_);
    now_ = sideOf("drawingNow", now_);
    layout->addWidget(before_, 1);
    layout->addWidget(now_, 1);
}

void DrawingSides::clear() {
    before_->see({});
    now_->see({});
    difference_.reset();
}

void DrawingSides::fill(std::shared_ptr<const DrawingDifference> difference, bool anew) {
    before_->see({}); // nothing of the old one may be painted any more
    now_->see({});
    difference_ = std::move(difference);
    showAllChanges();
    if (anew) {
        showWhole();
    }
}

void DrawingSides::showAllChanges() {
    if (difference_ == nullptr || difference_->comparison.other == nullptr) {
        return;
    }
    const auto& changes = difference_->comparison.changes;
    PastChange all;
    const bool inModel = changes.empty() || std::ranges::contains(changes, model::SpaceId::model(), &Change::space);
    all.look.spaceOfBoth = inModel ? model::SpaceId::model() : changes.front().space;
    for (const auto& change : changes) {
        all.look.onlyHere.push_back(change.here);
        all.look.onlyThere.push_back(change.there);
    }
    showChange(all);
}

void DrawingSides::showChange(const PastChange& change) {
    if (difference_ == nullptr || difference_->comparison.other == nullptr) {
        return;
    }
    const auto wanted = [](const std::vector<model::EntityId>& one, const std::vector<model::EntityId>& two) {
        std::vector<model::EntityId> out{one};
        out.insert(out.end(), two.begin(), two.end());
        std::ranges::sort(out, {}, &model::EntityId::value);
        return out;
    };
    const auto isIn = [](const std::vector<model::EntityId>& ids, model::EntityId id) {
        return id.value != 0 && std::ranges::binary_search(ids, id.value, {}, &model::EntityId::value);
    };
    const auto idsBefore = wanted(change.look.onlyHere, change.look.changedHere);
    const auto idsNow = wanted(change.look.onlyThere, change.look.changedThere);
    space_ = change.look.spaceOfBoth;
    Side::Seen before{.document = &difference_->before, .space = space_};
    Side::Seen now{.document = difference_->comparison.other.get(), .space = space_};
    const auto colors = ComparedLook::colors(true);
    for (const auto& one : difference_->comparison.changes) {
        if (!isIn(idsBefore, one.here) && !isIn(idsNow, one.there)) {
            continue;
        }
        const bool changed = one.kind == Difference::Changed;
        if (one.here.value != 0) {
            before.marked.emplace_back(one.here, changed ? colors.changed : colors.here);
        }
        if (one.there.value != 0) {
            now.marked.emplace_back(one.there, changed ? colors.changed : colors.there);
        }
    }
    before_->see(std::move(before));
    now_->see(std::move(now));
    if (change.area.isValid()) {
        whole_ = false;
        before_->view().zoomToBox(change.area);
        before_->drawAnew();
        follow(*before_);
    }
}

void DrawingSides::showWhole() {
    if (difference_ == nullptr || difference_->comparison.other == nullptr) {
        return;
    }
    whole_ = true;
    auto whole = difference_->before.computeExtents(space_);
    whole.expandToInclude(difference_->comparison.other->computeExtents(space_));
    if (whole.isValid()) {
        before_->view().zoomToBox(whole);
        before_->drawAnew();
        follow(*before_);
    }
}

void DrawingSides::follow(const Side& moved) {
    auto& other = &moved == before_ ? *now_ : *before_;
    other.view() = moved.view();
    other.view().resizeAroundMiddle(other.size());
    other.drawAnew();
}

} // namespace pongocad::ui
