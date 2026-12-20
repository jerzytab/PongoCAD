#pragma once

// Helpers shared by the MainWindow*.cpp files. Internal to the ui module.

#include <opencad2d/core/model/Entity.hpp>

#include <QEnterEvent>
#include <QString>
#include <QToolButton>

#include <functional>

namespace opencad2d::ui {

/// Tool button that reports hover enter/leave (document tab previews).
class HoverDetectToolButton final : public QToolButton {
public:
    explicit HoverDetectToolButton(QWidget* parent = nullptr)
        : QToolButton{parent} {}

    std::function<void()> onHoverEnter{};
    std::function<void()> onHoverLeave{};

protected:
    void enterEvent(QEnterEvent* event) override {
        if (onHoverEnter) {
            onHoverEnter();
        }
        QToolButton::enterEvent(event);
    }

    void leaveEvent(QEvent* event) override {
        if (onHoverLeave) {
            onHoverLeave();
        }
        QToolButton::leaveEvent(event);
    }
};

/// Style sheet of the dark popup menus (status bar, tabs, start page).
[[nodiscard]] QString darkPopupMenuStyleSheet();

/// Colour combo item <-> entity colour (item 0 = ByLayer, 1 = ByBlock).
[[nodiscard]] core::model::ColorRgb colorForComboIndex(int idx);
[[nodiscard]] int colorComboIndexFor(const core::model::ColorRgb& color);

} // namespace opencad2d::ui
