#pragma once

#include <microcad/ui/CommandPrompt.hpp>

#include <QDockWidget>
#include <QSize>
#include <QString>

class QLabel;
class QLineEdit;
class QPlainTextEdit;

namespace microcad::ui {

/// The command line as in AutoCAD: what was said above, below the running
/// command with what it asks for now. The choices in brackets can be clicked.
class CommandLineDock final : public QDockWidget {
    Q_OBJECT

public:
    explicit CommandLineDock(QWidget* parent = nullptr);
    ~CommandLineDock() override = default;

    /// A question ("...:") goes to the input row, anything else to the history;
    /// "Polecenie:" means that nothing is asked any more.
    void showMessage(const QString& message);
    /// The command whose questions come next.
    void setCommand(const QString& name) { command_ = name; }
    /// What was typed for the question; goes to the history with it.
    void setAnswer(const QString& answer) { answer_ = answer; }
    /// The question is answered, though the command goes on: it moves to the
    /// history, so that what is said next comes below it.
    void endQuestion();
    void clearPrompt();
    /// Letters typed over the drawing.
    void setTyped(const QString& text);

    void appendHistory(const QString& line);
    void triggerCommand(const QString& commandName);

    [[nodiscard]] QLineEdit* input() const noexcept { return inputEdit_; }
    [[nodiscard]] const CommandPrompt& prompt() const noexcept { return prompt_; }
    [[nodiscard]] QString history() const;

signals:
    void commandSubmitted(const QString& commandText);
    /// A clicked choice; an empty key is Enter.
    void optionChosen(const QString& key);
    /// The input row was clicked: it takes the letters itself now.
    void inputEntered();

private:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void submit();
    void moveToHistory();
    void showPrompt();

    QPlainTextEdit* historyEdit_{nullptr};
    QLabel* promptLabel_{nullptr};
    QLineEdit* inputEdit_{nullptr};
    CommandPrompt prompt_{};
    QString command_{};
    QString answer_{};
    bool inHistory_{false}; ///< the question already is
};

} // namespace microcad::ui
