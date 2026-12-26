#pragma once

#include <QString>

#include <optional>

namespace pongocad::automation {

/// Scripts need `-P`, which leaves their folder off the import path.
inline constexpr int kOldestPythonMinor = 11;

/// The interpreter from the settings ("automation/python"), or the newest
/// Python 3.11+ installed. nullopt without one.
[[nodiscard]] std::optional<QString> findPython();

} // namespace pongocad::automation
