#include <pongocad/ui/CanvasPreferences.hpp>

#include <QList>
#include <QSettings>
#include <QVariant>

#include <algorithm>
#include <cmath>
#include <type_traits>

namespace pongocad::ui {

namespace {

/// Calls `visit` with the key and the member for all but the colours.
template <typename Preferences, typename Visit>
void eachField(Preferences& p, Visit visit) {
    visit("canvas/showGrid", p.grid);
    visit("canvas/lineweights", p.lineweights);
    visit("canvas/lockedFaded", p.lockedFaded);
    visit("canvas/viewCube", p.viewCube);
    visit("canvas/axes", p.axes);
    visit("canvas/quickProperties", p.quickProperties);
    visit("canvas/suggestions", p.suggestions);
    visit("canvas/notes", p.notes);
    visit("cursor/arm", p.cursorArm);
    visit("cursor/full", p.cursorFull);
    visit("cursor/pickBox", p.pickBox);
    visit("cursor/grip", p.grip);
    visit("cursor/zoomStep", p.zoomStep);
    visit("cursor/wheelReversed", p.wheelReversed);
    visit("cursor/gestures", p.gestures);
    visit("precision/ortho", p.ortho);
    visit("precision/polar", p.polar);
    visit("precision/polarStep", p.polarStep);
    visit("precision/tracking", p.tracking);
    visit("precision/snapAperture", p.snapAperture);
    visit("precision/snapMarker", p.snapMarker);
    visit("precision/gridSnap", p.snap.gridSnapEnabled);
    visit("snap/enabled", p.snap.osnapEnabled);
    visit("snap/endpoint", p.snap.endpoint);
    visit("snap/midpoint", p.snap.midpoint);
    visit("snap/center", p.snap.center);
    visit("snap/geomCenter", p.snap.geomCenter);
    visit("snap/quadrant", p.snap.quadrant);
    visit("snap/intersection", p.snap.intersection);
    visit("snap/perpendicular", p.snap.perpendicular);
    visit("snap/tangent", p.snap.tangent);
    visit("snap/nearest", p.snap.nearest);
    visit("snap/node", p.snap.node);
    visit("snap/insertion", p.snap.insertion);
    visit("snap/extension", p.snap.extension);
    visit("snap/apparentIntersection", p.snap.apparentIntersection);
    visit("snap/parallel", p.snap.parallel);
    visit("snap/pageLines", p.snap.pageLines);
}

} // namespace

CanvasPreferences CanvasPreferences::clamped() const {
    auto out = *this;
    const auto keep = [](int& value, const PreferenceRange& range) { value = std::clamp(value, range.least, range.most); };
    keep(out.cursorArm, kCursorArms);
    keep(out.pickBox, kPickBoxes);
    keep(out.grip, kGrips);
    keep(out.zoomStep, kZoomSteps);
    keep(out.snapAperture, kSnapApertures);
    keep(out.snapMarker, kSnapMarkers);
    out.polarStep = std::isfinite(out.polarStep) ? std::clamp(out.polarStep, 1.0, 180.0) : 90.0;
    return out;
}

CanvasPreferences CanvasPreferences::load() {
    CanvasPreferences out;
    const QSettings settings;
    out.colors = DefaultCanvasColors::load();
    eachField(out, [&settings](const char* key, auto& value) {
        const QVariant stored = settings.value(QLatin1String{key});
        using Value = std::remove_reference_t<decltype(value)>;
        if (stored.isValid() && stored.canConvert<Value>()) {
            value = stored.value<Value>();
        }
    });
    return out.clamped();
}

void CanvasPreferences::save(const CanvasPreferences& before) const {
    if (colors != before.colors) {
        colors.save();
    }
    QList<QVariant> old;
    eachField(before, [&old](const char*, const auto& value) { old.append(QVariant{value}); });
    QSettings settings;
    qsizetype i = 0;
    eachField(*this, [&](const char* key, const auto& value) {
        if (old[i++] != QVariant{value}) {
            settings.setValue(QLatin1String{key}, value);
        }
    });
}

} // namespace pongocad::ui
