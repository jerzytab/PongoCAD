#include <microcad/ui/Plot.hpp>

#include <microcad/ui/EntityPainter.hpp>
#include <microcad/ui/GlyphPainter.hpp>
#include <microcad/ui/Viewport.hpp>

#include <QFileInfo>
#include <QMarginsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QPrinter>
#include <QSaveFile>

#include <algorithm>

namespace microcad::ui {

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
    const auto extents = document.computeExtents(core::model::SpaceId::model());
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
    QPainter& painter, const core::model::Document& document, const PlotPage& page, double pixelsPerMm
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
        return std::unexpected{QStringLiteral("Nie można zapisać pliku %1: %2").arg(QFileInfo{path}.fileName(), why)};
    };
    if (pages.empty()) {
        return failed(QStringLiteral("nie ma czego drukować"));
    }
    // An existing file is replaced only by a complete new one.
    QSaveFile file{path};
    if (!file.open(QIODevice::WriteOnly)) {
        return failed(file.errorString());
    }
    {
        QPdfWriter pdf{&file};
        pdf.setCreator(QStringLiteral("MicroCAD"));
        pdf.setTitle(QString::fromStdString(pages.front().layout.name));
        constexpr int kDotsPerInch = 1200;
        pdf.setResolution(kDotsPerInch);
        QPainter painter;
        for (const auto& page : pages) {
            if (!setSheet(pdf, page.layout)) { // for the page begun next
                return failed(QStringLiteral("niepoprawny rozmiar arkusza"));
            }
            if (!(painter.isActive() ? pdf.newPage() : painter.begin(&pdf))) {
                return failed(QStringLiteral("nie można rozpocząć strony"));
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
        return std::unexpected{QStringLiteral("Drukarka nie przyjmuje arkusza %1 × %2 mm.")
                                   .arg(page.layout.width)
                                   .arg(page.layout.height)};
    }
    QPainter painter;
    if (!painter.begin(&printer)) {
        return std::unexpected{QStringLiteral("Nie można rozpocząć wydruku na drukarce %1.").arg(printer.printerName())};
    }
    paintPage(painter, document, page, printer.resolution() / kMillimetresPerInch);
    if (!painter.end() || printer.printerState() == QPrinter::Error) {
        return std::unexpected{QStringLiteral("Drukarka %1 zgłosiła błąd.").arg(printer.printerName())};
    }
    return {};
}

} // namespace microcad::ui
