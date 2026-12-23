#pragma once

#include <microcad/core/geometry/Rgb.hpp>

#include <QColor>
#include <QComboBox>

#include <functional>
#include <optional>

namespace microcad::ui {

/// A list of colours: a default one, those added and any other.
class ColorCombo final : public QComboBox {
public:
    ColorCombo(const QString& objectName, const QString& defaultName, QWidget* parent = nullptr);

    void addColor(const QString& name, const QColor& color);
    void addBackgrounds();
    /// Does not call changed().
    void choose(const std::optional<core::geometry::Rgb>& color);
    [[nodiscard]] std::optional<core::geometry::Rgb> color() const; ///< none: the default

    std::function<QColor(const QColor& now)> ask; ///< for any other colour; an invalid one: given up
    std::function<QColor()> suggested;            ///< to begin with, when the default is chosen
    std::function<void()> changed;

private:
    void onIndex(int index);

    int last_{0};
};

} // namespace microcad::ui
