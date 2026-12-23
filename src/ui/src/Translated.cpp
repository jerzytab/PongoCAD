#include "Translated.hpp"

#include <microcad/tools/Message.hpp>

namespace microcad::ui {

QString tl(const char* polish) {
    return QString::fromStdString(tools::Message::ofProgram(polish).shown());
}

QString tl(const QString& polish) {
    return tl(polish.toUtf8().constData());
}

QString shownCommand(const tools::CommandInfo& command) {
    const auto name = tools::shownName(command);
    return QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size()));
}

} // namespace microcad::ui
