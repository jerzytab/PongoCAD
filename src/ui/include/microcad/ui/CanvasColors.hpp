#pragma once

#include <microcad/core/model/ProjectSettings.hpp>

#include <QColor>
#include <QPixmap>
#include <QSize>

#include <optional>

namespace microcad::ui {

[[nodiscard]] QColor toQColor(const core::geometry::Rgb& color);
[[nodiscard]] core::geometry::Rgb toRgb(const QColor& color);

/// For drawings that have no colours of their own; kept between sessions.
struct DefaultCanvasColors {
    std::optional<core::geometry::Rgb> background{};
    std::optional<core::geometry::Rgb> grid{};
    std::optional<core::geometry::Rgb> blockEditor{}; ///< the background there; none: from the one of the drawing

    bool operator==(const DefaultCanvasColors&) const = default;

    [[nodiscard]] static DefaultCanvasColors load();
    void save() const;
};

/// What the model is drawn on.
struct CanvasColors {
    QColor background;
    QColor gridMinor;
    QColor gridMajor;

    [[nodiscard]] static CanvasColors of(const core::model::ProjectSettings& project, const DefaultCanvasColors& defaults);
    /// While a block is edited: plainly another place, but as light or dark as the drawing.
    [[nodiscard]] static CanvasColors ofBlockEditor(const core::model::ProjectSettings& project, const DefaultCanvasColors& defaults);
};

/// White lines and the cursor have to be dark on it.
[[nodiscard]] bool isLight(const QColor& background);

/// A piece of the canvas with a few lines, for the dialog.
[[nodiscard]] QPixmap canvasSample(const CanvasColors& colors, const QSize& size, qreal devicePixelRatio);

} // namespace microcad::ui
