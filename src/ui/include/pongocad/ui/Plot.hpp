#pragma once

#include <pongocad/core/model/Document.hpp>

#include <QString>

#include <expected>
#include <optional>
#include <span>

class QPainter;
class QPagedPaintDevice;
class QPrinter;

namespace pongocad::ui {

/// One printed sheet.
struct PlotPage {
    core::model::Layout layout{};
    /// Set to print the model without a layout: this view of it, instead of
    /// the objects of `layout`.
    std::optional<core::model::SheetView> model{};
};

/// The whole model on a sheet, at `scale` (paper millimetres per unit) or as
/// large as fits.
[[nodiscard]] PlotPage modelPage(
    const core::model::Document& document, const core::model::Layout& sheet, std::optional<double> scale
);

/// Draws the page as it comes out of the printer. The top left corner of the
/// sheet is at the origin of the painter. A preview does not wait for maps from the internet.
void paintPage(
    QPainter& painter, const core::model::Document& document, const PlotPage& page, double pixelsPerMm, bool isPreview = false
);

/// One file with all the pages, each of its own size.
[[nodiscard]] std::expected<void, QString> writePdf(
    const QString& path, const core::model::Document& document, std::span<const PlotPage> pages
);
[[nodiscard]] std::expected<void, QString> writePdf(
    const QString& path, const core::model::Document& document, const PlotPage& page
);

/// Prints on a printer that is already chosen. Its driver may still cut off
/// what lies outside the area it can reach.
[[nodiscard]] std::expected<void, QString> printPage(
    QPrinter& printer, const core::model::Document& document, const PlotPage& page
);

} // namespace pongocad::ui
