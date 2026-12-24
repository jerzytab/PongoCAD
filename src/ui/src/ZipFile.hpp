#pragma once

#include <QByteArray>
#include <QString>

#include <expected>
#include <vector>

namespace microcad::ui {

struct ZipEntry {
    QString name;
    QByteArray contents;
};

/// Writes a .zip that Windows and other systems open by themselves. At most
/// 4 GB, all of it in memory. Errors are messages for the user.
[[nodiscard]] std::expected<void, QString> writeZip(const QString& path, const std::vector<ZipEntry>& entries);

} // namespace microcad::ui
