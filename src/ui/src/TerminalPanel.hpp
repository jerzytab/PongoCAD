#pragma once

#include <QWidget>

#include <functional>
#include <memory>

namespace pongocad::ui {

class TerminalProcess;
class TerminalView;

/// The terminal under the scripts. The shell is started when the panel is first seen.
class TerminalPanel final : public QWidget {
    Q_OBJECT

public:
    struct Actions {
        std::function<QString()> folder; ///< where a shell begins
        std::function<void()> close;
    };
    explicit TerminalPanel(Actions actions, QWidget* parent = nullptr);
    ~TerminalPanel() override;
    [[nodiscard]] TerminalView& view() const noexcept { return *view_; }

protected:
    void showEvent(QShowEvent* event) override;

private:
    void start();

    Actions actions_;
    TerminalView* view_{nullptr};
    std::unique_ptr<TerminalProcess> process_{};
};

} // namespace pongocad::ui
