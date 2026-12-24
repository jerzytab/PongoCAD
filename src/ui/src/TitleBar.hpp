#pragma once

#include <QWidget>

#include <optional>

class QAbstractButton;
class QMainWindow;

namespace microcad::ui {

/// The upper edge of the main window, as in AutoCAD: quick tools, the title in
/// the middle, the search and the buttons of the window.
class TitleBar final : public QWidget {
    Q_OBJECT

public:
    /// Takes the quick tools and the search.
    TitleBar(QMainWindow& window, QWidget* tools, QWidget* search);

    /// What is written in the middle.
    [[nodiscard]] QString title() const;
    /// Whether dragging at a point of the bar moves the window.
    [[nodiscard]] bool isCaption(const QPoint& point) const;
    /// To be called from nativeEvent() of the window.
    [[nodiscard]] std::optional<qintptr> frameAnswer(void* message) const;

protected:
    void paintEvent(QPaintEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void addWindowButtons();

    QMainWindow& window_;
    QWidget* tools_;
    QWidget* search_;
    QAbstractButton* maximize_{nullptr};
};

} // namespace microcad::ui
