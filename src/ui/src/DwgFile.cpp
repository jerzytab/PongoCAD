#include "DwgFile.hpp"

#include "LongWork.hpp"
#include "Translated.hpp"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

namespace pongocad::ui {

namespace {

constexpr int kLongest = 120'000; // milliseconds, where nobody can cancel it

/// Only the one that comes with PongoCAD: another version could write something else.
QString converter() {
#ifdef _WIN32
    return QCoreApplication::applicationDirPath() + QStringLiteral("/pongocad-dwg.exe");
#else
    const QDir programs{QCoreApplication::applicationDirPath()};
    const auto beside = programs.filePath(QStringLiteral("pongocad-dwg")); // where it is built
    return QFileInfo::exists(beside) ? beside : QDir::cleanPath(programs.filePath(QStringLiteral("../lib/pongocad/pongocad-dwg")));
#endif
}

/// Runs it on a copy of `from` in `folder`, for a file `out` there. The names in the folder are plain: on Windows the
/// program cannot open paths with letters of other languages.
std::expected<QString, QString> converted(const QString& from, const QString& folder, const QString& in, const QString& out, const QString& failure, const LongWork* work) {
    const auto program = converter();
    if (!QFileInfo::exists(program)) {
        return std::unexpected{tl("The program that converts DWG files is missing: %1. Install PongoCAD again.").arg(QDir::toNativeSeparators(program))};
    }
    if (!QFileInfo::exists(from)) {
        return std::unexpected{tl("The file does not exist.")};
    }
    const QDir place{folder};
    if (!QFile::copy(from, place.filePath(in))) {
        return std::unexpected{tl("The file cannot be read.")};
    }
    QProcess process;
    process.setWorkingDirectory(folder);
    process.setStandardOutputFile(QProcess::nullDevice());
    process.setStandardErrorFile(QProcess::nullDevice());
    process.start(program, {in, out});
    if (!process.waitForStarted()) {
        return std::unexpected{tl("The program that converts DWG files cannot be started: %1").arg(process.errorString())};
    }
    constexpr int kLookMs = 100;
    QElapsedTimer clock;
    clock.start();
    while (!process.waitForFinished(kLookMs) && process.state() != QProcess::NotRunning) {
        const bool cancelled = work != nullptr && work->isCancelled();
        if (cancelled || (work == nullptr && clock.elapsed() > kLongest)) {
            process.kill();
            process.waitForFinished();
            return std::unexpected{cancelled ? tl("Cancelled.") : tl("Converting this DWG file takes too long.")};
        }
    }
    if (process.exitStatus() != QProcess::NormalExit || process.exitCode() != 0 || !QFileInfo::exists(place.filePath(out))) {
        return std::unexpected{failure};
    }
    return place.filePath(out);
}

} // namespace

std::expected<QString, QString> dwgAsDxf(const QString& dwg, const QString& folder, const LongWork* work) {
    return converted(dwg, folder, QStringLiteral("drawing.dwg"), QStringLiteral("drawing.dxf"),
        tl("This DWG file cannot be read. It is damaged or of a kind that PongoCAD does not know."), work);
}

std::expected<QString, QString> dxfAsDwg(const QString& dxf, const QString& folder, const LongWork* work) {
    return converted(dxf, folder, QStringLiteral("drawing.dxf"), QStringLiteral("drawing.dwg"),
        tl("The DWG file came out wrong and was not saved. Save the drawing as .dxf, which AutoCAD opens too."), work);
}

} // namespace pongocad::ui
