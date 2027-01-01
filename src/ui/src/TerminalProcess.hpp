#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>

#include <expected>
#include <memory>

namespace pongocad::ui {

/// The shell of the system, which believes that it is in a terminal: a pseudoconsole of Windows, or a pseudoterminal.
/// It ends with this object, and what was started in it too.
class TerminalProcess final : public QObject {
    Q_OBJECT

public:
    explicit TerminalProcess(QObject* parent = nullptr);
    ~TerminalProcess() override;

    /// Once. Errors are messages for the user.
    [[nodiscard]] std::expected<void, QString> start(const QString& folder, int columns, int rows);
    void write(const QByteArray& bytes);
    void resize(int columns, int rows);

signals:
    void came(const QByteArray& bytes);
    void ended();

private:
    struct System;
    std::unique_ptr<System> system_;
};

} // namespace pongocad::ui
