#pragma once

// All that the program knows of reading PDF files. Another library for it
// changes only ReadPdf.cpp.

#include <QImage>
#include <QRect>
#include <QSize>
#include <QSizeF>
#include <QString>

#include <expected>
#include <optional>
#include <vector>

namespace pongocad::ui {

/// Whether the program was built with a library for it.
[[nodiscard]] bool canReadPdf() noexcept;

/// The sizes of all pages, in inches. From any thread, as the next one.
[[nodiscard]] std::expected<std::vector<QSizeF>, QString> pdfPages(const QString& file);

/// The part `part` of a page (from 1) drawn as large as `whole`. What has no colour is see-through.
[[nodiscard]] std::expected<QImage, QString> readPdfPage(const QString& file, int page, const QSize& whole, const QRect& part);

/// 500 when "1:500" is written on the page (from 1); nothing when there is none or it is not clear which one counts.
[[nodiscard]] std::optional<double> scaleOnPdfPage(const QString& file, int page);

/// Of a text, as above.
[[nodiscard]] std::optional<double> scaleInText(const QString& text);

/// For windows that ask for a file.
[[nodiscard]] QString pdfFilter();

} // namespace pongocad::ui
