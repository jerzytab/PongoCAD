#pragma once

namespace pongocad::core::model {

/// When lines round something are drawn. The numbers are those of IMAGEFRAME.
enum class FrameMode { Hidden = 0, Printed = 1, ScreenOnly = 2 };

/// How the drawing shows its pictures and underlays.
struct ImageSettings {
    FrameMode imageFrames{FrameMode::ScreenOnly};  ///< IMAGEFRAME
    FrameMode clipFrames{FrameMode::Hidden};       ///< XCLIPFRAME: round clipped blocks and underlays
    bool draft{false};                             ///< IMAGEQUALITY: faster but coarser on the screen

    [[nodiscard]] bool operator==(const ImageSettings&) const noexcept = default;
};

} // namespace pongocad::core::model
