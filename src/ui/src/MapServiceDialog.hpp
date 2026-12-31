#pragma once

#include <pongocad/core/model/MapContents.hpp>
#include <pongocad/ui/MapServiceStore.hpp>

#include <QDialog>

#include <map>
#include <string>
#include <vector>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace pongocad::ui {

/// MAPSERVICE: maps from the internet to be put under the drawing. Connects when the user presses the button.
class MapServiceDialog final : public QDialog {
    Q_OBJECT

public:
    /// A layer with what is known of it only now.
    struct Chosen {
        core::model::MapLayer layer{};
        bool opaque{false};
    };

    explicit MapServiceDialog(QWidget* parent = nullptr);

    [[nodiscard]] std::vector<Chosen> chosen() const;
    /// On a plane, for a drawing that has none; empty when the service has no such one.
    [[nodiscard]] std::string proposedSystem() const;

private:
    [[nodiscard]] QString address() const;
    void connectToService();
    void showService(const MapServiceStore::ServicePtr& service);
    void showStyles();
    void filter(const QString& text);
    void updateButtons();

    QComboBox* address_{nullptr};
    QPushButton* connect_{nullptr};
    QLabel* about_{nullptr};
    QLineEdit* search_{nullptr};
    QTreeWidget* layers_{nullptr};
    QLabel* styleLabel_{nullptr};
    QComboBox* style_{nullptr};
    QPushButton* ok_{nullptr};
    MapServiceStore::ServicePtr service_{};
    QString connected_{};
    int asked_{0}; ///< tells answers to earlier addresses
    std::map<std::size_t, std::string> styles_{}; ///< other than the proposed ones
};

} // namespace pongocad::ui
