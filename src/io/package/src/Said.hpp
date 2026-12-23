#pragma once

#include <microcad/core/text/Language.hpp>

#include <QString>

namespace microcad::io::package {

/// A message in the language of the program.
[[nodiscard]] inline QString said(const char* polish) {
    const auto text = core::text::shown(polish);
    return QString::fromUtf8(text.data(), static_cast<qsizetype>(text.size()));
}

} // namespace microcad::io::package
