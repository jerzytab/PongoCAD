// CanvasWidget: snapping chosen for one point only.

#include "OsnapModes.hpp"
#include "Translated.hpp"

#include <microcad/ui/CanvasWidget.hpp>

#include <algorithm>

namespace microcad::ui {

using core::snap::SnapSettings;

QString osnapLabel(tools::SnapFlag flag) {
    const auto mode = std::ranges::find(kOsnapModes, flag, &OsnapMode::flag);
    return mode != kOsnapModes.end() ? tl(mode->label) : tl("No Snapping");
}

bool CanvasWidget::canSnapOnce(tools::SnapFlag flag) const {
    const bool fromPoint = flag == &SnapSettings::perpendicular || flag == &SnapSettings::tangent || flag == &SnapSettings::parallel;
    return isPointAcquisitionActive() && (!fromPoint || referencePoint());
}

void CanvasWidget::snapOnce(tools::SnapFlag flag) {
    if (!isPointAcquisitionActive()) {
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
    const bool found = trackingHit_ || (currentSnap_.isValid() && currentSnap_.type != core::snap::SnapType::Grid);
    if (!onceSnap_ || *onceSnap_ == nullptr || found) {
        return false;
    }
    emit consoleMessageRequested(tl("There is no such point here: %1").arg(osnapLabel(*onceSnap_)));
    return true;
}

} // namespace microcad::ui
