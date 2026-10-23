#pragma once

#include <QDockWidget>
#include <QSize>
#include <QString>

class QLineEdit;
class QPlainTextEdit;

namespace opencad2d::ui {

class CommandLineDock final : public QDockWidget {
    Q_OBJECT

public:
    explicit CommandLineDock(QWidget* parent = nullptr);
    ~CommandLineDock() override = default;

    void appendHistory(const QString& line);
    void triggerCommand(const QString& commandName);
    void focusInput();

signals:
    void commandSubmitted(const QString& commandText);

private slots:
    void onReturnPressed();

private:
    QPlainTextEdit* historyEdit_{nullptr};
    QLineEdit* inputEdit_{nullptr};
};

} // namespace opencad2d::ui
