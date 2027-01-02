#pragma once

#include <QFrame>
#include <QRect>

#include <string_view>
#include <vector>

class QHBoxLayout;

namespace pongocad::ui {

/// A few commands for the selected objects, as buttons above them on the canvas.
class SuggestionBar final : public QFrame {
    Q_OBJECT

public:
    explicit SuggestionBar(QWidget* canvas);

    /// By their English names.
    void setCommands(const std::vector<std::string_view>& commands);
    /// Above the area of the objects, in pixels of the canvas; below it when there is no room.
    void showBy(const QRect& objects);

signals:
    void chosen(const QString& command);
    /// The user does not want the bar any more.
    void unwanted();

protected:
    bool event(QEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

private:
    std::vector<std::string_view> commands_{};
    QHBoxLayout* row_{nullptr};
};

} // namespace pongocad::ui
