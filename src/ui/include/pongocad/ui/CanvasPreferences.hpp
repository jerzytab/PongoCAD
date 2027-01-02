#pragma once

#include <pongocad/core/snap/SnapEngine.hpp>
#include <pongocad/ui/CanvasColors.hpp>

namespace pongocad::ui {

/// How the user likes to draw: the same in every drawing, kept between sessions.
/// Sizes are in pixels.
struct CanvasPreferences {
    DefaultCanvasColors colors{};
    bool grid{true};
    bool lineweights{true};
    bool lockedFaded{true}; ///< objects on locked layers
    bool viewCube{true};
    bool axes{true};
    bool quickProperties{false}; ///< beside the selected objects
    bool notes{true};            ///< pins of the notes
    bool suggestions{true};      ///< commands for the selected objects, above them

    int cursorArm{48};
    bool cursorFull{false}; ///< arms as long as the canvas
    int pickBox{8};
    int grip{7};
    int zoomStep{18}; ///< percent for a notch of the wheel
    bool wheelReversed{false};
    bool gestures{true}; ///< with the right button held

    bool ortho{false};
    bool polar{true};
    double polarStep{90.0}; ///< degrees
    bool tracking{true};
    core::snap::SnapSettings snap{};
    int snapAperture{11};
    int snapMarker{11};

    bool operator==(const CanvasPreferences&) const = default;

    /// With sizes that can be used, whatever was given.
    [[nodiscard]] CanvasPreferences clamped() const;

    [[nodiscard]] static CanvasPreferences load();
    /// Writes what differs from `before`.
    void save(const CanvasPreferences& before) const;
};

/// Allowed sizes, also for the sliders.
struct PreferenceRange {
    int least;
    int most;
};
inline constexpr PreferenceRange kCursorArms{8, 200};
inline constexpr PreferenceRange kPickBoxes{4, 30};
inline constexpr PreferenceRange kGrips{5, 21};
inline constexpr PreferenceRange kZoomSteps{5, 80};
inline constexpr PreferenceRange kSnapApertures{4, 40};
inline constexpr PreferenceRange kSnapMarkers{7, 31};

} // namespace pongocad::ui
