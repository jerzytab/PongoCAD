#include "NoteLook.hpp"

#include "Translated.hpp"

#include <pongocad/ui/ImageStore.hpp>

#include <QDateTime>
#include <QImageReader>
#include <QLocale>
#include <QStringList>

#include <algorithm>

namespace pongocad::ui {

QColor noteColor(core::model::NoteState state) {
    switch (state) {
        case core::model::NoteState::Open: return QColor{0xd1, 0x3f, 0x3f};
        case core::model::NoteState::InProgress: return QColor{0xc4, 0x7a, 0x12};
        case core::model::NoteState::Done: return QColor{0x3b, 0x8f, 0x45};
    }
    return {};
}

QString noteStateName(core::model::NoteState state) {
    switch (state) {
        case core::model::NoteState::Open: return tl("To do");
        case core::model::NoteState::InProgress: return tl("In progress");
        case core::model::NoteState::Done: return tl("Done");
    }
    return {};
}

QString noteOrigin(const core::model::Note& note) {
    QStringList known;
    if (!note.author.empty()) {
        known << QString::fromStdString(note.author);
    }
    if (const auto written = QDateTime::fromString(QString::fromStdString(note.written), Qt::ISODate); written.isValid()) {
        known << QLocale{}.toString(written, QLocale::ShortFormat);
    }
    return known.join(QStringLiteral(", "));
}

QImage photoFrom(const QString& file, int longest) {
    QImageReader reader{file};
    reader.setDecideFormatFromContent(true);
    reader.setAutoTransform(true); // phones save photos lying on their side
    if (const auto size = reader.size(); std::max(size.width(), size.height()) > longest) {
        reader.setScaledSize(size.scaled(longest, longest, Qt::KeepAspectRatio));
    }
    if (auto image = reader.read(); !image.isNull()) {
        return image;
    }
    return pictureSize(file)
        .and_then([&](const QSize& size) { return readPicture(file, QRect{{}, size}, QSize{longest, longest}); })
        .value_or(QImage{});
}

} // namespace pongocad::ui
