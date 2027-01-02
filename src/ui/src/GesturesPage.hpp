#pragma once

#include <pongocad/ui/MouseGestures.hpp>
#include <pongocad/ui/SettingsPage.hpp>

#include <QWidget>

#include <array>
#include <vector>

class QComboBox;
class QPushButton;

namespace pongocad::ui {

/// What each side starts. The lists are searched by typing any part of a name.
class GesturesPage final : public QWidget {
    Q_OBJECT

public:
    explicit GesturesPage(QWidget* parent = nullptr);

    void setActions(std::vector<KeyActionRow> rows);
    void setValue(const MouseGestures& gestures);

signals:
    void edited(const pongocad::ui::MouseGestures& gestures);

private:
    void showChosen();
    void choose(int side, const QString& action);

    MouseGestures gestures_{};
    std::array<QComboBox*, MouseGestures::kCount> lists_{};
    QPushButton* restore_{nullptr};
};

} // namespace pongocad::ui
