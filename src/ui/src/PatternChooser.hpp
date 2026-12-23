#pragma once

#include <QDialog>
#include <QIcon>
#include <QString>

#include <cstddef>
#include <vector>

class QComboBox;
class QLineEdit;
class QPushButton;
class QTreeWidget;

namespace microcad::ui {

/// Asks which linetypes or hatch patterns of a file to load.
class PatternChooser final : public QDialog {
    Q_OBJECT

public:
    struct Item {
        QIcon icon{};
        QString name{};
        QString description{};
        QString note{}; ///< what to know before, e.g. that it replaces another one
    };

    PatternChooser(const QString& title, const std::vector<Item>& items, const QSize& iconSize, bool inches, QWidget* parent = nullptr);

    /// Indices of the chosen items, in their order.
    [[nodiscard]] std::vector<std::size_t> chosen() const;
    [[nodiscard]] bool inInches() const;
    void chooseAll();

private:
    void filter(const QString& text);
    void refreshButton();

    QTreeWidget* list_{nullptr};
    QComboBox* units_{nullptr};
    QPushButton* load_{nullptr};
};

} // namespace microcad::ui
