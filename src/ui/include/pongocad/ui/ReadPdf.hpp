#pragma once

// All that the program knows of reading PDF files. Another library for it
// changes only ReadPdf.cpp.

#include <QImage>
#include <QRect>
#include <QSize>
#include <QSizeF>
#include <QString>

#include <expected>
#include <vector>

namespace pongocad::ui {

/// Whether the program was built with a library for it.
[[nodiscard]] bool canReadPdf() noexcept;

/// The sizes of all pages, in inches. From any thread, as the next one.
[[nodiscard]] std::expected<std::vector<QSizeF>, QString> pdfPages(const QString& file);

/// The part `part` of a page (from 1) drawn as large as `whole`. What has no colour is see-through.
[[nodiscard]] std::expected<QImage, QString> readPdfPage(const QString& file, int page, const QSize& whole, const QRect& part);

/// For windows that ask for a file.
[[nodiscard]] QString pdfFilter();

} // namespace pongocad::ui
