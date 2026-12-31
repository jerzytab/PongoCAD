#pragma once

#include <pongocad/io/geo/FeatureSet.hpp>

#include <QDialog>
#include <QString>

#include <cstddef>
#include <expected>
#include <vector>

class QByteArray;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace pongocad::ui {

/// MAPPLOT: finds a plot in Poland by its number (ULDK). Asks the server when the user presses the button.
class PlotSearchDialog final : public QDialog {
    Q_OBJECT

public:
    /// The official one.
    [[nodiscard]] static QString service();

    explicit PlotSearchDialog(QWidget* parent = nullptr, const QString& service = PlotSearchDialog::service());

    /// The selected plots in PL-1992.
    [[nodiscard]] io::geo::FeatureSet chosen() const;
    /// Whether they are to be drawn, and not only shown.
    [[nodiscard]] bool isToBeDrawn() const noexcept { return draws_; }

private:
    void find();
    void showAnswer(const std::expected<QByteArray, QString>& body);
    void updateButtons();

    QString service_;
    QLineEdit* words_{nullptr};
    QPushButton* find_{nullptr};
    QLabel* about_{nullptr};
    QTreeWidget* plots_{nullptr};
    QPushButton* draw_{nullptr};
    QPushButton* show_{nullptr};
    io::geo::FeatureSet found_{};
    int asked_{0}; ///< tells answers to earlier questions
    bool draws_{false};
};

} // namespace pongocad::ui
