#pragma once

#include <QStringList>

class QTextStream;

namespace pongocad::ui {

/// Whether the program was started to do something and end, without a window.
[[nodiscard]] bool isForTerminal(const QStringList& arguments);

/// Converts and prints drawings as the arguments say, the first being the program. Gives the code to end with:
/// 0, 1 when some file went wrong, 2 when the arguments make no sense.
[[nodiscard]] int runInTerminal(const QStringList& arguments, QTextStream& out, QTextStream& errors);

} // namespace pongocad::ui
