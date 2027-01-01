#include "DrawingSides.hpp"

#include "DrawingView.hpp"

#include <QHBoxLayout>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace model = core::model;
using core::commands::Change;
using core::commands::Difference;

DrawingSides::DrawingSides(QWidget* parent) : QWidget{parent} {
    auto* layout = new QHBoxLayout{this};
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);
    const auto sideOf = [this](const char* name, DrawingView*& side) {
        const auto moved = [this, &side] {
            whole_ = false;
            follow(*side);
        };
        const auto resized = [this] {
            if (whole_) {
                showWhole();
            }
        };
        return new DrawingView{name, {.moved = moved, .resized = resized, .wantsAll = [this] { showWhole(); }}, this};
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
    DrawingView::Seen before{.document = &difference_->before, .space = space_};
    DrawingView::Seen now{.document = difference_->comparison.other.get(), .space = space_};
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

void DrawingSides::follow(const DrawingView& moved) { (&moved == before_ ? now_ : before_)->follow(moved); }

} // namespace pongocad::ui
