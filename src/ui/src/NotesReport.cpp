#include "NotesReport.hpp"

#include "NoteLook.hpp"
#include "Translated.hpp"

#include <pongocad/ui/Plot.hpp>

#include <QDate>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFontMetricsF>
#include <QLocale>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>
#include <QTextLayout>

#include <algorithm>
#include <cmath>

namespace pongocad::ui {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

constexpr double kMillimetresPerInch = 25.4;
constexpr int kDotsPerInch = 600;
constexpr double kDotsPerMm = kDotsPerInch / kMillimetresPerInch;
constexpr QSizeF kPage{210.0, 297.0};
constexpr double kMargin = 18.0;
constexpr double kGap = 4.0;
constexpr QSizeF kPicture{(210.0 - 2.0 * kMargin - kGap) / 2.0, 62.0};

/// Everything in millimetres from the top left corner of the sheet.
class Report {
public:
    Report(QPdfWriter& pdf, QPainter& painter, const model::Document& document) : pdf_{pdf}, painter_{painter}, document_{document} {}

    void begin(const QString& title, std::span<const model::Note> notes) {
        write(tl("Report of Notes"), fontOf(16.0, true));
        write(title, fontOf(11.0, false));
        write(QLocale{}.toString(QDate::currentDate(), QLocale::LongFormat), fontOf(9.0, false));
        const auto count = [&](model::NoteState state) { return std::ranges::count(notes, state, &model::Note::state); };
        write(
            tl("Notes: %1. To do: %2, in progress: %3, done: %4.")
                .arg(notes.size()).arg(count(model::NoteState::Open)).arg(count(model::NoteState::InProgress)).arg(count(model::NoteState::Done)),
            fontOf(9.0, false)
        );
        y_ += kGap;
    }

    void add(const model::Note& note) {
        constexpr double kHead = 7.0;
        constexpr double kSomeText = 12.0; // no heading alone at the foot of a page
        if (y_ + kGap + kHead + kPicture.height() + kSomeText > kPage.height() - kMargin) {
            turnPage();
        }
        painter_.fillRect(dots({kMargin, y_, kPage.width() - 2.0 * kMargin, kHead}), noteColor(note.state));
        painter_.setPen(Qt::white);
        const auto head = dots({kMargin + 2.0, y_, kPage.width() - 2.0 * kMargin - 4.0, kHead});
        painter_.setFont(fontOf(10.0, true));
        painter_.drawText(head, Qt::AlignLeft | Qt::AlignVCenter, QStringLiteral("%1. %2").arg(note.number).arg(noteStateName(note.state)));
        painter_.setFont(fontOf(8.5, false));
        painter_.drawText(head, Qt::AlignRight | Qt::AlignVCenter, noteOrigin(note));
        y_ += kHead + 2.0;

        drawPlace(note, {{kMargin, y_}, kPicture});
        drawPhoto(note, {{kMargin + kPicture.width() + kGap, y_}, kPicture});
        y_ += kPicture.height() + 2.0;
        if (model::objectsOf(document_, note).empty()) {
            write(tl("Its objects were erased."), fontOf(9.0, false));
        }
        for (const auto& line : QString::fromStdString(note.text).split(QLatin1Char{'\n'})) {
            write(line, fontOf(10.0, false));
        }
        y_ += 2.0 * kGap;
    }

    void finish() {
        painter_.setPen(Qt::darkGray);
        painter_.setFont(fontOf(8.0, false));
        painter_.drawText(dots({kMargin, kPage.height() - 14.0, kPage.width() - 2.0 * kMargin, 6.0}), Qt::AlignCenter, tl("Page %1").arg(page_));
    }

private:
    [[nodiscard]] static QRectF dots(const QRectF& mm) {
        return {mm.topLeft() * kDotsPerMm, mm.size() * kDotsPerMm};
    }
    [[nodiscard]] QFont fontOf(double points, bool bold) const {
        QFont font{QStringLiteral("Arial")};
        font.setPointSizeF(points);
        font.setBold(bold);
        return {font, &pdf_};
    }

    void turnPage() {
        finish();
        pdf_.newPage();
        ++page_;
        y_ = kMargin;
    }

    /// As many lines as it takes, also over pages.
    void write(const QString& text, const QFont& font) {
        const double high = QFontMetricsF{font, &pdf_}.height() / kDotsPerMm;
        if (text.isEmpty()) {
            y_ += high;
            return;
        }
        QTextLayout layout{text, font, &pdf_};
        layout.beginLayout();
        for (auto line = layout.createLine(); line.isValid(); line = layout.createLine()) {
            line.setLineWidth((kPage.width() - 2.0 * kMargin) * kDotsPerMm);
        }
        layout.endLayout();
        for (int i = 0; i < layout.lineCount(); ++i) {
            if (y_ + high > kPage.height() - kMargin) {
                turnPage();
            }
            painter_.setPen(Qt::black);
            layout.lineAt(i).draw(&painter_, QPointF{kMargin, y_} * kDotsPerMm);
            y_ += high;
        }
    }

    void drawPlace(const model::Note& note, const QRectF& frame) {
        geo::BoundingBox objects;
        for (const auto id : model::objectsOf(document_, note)) {
            objects.expandToInclude(document_.findEntity(id)->boundingBox());
        }
        if (!objects.isValid() || !std::isfinite(objects.width() + objects.height())) { // lines may have no end
            objects = {note.place, note.place};
        }
        PlotPage page;
        double perMm = kDotsPerMm;
        QPointF corner = frame.topLeft() * kDotsPerMm;
        const auto layout = std::ranges::find(document_.layouts(), note.space, &model::Layout::id);
        if (note.space.isModel() || layout == document_.layouts().end()) {
            page.layout.width = frame.width();
            page.layout.height = frame.height();
            page.layout.margin = 0.0;
            page.model = viewOf(objects, frame.size());
        } else { // the whole sheet
            page.layout = *layout;
            const double scale = std::min(frame.width() / layout->width, frame.height() / layout->height);
            perMm *= scale;
            corner += QPointF{frame.width() - layout->width * scale, frame.height() - layout->height * scale} * 0.5 * kDotsPerMm;
        }
        painter_.save();
        painter_.setClipRect(dots(frame));
        painter_.translate(corner);
        paintPage(painter_, document_, page, perMm);
        // Around the objects, so that one knows which are meant.
        const auto onSheet = [&](const geo::Vec2& p) {
            const auto at = page.model ? page.model->toSheet(p) : p;
            return QPointF{at.x, page.layout.height - at.y} * perMm;
        };
        constexpr double kRoom = 1.5;
        QPen pen{noteColor(note.state), 0.5 * kDotsPerMm};
        painter_.setPen(pen);
        painter_.setBrush(Qt::NoBrush);
        const double room = kRoom * kDotsPerMm;
        painter_.drawRect(QRectF{onSheet(objects.min), onSheet(objects.max)}.normalized().adjusted(-room, -room, room, room));
        painter_.restore();
        drawFrame(frame);
    }

    /// The objects with some of what is around them.
    [[nodiscard]] model::SheetView viewOf(const geo::BoundingBox& objects, const QSizeF& size) const {
        constexpr double kAround = 2.5;
        model::SheetView view;
        view.center = {size.width() / 2.0, size.height() / 2.0};
        view.width = size.width();
        view.height = size.height();
        view.viewCenter = objects.center();
        const auto whole = document_.computeExtents(model::SpaceId::model());
        const double least = whole.isValid() ? std::hypot(whole.width(), whole.height()) / 50.0 : 0.0; // a point has no size
        const double wide = std::max({objects.width() * kAround, least, 1e-6});
        const double high = std::max({objects.height() * kAround, least, 1e-6});
        view.scale = std::min(size.width() / wide, size.height() / high);
        return view;
    }

    void drawPhoto(const model::Note& note, const QRectF& frame) {
        if (note.picture.empty()) {
            return;
        }
        constexpr int kLongest = 1600;
        const auto file = QString::fromStdString(note.picture);
        const auto photo = photoFrom(file, kLongest);
        if (photo.isNull()) {
            painter_.setPen(Qt::darkGray);
            painter_.setFont(fontOf(9.0, false));
            painter_.drawText(dots(frame.adjusted(2.0, 2.0, -2.0, -2.0)), Qt::AlignCenter | Qt::TextWordWrap, tl("The photo is missing: %1").arg(QDir::toNativeSeparators(file)));
            drawFrame(frame);
            return;
        }
        const auto size = QSizeF{photo.size()}.scaled(frame.size(), Qt::KeepAspectRatio);
        QRectF place{{}, size};
        place.moveCenter(frame.center());
        painter_.drawImage(dots(place), photo);
    }

    void drawFrame(const QRectF& frame) {
        painter_.setBrush(Qt::NoBrush);
        painter_.setPen(QPen{Qt::gray, 0.2 * kDotsPerMm});
        painter_.drawRect(dots(frame));
    }

    QPdfWriter& pdf_;
    QPainter& painter_;
    const model::Document& document_;
    double y_{kMargin};
    int page_{1};
};

} // namespace

std::expected<void, QString> writeNotesPdf(
    const QString& path, const core::model::Document& document, std::span<const core::model::Note> notes, const QString& title
) {
    const auto failed = [&](const QString& why) {
        return std::unexpected{tl("File %1 cannot be saved: %2").arg(QFileInfo{path}.fileName(), why)};
    };
    // An existing file is replaced only by a complete new one.
    QSaveFile file{path};
    if (!file.open(QIODevice::WriteOnly)) {
        return failed(file.errorString());
    }
    {
        QPdfWriter pdf{&file};
        pdf.setCreator(QStringLiteral("PongoCAD"));
        pdf.setTitle(QStringLiteral("%1 - %2").arg(tl("Report of Notes"), title));
        pdf.setResolution(kDotsPerInch);
        pdf.setPageLayout(QPageLayout{QPageSize{QPageSize::A4}, QPageLayout::Portrait, QMarginsF{}});
        QPainter painter;
        if (!painter.begin(&pdf)) {
            return failed(tl("a page cannot be started"));
        }
        Report report{pdf, painter, document};
        report.begin(title, notes);
        std::ranges::for_each(notes, [&](const auto& note) { report.add(note); });
        report.finish();
    }
    if (!file.commit()) {
        return failed(file.errorString());
    }
    return {};
}

} // namespace pongocad::ui
