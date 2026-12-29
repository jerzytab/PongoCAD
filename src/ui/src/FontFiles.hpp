#pragma once

#include <QByteArray>
#include <QString>

namespace pongocad::ui {

struct FontFile {
    bool installed{false};
    QByteArray contents{}; ///< empty when it cannot be read or its maker forbids to pass it on
    QString suffix{};      ///< "ttf", "otf" or "ttc"
};

/// Of the font that Windows shows for the family. Elsewhere only `installed` is known.
[[nodiscard]] FontFile fontFile(const QString& family, bool bold, bool italic);

} // namespace pongocad::ui
