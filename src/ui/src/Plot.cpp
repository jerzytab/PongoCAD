#include <pongocad/ui/Plot.hpp>

#include "Translated.hpp"

#include <pongocad/ui/EntityPainter.hpp>
#include <pongocad/ui/MapStore.hpp>
#include <pongocad/ui/GlyphPainter.hpp>
#include <pongocad/ui/Viewport.hpp>

#include <QFileInfo>
#include <QMarginsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPrinter>
#include <QSaveFile>

#include <algorithm>

namespace pongocad::ui {

namespace {

constexpr double kMillimetresPerInch = 25.4;

/// A sheet of any size, without margins: ours are part of the drawing.
bool setSheet(QPagedPaintDevice& device, const core::model::Layout& layout) {
    const bool landscape = layout.width > layout.height;
    const QSizeF portrait{std::min(layout.width, layout.height), std::max(layout.width, layout.height)};
    return device.setPageLayout(QPageLayout{
        QPageSize{portrait, QPageSize::Millimeter, QString{}, QPageSize::FuzzyMatch},
        landscape ? QPageLayout::Landscape : QPageLayout::Portrait,
        QMarginsF{}
    });
}

} // namespace

PlotPage modelPage(
    const core::model::Document& document, const core::model::Layout& sheet, std::optional<double> scale
) {
    const auto frame = sheet.printable();
    auto extents = document.computeExtents(core::model::SpaceId::model());
    for (const auto& layer : extents.isValid() ? std::vector<core::model::MapLayer>{} : document.mapContents().layers) {
        if (const auto reading = layer.visible && layer.isFile() ? MapStore::instance().mapNow({document, layer}) : MapStore::Reading{}; reading.map) {
            extents.expandToInclude(reading.map->boundingBox()); // nothing is drawn over the maps yet
        }
    }
    core::model::SheetView view;
    view.center = frame.center();
    // Room for the thickness of lines at the very edge of the drawing.
    const double room = 2.0 * std::min(sheet.margin, 1.0);
    view.width = frame.width() + room;
    view.height = frame.height() + room;
    if (extents.isValid()) {
        view.viewCenter = extents.center();
        const auto fits = [](double paper, double model) { return model > 1e-9 ? paper / model : 0.0; };
        const double across = fits(frame.width(), extents.width());
        const double up = fits(frame.height(), extents.height());
        const double largest = across > 0.0 && up > 0.0 ? std::min(across, up) : std::max(across, up);
        if (largest > 0.0) {
            view.scale = largest;
        }
    }
    if (scale) {
        view.scale = *scale;
    }
    return {sheet, view};
}

void paintPage(
    QPainter& painter, const core::model::Document& document, const PlotPage& page, double pixelsPerMm, bool isPreview
) {
    const auto& layout = page.layout;
    const QSizeF size{layout.width * pixelsPerMm, layout.height * pixelsPerMm};
    Viewport sheet;
    sheet.setScreenSize(size);
    sheet.showAt({0.0, layout.height}, QPointF{0.0, 0.0}, pixelsPerMm);

    DrawStyle style;
    style.pixelsPerMm = pixelsPerMm;
    style.thinnestPen = std::max(1.0, 0.05 * pixelsPerMm);
    style.pointArm = pixelsPerMm;
    style.onPaper = true;
    style.monochrome = layout.monochrome;
    style.viewFrames = false;
    style.printing = true;
    style.waiting = !isPreview;
    style.background = Qt::white;
    GlyphPainter glyphs;
    const EntityPainter objects{document, sheet, glyphs, style};

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setClipRect(QRectF{QPointF{0.0, 0.0}, size}, Qt::IntersectClip);
    if (page.model) {
        objects.drawModelIn(painter, *page.model);
    } else {
        objects.drawSpace(painter, layout.id);
    }
    painter.restore();
}

std::expected<void, QString> writePdf(
    const QString& path, const core::model::Document& document, const PlotPage& page
) {
    return writePdf(path, document, std::span{&page, 1});
}

std::expected<void, QString> writePdf(
    const QString& path, const core::model::Document& document, std::span<const PlotPage> pages
) {
    const auto failed = [&](const QString& why) {
        return std::unexpected{tl("File %1 cannot be saved: %2").arg(QFileInfo{path}.fileName(), why)};
    };
    if (pages.empty()) {
        return failed(tl("there is nothing to print"));
    }
    // An existing file is replaced only by a complete new one.
    QSaveFile file{path};
    if (!file.open(QIODevice::WriteOnly)) {
        return failed(file.errorString());
    }
    {
        QPdfWriter pdf{&file};
        pdf.setCreator(QStringLiteral("PongoCAD"));
        pdf.setTitle(QString::fromStdString(pages.front().layout.name));
        constexpr int kDotsPerInch = 1200;
        pdf.setResolution(kDotsPerInch);
        QPainter painter;
        for (const auto& page : pages) {
            if (!setSheet(pdf, page.layout)) { // for the page begun next
                return failed(tl("invalid sheet size"));
            }
            if (!(painter.isActive() ? pdf.newPage() : painter.begin(&pdf))) {
                return failed(tl("a page cannot be started"));
            }
            paintPage(painter, document, page, kDotsPerInch / kMillimetresPerInch);
        }
    }
    if (!file.commit()) {
        return failed(file.errorString());
    }
    return {};
}

std::expected<void, QString> printPage(
    QPrinter& printer, const core::model::Document& document, const PlotPage& page
) {
    printer.setFullPage(true);
    if (!setSheet(printer, page.layout)) {
        return std::unexpected{tl("The printer does not accept a %1 × %2 mm sheet.")
                                   .arg(page.layout.width)
                                   .arg(page.layout.height)};
    }
    QPainter painter;
    if (!painter.begin(&printer)) {
        return std::unexpected{tl("Printing on printer %1 cannot be started.").arg(printer.printerName())};
    }
    paintPage(painter, document, page, printer.resolution() / kMillimetresPerInch);
    if (!painter.end() || printer.printerState() == QPrinter::Error) {
        return std::unexpected{tl("Printer %1 reported an error.").arg(printer.printerName())};
    }
    return {};
}

} // namespace pongocad::ui
