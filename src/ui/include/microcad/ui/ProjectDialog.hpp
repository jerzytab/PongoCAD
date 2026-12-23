#pragma once

#include <microcad/ui/CanvasColors.hpp>

#include <QDialog>
#include <QList>
#include <QString>

#include <functional>
#include <optional>
#include <utility>

class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;

namespace microcad::ui {

class ColorCombo;

/// WŁAŚCIWOŚCIRYS: colours of the canvas, the description and facts about the file.
class ProjectDialog final : public QDialog {
    Q_OBJECT

public:
    using Facts = QList<std::pair<QString, QString>>;

    ProjectDialog(
        const core::model::ProjectSettings& project, const DefaultCanvasColors& defaults, const Facts& facts,
        QWidget* parent = nullptr
    );

    [[nodiscard]] core::model::ProjectSettings project() const;
    /// Nothing unless they are to be used by other drawings too.
    [[nodiscard]] std::optional<DefaultCanvasColors> newDefaults() const;

    /// Asks for a colour; replaced in tests.
    std::function<QColor(const QColor& now)> askColor;

private:
    void refresh();

    DefaultCanvasColors defaults_;
    ColorCombo* background_{nullptr};
    ColorCombo* grid_{nullptr};
    QLabel* sample_{nullptr};
    QCheckBox* remember_{nullptr};
    QLineEdit* title_{nullptr};
    QLineEdit* author_{nullptr};
    QPlainTextEdit* notes_{nullptr};
};

} // namespace microcad::ui
