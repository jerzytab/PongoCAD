#pragma once

#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/CoordinateSystem.hpp>

#include <QDialog>
#include <QString>

#include <optional>
#include <string>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace pongocad::ui {

/// The coordinate systems of maps, with a search field.
class CoordinateSystemDialog final : public QDialog {
    Q_OBJECT

public:
    enum class Purpose {
        Tell,   ///< on what map the drawing lies
        Convert, ///< to what map to move it
        File     ///< in what system a file of a map is
    };

    /// `middle`: of the objects in the model, to tell whether they lie where the system is used; none when it is empty.
    CoordinateSystemDialog(
        Purpose purpose, const core::model::CoordinateSystem& current, int unit,
        std::optional<core::geometry::Vec2> middle, QWidget* parent = nullptr
    );

    /// Chooses the one with this code, when it is on the list.
    void choose(const std::string& code);
    /// Without a code when the drawing is to lie on no map.
    [[nodiscard]] core::model::CoordinateSystem system() const;
    /// Index into insertUnits().
    [[nodiscard]] int unit() const;

private:
    void fill();
    void search(const QString& text);
    void refresh();
    [[nodiscard]] QString warning() const;

    Purpose purpose_;
    core::model::CoordinateSystem current_;
    std::optional<core::geometry::Vec2> middle_;
    QLineEdit* search_{nullptr};
    QTreeWidget* list_{nullptr};
    QComboBox* unit_{nullptr};
    QLabel* note_{nullptr};
    QPushButton* ok_{nullptr};
};

/// "PL-2000, zone 7 (21°E)", as Polish surveyors say; for others the name of the list.
[[nodiscard]] QString coordinateSystemName(const core::model::CoordinateSystem& system);

} // namespace pongocad::ui
