#include <pongocad/ui/HyperlinkTarget.hpp>

#include <QDir>
#include <QFileInfo>
#include <QStringList>

namespace pongocad::ui {

namespace {

HyperlinkTarget::Kind kindOf(const QString& file) {
    static const QStringList drawings{QStringLiteral("pongo"), QStringLiteral("mcad"), QStringLiteral("dxf"), QStringLiteral("dwg")};
    static const QStringList documents{
        QStringLiteral("pdf"),  QStringLiteral("txt"),  QStringLiteral("csv"),  QStringLiteral("rtf"),  QStringLiteral("md"),
        QStringLiteral("doc"),  QStringLiteral("docx"), QStringLiteral("odt"),  QStringLiteral("xls"),  QStringLiteral("xlsx"),
        QStringLiteral("ods"),  QStringLiteral("ppt"),  QStringLiteral("pptx"), QStringLiteral("odp"),  QStringLiteral("png"),
        QStringLiteral("jpg"),  QStringLiteral("jpeg"), QStringLiteral("gif"),  QStringLiteral("bmp"),  QStringLiteral("tif"),
        QStringLiteral("tiff"), QStringLiteral("webp"), QStringLiteral("dwg"),  QStringLiteral("dwf"),  QStringLiteral("dwfx"),
    };
    const auto suffix = QFileInfo{file}.suffix();
    if (drawings.contains(suffix, Qt::CaseInsensitive)) {
        return HyperlinkTarget::Kind::Drawing;
    }
    return documents.contains(suffix, Qt::CaseInsensitive) ? HyperlinkTarget::Kind::Document : HyperlinkTarget::Kind::Other;
}

} // namespace

std::optional<HyperlinkTarget> hyperlinkTarget(const QString& address, const QString& folder) {
    QString text = address.trimmed();
    if (text.isEmpty()) {
        return std::nullopt;
    }
    if (text.startsWith(QLatin1String{"www."}, Qt::CaseInsensitive)) {
        text.prepend(QLatin1String{"https://"});
    }
    if (text.contains(QLatin1String{"://"}) || text.startsWith(QLatin1String{"mailto:"}, Qt::CaseInsensitive)) {
        const QUrl url{text};
        if (!url.isLocalFile()) {
            const bool known = url.scheme() == QLatin1String{"mailto"}
                || ((url.scheme() == QLatin1String{"http"} || url.scheme() == QLatin1String{"https"}) && !url.host().isEmpty());
            return url.isValid() && known ? std::optional{HyperlinkTarget{HyperlinkTarget::Kind::Page, url}} : std::nullopt;
        }
        text = url.toLocalFile();
    }
    text.replace(QLatin1Char{'\\'}, QLatin1Char{'/'}); // also on Linux: drawings come from Windows
    if (!QDir::isAbsolutePath(text)) {
        if (folder.isEmpty()) {
            return std::nullopt;
        }
        text = QDir{folder}.filePath(text);
    }
    // The path as it is given: a network one must not be looked at yet.
    const bool network = text.startsWith(QLatin1String{"//"});
    text = QDir::cleanPath(text);
    if (network && !text.startsWith(QLatin1String{"//"})) {
        text.prepend(QLatin1Char{'/'}); // Linux has no such paths and leaves one out
    }
    return HyperlinkTarget{kindOf(text), {}, text, network};
}

} // namespace pongocad::ui
