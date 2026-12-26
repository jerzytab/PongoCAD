// CanvasWidget: snapping chosen for one point only.

#include "OsnapModes.hpp"
#include "Translated.hpp"

#include <pongocad/ui/CanvasWidget.hpp>

#include <algorithm>

namespace pongocad::ui {

using core::snap::SnapSettings;

QString osnapLabel(tools::SnapFlag flag) {
    const auto mode = std::ranges::find(kOsnapModes, flag, &OsnapMode::flag);
    return mode != kOsnapModes.end() ? tl(mode->label) : tl("No Snapping");
}

bool CanvasWidget::canSnapOnce(tools::SnapFlag flag) const {
    const bool fromPoint = flag == &SnapSettings::perpendicular || flag == &SnapSettings::tangent || flag == &SnapSettings::parallel;
    return isPointAcquisitionActive() && (!fromPoint || referencePoint() || canTouch(flag));
}

bool CanvasWidget::canTouch(tools::SnapFlag flag) const {
    return !request_ && tool_ && tool_->touchUse() == tools::TouchUse::LineEnd && (flag == &SnapSettings::perpendicular || flag == &SnapSettings::tangent);
}

bool CanvasWidget::asksForTouched() const {
    return !request_ && tool_ && !awaitingToolSelection_ && tool_->touchUse() == tools::TouchUse::Objects;
}

bool CanvasWidget::updateTouch(const core::geometry::Vec2& rawWorld, double apertureWorld) {
    touch_.reset();
    if (asksForTouched()) {
        if (const auto curve = core::snap::curveAt(*document_, rawWorld, apertureWorld)) {
            touch_ = core::snap::Touch{core::snap::Touch::Kind::Tangent, *curve};
            currentSnap_ = {core::snap::SnapType::Tangent, curve->at, rawWorld.distanceTo(curve->at)};
        }
    } else if (onceSnap_ && canTouch(*onceSnap_)) {
        const bool tangent = *onceSnap_ == &SnapSettings::tangent;
        using enum core::snap::Touch::Kind;
        touch_ = core::snap::touchAt(*document_, rawWorld, apertureWorld, tangent ? Tangent : Perpendicular);
        if (touch_) {
            using core::snap::SnapType;
            currentSnap_ = {tangent ? SnapType::Tangent : SnapType::Perpendicular, touch_->curve.at, rawWorld.distanceTo(touch_->curve.at)};
        }
    }
    if (tool_) {
        tool_->setPointedTouch(touch_);
    }
    return touch_ || asksForTouched();
}

/// Tangent switched on for good works for the first point of a line, too.
void CanvasWidget::touchBySettings(const core::geometry::Vec2& rawWorld, double apertureWorld) {
    using core::snap::SnapType;
    const auto& settings = snapEngine_.settings();
    const bool nearer = trackingHit_ || (currentSnap_.isValid() && currentSnap_.type != SnapType::Nearest
        && currentSnap_.type != SnapType::Grid && rawWorld.distanceTo(currentSnap_.point) <= apertureWorld);
    if (onceSnap_ || nearer || !settings.osnapEnabled || !settings.tangent || !canTouch(&SnapSettings::tangent)) {
        return;
    }
    touch_ = core::snap::touchAt(*document_, rawWorld, apertureWorld, core::snap::Touch::Kind::Tangent);
    if (touch_) {
        currentSnap_ = {SnapType::Tangent, touch_->curve.at, rawWorld.distanceTo(touch_->curve.at)};
        tool_->setPointedTouch(touch_);
    }
}

void CanvasWidget::snapOnce(tools::SnapFlag flag) {
    if (!isPointAcquisitionActive() || asksForTouched()) { // the latter is always tangent
        return;
    }
    if (!canSnapOnce(flag)) {
        emit consoleMessageRequested(tl("%1: only from the second point on.").arg(osnapLabel(flag)));
        return;
    }
    onceSnap_ = flag;
    updateActiveSnap();
    emit consoleMessageRequested(tl("For the next point: %1").arg(osnapLabel(flag)));
    update();
}

bool CanvasWidget::snapOnceByWord(const QString& word) {
    const auto flag = isPointAcquisitionActive() ? tools::snapOfWord(word.toStdString()) : std::nullopt;
    if (flag) {
        emit toolInputTyped(word);
        snapOnce(*flag);
    }
    return flag.has_value();
}

SnapSettings CanvasWidget::snapNow() const {
    if (!onceSnap_) {
        return snapEngine_.settings();
    }
    auto out = tools::onlySnap(*onceSnap_, snapEngine_.settings());
    // Extensions are drawn from the ends the cursor has rested on.
    out.endpoint = out.endpoint || out.extension;
    return out;
}

bool CanvasWidget::missesOnceSnap() {
    if (asksForTouched() && !touch_) {
        emit consoleMessageRequested(tl("There is no line, circle or arc here."));
        return true;
    }
    const bool found = trackingHit_ || (currentSnap_.isValid() && currentSnap_.type != core::snap::SnapType::Grid);
    if (!onceSnap_ || *onceSnap_ == nullptr || found) {
        return false;
    }
    emit consoleMessageRequested(tl("There is no such point here: %1").arg(osnapLabel(*onceSnap_)));
    return true;
}

} // namespace pongocad::ui
