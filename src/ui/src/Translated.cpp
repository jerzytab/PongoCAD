#include "Translated.hpp"

#include <microcad/core/text/Language.hpp>
#include <microcad/tools/Message.hpp>

namespace microcad::ui {

QString tl(const char* english) {
    return QString::fromStdString(tools::Message::ofProgram(english).shown());
}

QString tl(const QString& english) {
    return tl(english.toUtf8().constData());
}

QString tl(std::string_view english) {
    return QString::fromStdString(tools::Message::ofProgram(english).shown());
}

QString shownCommand(const tools::CommandInfo& command) {
    const auto name = tools::shownName(command);
    return QString::fromUtf8(name.data(), static_cast<qsizetype>(name.size()));
}

QString shownCommand(const QString& name) {
    const auto* info = tools::findCommand(tools::standardCommands(), name.toStdString());
    return info != nullptr && core::text::language() == core::text::Language::English ? shownCommand(*info) : name;
}

QLocale programLocale() {
    return core::text::language() == core::text::Language::English ? QLocale{QLocale::English, QLocale::UnitedKingdom}
                                                                   : QLocale{QLocale::Polish};
}

} // namespace microcad::ui
