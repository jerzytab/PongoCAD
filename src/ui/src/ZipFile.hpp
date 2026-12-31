#pragma once

#include <QByteArray>
#include <QString>

#include <expected>
#include <vector>

namespace pongocad::ui {

struct ZipEntry {
    QString name;
    QByteArray contents;
};

/// Writes a .zip that Windows and other systems open by themselves. At most
/// 4 GB, all of it in memory. Errors are messages for the user.
[[nodiscard]] std::expected<void, QString> writeZip(const QString& path, const std::vector<ZipEntry>& entries);

/// The first file whose name ends so, from a .zip that was read whole; empty when there is none, or it is longer than `most`.
[[nodiscard]] QByteArray unzipped(const QByteArray& zip, const QString& ending, qsizetype most);

} // namespace pongocad::ui
