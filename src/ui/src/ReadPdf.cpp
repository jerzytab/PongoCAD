#include <pongocad/ui/ReadPdf.hpp>

#include "Translated.hpp"

#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

#ifdef PONGOCAD_READS_PDF
#include <QPdfDocument>
#include <QPdfDocumentRenderOptions>
#include <QPdfSelection>
#endif

namespace pongocad::ui {

QString pdfFilter() {
    return tl("PDF files (*.pdf)");
}

std::optional<double> scaleInText(const QString& text) {
    static const QRegularExpression kScale{
        QStringLiteral("(skal\\w*|scale|ma(?:ß|ss)stab)?[\\s:.=-]*(?<![\\d:.,])1\\s?:\\s?(\\d{1,3}(?:[ .\\x{a0}]000)+|\\d{2,7})(?![\\d:]|[.,]\\d)"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption
    };
    QSet<double> named; // with the word before them: these count more
    QSet<double> all;
    for (const auto& found : kScale.globalMatch(text)) {
        auto digits = found.captured(2);
        digits.removeIf([](QChar c) { return !c.isDigit(); });
        const double scale = digits.toDouble();
        if (scale < 10.0) {
            continue;
        }
        all.insert(scale);
        if (!found.captured(1).isEmpty()) {
            named.insert(scale);
        }
    }
    const auto& best = named.isEmpty() ? all : named;
    return best.size() == 1 ? std::optional{*best.begin()} : std::nullopt;
}

#ifdef PONGOCAD_READS_PDF

namespace {

constexpr double kPointsPerInch = 72.0;

std::expected<void, QString> open(QPdfDocument& document, const QString& file) {
    const auto name = QFileInfo{file}.fileName();
    switch (document.load(file)) {
        case QPdfDocument::Error::None: return {};
        case QPdfDocument::Error::FileNotFound: return std::unexpected{tl("There is no file %1.").arg(name)};
        case QPdfDocument::Error::IncorrectPassword:
        case QPdfDocument::Error::UnsupportedSecurityScheme:
            return std::unexpected{tl("%1 is protected with a password. Save a copy without it and attach the copy.").arg(name)};
        default: return std::unexpected{tl("%1 is not a PDF file, or it is damaged.").arg(name)};
    }
}

std::unexpected<QString> noPage(const QString& file, int page) {
    return std::unexpected{tl("%1 has no page %2.").arg(QFileInfo{file}.fileName()).arg(page)};
}

} // namespace

bool canReadPdf() noexcept {
    return true;
}

std::expected<std::vector<QSizeF>, QString> pdfPages(const QString& file) {
    QPdfDocument document;
    if (const auto opened = open(document, file); !opened) {
        return std::unexpected{opened.error()};
    }
    std::vector<QSizeF> out;
    for (int i = 0; i < document.pageCount(); ++i) {
        out.push_back(document.pagePointSize(i) / kPointsPerInch);
    }
    if (out.empty()) {
        return noPage(file, 1);
    }
    return out;
}

std::optional<double> scaleOnPdfPage(const QString& file, int page) {
    QPdfDocument document;
    if (!open(document, file) || page < 1 || page > document.pageCount()) {
        return std::nullopt;
    }
    return scaleInText(document.getAllText(page - 1).text());
}

std::expected<QImage, QString> readPdfPage(const QString& file, int page, const QSize& whole, const QRect& part) {
    QPdfDocument document;
    if (const auto opened = open(document, file); !opened) {
        return std::unexpected{opened.error()};
    }
    if (page < 1 || page > document.pageCount()) {
        return noPage(file, page);
    }
    QPdfDocumentRenderOptions options;
    options.setScaledSize(whole);
    options.setScaledClipRect(part);
    auto image = document.render(page - 1, part.size(), options);
    if (image.isNull()) {
        return std::unexpected{tl("%1 is not a PDF file, or it is damaged.").arg(QFileInfo{file}.fileName())};
    }
    return image.convertToFormat(QImage::Format_ARGB32_Premultiplied);
}

#else

namespace {

std::unexpected<QString> notHere() {
    return std::unexpected{tl("This version of PongoCAD was built without reading PDF files.")};
}

} // namespace

bool canReadPdf() noexcept {
    return false;
}

std::expected<std::vector<QSizeF>, QString> pdfPages(const QString& /*file*/) {
    return notHere();
}

std::optional<double> scaleOnPdfPage(const QString& /*file*/, int /*page*/) {
    return std::nullopt;
}

std::expected<QImage, QString> readPdfPage(const QString& /*file*/, int /*page*/, const QSize& /*whole*/, const QRect& /*part*/) {
    return notHere();
}

#endif

} // namespace pongocad::ui
