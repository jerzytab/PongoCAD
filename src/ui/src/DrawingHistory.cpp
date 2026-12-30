#include <pongocad/ui/DrawingHistory.hpp>

#include <pongocad/io/native/NativeSerializer.hpp>

#include "Translated.hpp"

#include <QCborArray>
#include <QCborMap>
#include <QCborValue>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QTemporaryDir>
#include <QUuid>

#include <algorithm>
#include <utility>

namespace pongocad::ui {

namespace {

constexpr int kFormat = 1;
const QLatin1String kFormatKey{"pongocad-history"};
const QLatin1String kVersions{"versions"};
const QLatin1String kId{"id"};
const QLatin1String kDate{"date"};
const QLatin1String kDescription{"description"};
const QLatin1String kDrawing{"drawing"}; ///< a whole .pongo file

/// The whole file, also with what this program does not know in it.
std::expected<QCborMap, QString> readHistory(const QString& path) {
    if (!QFileInfo::exists(path)) {
        return QCborMap{{kFormatKey, kFormat}, {kVersions, QCborArray{}}};
    }
    QFile file{path};
    if (!file.open(QIODevice::ReadOnly)) {
        return std::unexpected{tl("The history of the drawing cannot be opened: %1").arg(file.errorString())};
    }
    const auto history = QCborValue::fromCbor(file.readAll()).toMap();
    const auto format = history[kFormatKey].toInteger();
    if (format > kFormat) {
        return std::unexpected{tl("The history of the drawing comes from a newer version of the program.")};
    }
    if (format < 1 || !history[kVersions].isArray()) {
        return std::unexpected{tl("The history of the drawing is damaged: %1").arg(QDir::toNativeSeparators(path))};
    }
    return history;
}

std::expected<void, QString> writeHistory(const QString& path, const QCborMap& history) {
    QSaveFile file{path};
    const auto contents = history.toCborValue().toCbor();
    if (!file.open(QIODevice::WriteOnly) || file.write(contents) != contents.size() || !file.commit()) {
        return std::unexpected{tl("The history of the drawing cannot be saved: %1").arg(file.errorString())};
    }
    return {};
}

} // namespace

DrawingHistory::DrawingHistory(QString drawing) : drawing_{std::move(drawing)} {
    const QFileInfo info{drawing_};
    // plan.pongo and plan.dxf may be two drawings.
    const bool native = info.suffix().compare(QStringLiteral("pongo"), Qt::CaseInsensitive) == 0;
    file_ = info.absoluteDir().filePath((native ? info.completeBaseName() : info.fileName()) + QStringLiteral(".pongohistory"));
}

std::expected<std::vector<DrawingVersion>, QString> DrawingHistory::versions() const {
    const auto history = readHistory(file_);
    if (!history) {
        return std::unexpected{history.error()};
    }
    std::vector<DrawingVersion> out;
    for (const auto& value : history->value(kVersions).toArray()) {
        const auto version = value.toMap();
        out.push_back({
            .commit = {},
            .date = QDateTime::fromSecsSinceEpoch(version[kDate].toInteger()),
            .author = {},
            .description = version[kDescription].toString(),
            .file = {},
            .saved = version[kId].toString(),
        });
    }
    std::ranges::reverse(out);
    return out;
}

std::expected<void, QString> DrawingHistory::add(const core::model::Document& document, const QString& description) const {
    auto history = readHistory(file_);
    if (!history) {
        return std::unexpected{history.error()};
    }
    const QTemporaryDir folder;
    QFile copy{folder.filePath(QStringLiteral("version.pongo"))};
    const auto saved = io::native::saveFile(document, toPath(copy.fileName()), toPath(QFileInfo{drawing_}.absolutePath()));
    if (!saved) {
        return std::unexpected{QString::fromStdString(saved.error().message)};
    }
    if (!copy.open(QIODevice::ReadOnly)) {
        return std::unexpected{tl("The history of the drawing cannot be saved: %1").arg(copy.errorString())};
    }
    auto versions = history->value(kVersions).toArray();
    versions.append(QCborMap{
        {kId, QUuid::createUuid().toString(QUuid::WithoutBraces)},
        {kDate, QDateTime::currentSecsSinceEpoch()},
        {kDescription, description},
        {kDrawing, copy.readAll()},
    });
    history->insert(kVersions, versions);
    return writeHistory(file_, *history);
}

std::expected<void, QString> DrawingHistory::remove(const DrawingVersion& version) const {
    auto history = readHistory(file_);
    if (!history) {
        return std::unexpected{history.error()};
    }
    QCborArray left;
    for (const auto& value : history->value(kVersions).toArray()) {
        if (value.toMap()[kId].toString() != version.saved) {
            left.append(value);
        }
    }
    if (left.isEmpty()) {
        QFile file{file_};
        if (file.exists() && !file.remove()) {
            return std::unexpected{tl("The history of the drawing cannot be saved: %1").arg(file.errorString())};
        }
        return {};
    }
    history->insert(kVersions, left);
    return writeHistory(file_, *history);
}

std::expected<LoadedDrawing, QString> DrawingHistory::load(const DrawingVersion& version) const {
    const auto history = readHistory(file_);
    if (!history) {
        return std::unexpected{history.error()};
    }
    const auto versions = history->value(kVersions).toArray();
    const auto found = std::ranges::find_if(versions, [&](const QCborValue& value) { return value.toMap()[kId].toString() == version.saved; });
    if (found == versions.end()) {
        return std::unexpected{tl("This version is no longer in the history of the drawing.")};
    }
    return loadCopy(QCborValue{*found}.toMap()[kDrawing].toByteArray(), QStringLiteral("pongo"), drawing_);
}

} // namespace pongocad::ui
