#include "DwgFile.hpp"

#include "Translated.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

namespace pongocad::ui {

namespace {

constexpr int kLongest = 120'000; // milliseconds

/// Only the one that comes with PongoCAD: another version could write something else.
QString converter() {
#ifdef _WIN32
    return QCoreApplication::applicationDirPath() + QStringLiteral("/dwg2dxf.exe");
#else
    const QDir programs{QCoreApplication::applicationDirPath()};
    const auto beside = programs.filePath(QStringLiteral("dwg2dxf")); // where it is built
    return QFileInfo::exists(beside) ? beside : QDir::cleanPath(programs.filePath(QStringLiteral("../lib/pongocad/dwg2dxf")));
#endif
}

} // namespace

std::expected<QString, QString> dwgAsDxf(const QString& dwg, const QString& folder) {
    const auto program = converter();
    if (!QFileInfo::exists(program)) {
        return std::unexpected{tl("The program that reads DWG files is missing: %1. Install PongoCAD again.").arg(QDir::toNativeSeparators(program))};
    }
    if (!QFileInfo::exists(dwg)) {
        return std::unexpected{tl("The file does not exist.")};
    }
    // A copy with a plain name: on Windows the program cannot open paths with letters of other languages.
    const QString in = QStringLiteral("drawing.dwg");
    const QString out = QStringLiteral("drawing.dxf");
    const QDir place{folder};
    if (!QFile::copy(dwg, place.filePath(in))) {
        return std::unexpected{tl("The file cannot be read.")};
    }
    QProcess process;
    process.setWorkingDirectory(folder);
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, {QStringLiteral("-y"), QStringLiteral("-o"), out, in});
    if (!process.waitForStarted()) {
        return std::unexpected{tl("The program that reads DWG files cannot be started: %1").arg(process.errorString())};
    }
    if (!process.waitForFinished(kLongest)) {
        process.kill();
        process.waitForFinished();
        return std::unexpected{tl("Reading this DWG file takes too long. It may be damaged.")};
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 || !QFileInfo::exists(place.filePath(out))) {
        return std::unexpected{tl("This DWG file cannot be read. It is damaged or of a kind that PongoCAD does not know.")};
    }
    return place.filePath(out);
}

} // namespace pongocad::ui
