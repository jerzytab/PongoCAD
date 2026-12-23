#pragma once

#include <QString>

#include <vector>

namespace microcad::ui {

/// One of the choices in the brackets of a prompt.
struct PromptOption {
    QString label; ///< as in AutoCAD: the letters to type are the capital ones
    QString key;   ///< what to type; empty is Enter
};

/// "LINE Specify the next point or [Close (C)/Undo (U)]:" taken apart.
struct CommandPrompt {
    struct Part {
        QString text;
        bool option{false}; ///< then `key` is what a click gives
        QString key{};
        qsizetype keyAt{-1}; ///< where the key is in the text; -1: nowhere
    };
    QString command{}; ///< "LINIA", or empty
    std::vector<Part> parts{};

    [[nodiscard]] static CommandPrompt parse(const QString& message);
    [[nodiscard]] QString text() const; ///< without the command
    [[nodiscard]] std::vector<PromptOption> options() const;
};

} // namespace microcad::ui
