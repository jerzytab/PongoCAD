#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/MapStore.hpp>

#include <QDockWidget>

#include <cstddef>
#include <functional>
#include <optional>
#include <string>
#include <vector>

class QAction;
class QLabel;
class QTreeWidget;
class QTreeWidgetItem;

namespace pongocad::ui {

/// One object of a map, as MAPIDENTIFY found it.
struct FoundFeature {
    std::string layer{};
    MapPtr map{};
    std::size_t index{0};
};

/// MAP: the files of maps under the drawing, and what is known about their objects.
class MapPanel final : public QDockWidget {
    Q_OBJECT

public:
    /// What the main window does.
    struct Actions {
        std::function<void(const char* command)> run;
        std::function<void(core::model::MapContents contents)> change;
        std::function<void(const std::vector<FoundFeature>& features)> take;
        std::function<void(const FoundFeature* feature)> mark; ///< null: none
    };

    explicit MapPanel(Actions actions, QWidget* parent = nullptr);

    /// The document must stay until the next call; null when none is open.
    void setDrawing(const core::model::Document* document);
    /// Something was read, or the drawing has changed.
    void refresh();
    void showFound(std::vector<FoundFeature> found);
    /// The place in MapContents::layers.
    [[nodiscard]] std::optional<std::size_t> chosenLayer() const;

private:
    [[nodiscard]] QAction* add(int icon, const QString& text, const char* name, std::function<void()> run);
    [[nodiscard]] QWidget* createLayers();
    [[nodiscard]] QWidget* createFound();
    void layerEdited(QTreeWidgetItem* row, int column);
    void changeChosen(const std::function<void(core::model::MapLayer&)>& edit);
    void removeChosen();
    void moveChosen(int by);
    void chooseColor();
    void chooseFade();
    void readAgain();
    void updateActions();
    void foundChosen();
    [[nodiscard]] std::optional<std::size_t> chosenFound() const;

    Actions actions_;
    const core::model::Document* document_{nullptr};
    std::vector<FoundFeature> found_{};
    core::model::MapContents shown_{}; ///< with which found_ was found
    std::string shownSystem_{};
    QLabel* system_{nullptr};
    QTreeWidget* layers_{nullptr};
    QLabel* foundTitle_{nullptr};
    QTreeWidget* values_{nullptr};
    std::vector<QAction*> layerActions_{}; ///< for the chosen layer
    QAction* fields_{nullptr};
    QAction* color_{nullptr};
    QAction* fade_{nullptr};
    QAction* again_{nullptr};
    QAction* up_{nullptr};
    QAction* down_{nullptr};
    QAction* takeFound_{nullptr};
};

} // namespace pongocad::ui
