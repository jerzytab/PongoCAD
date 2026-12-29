#pragma once

#include <pongocad/core/model/Entity.hpp>
#include <pongocad/io/package/Package.hpp>

#include <QDockWidget>
#include <QPixmap>

#include <functional>
#include <memory>
#include <span>
#include <vector>

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;

namespace pongocad::ui {

/// The symbols of the installed packages, to be clicked and placed. The panel
/// only shows them: packages come and go in the Marketplace window, and the main
/// window starts the insertion.
class LibraryPanel final : public QDockWidget {
    Q_OBJECT

public:
    using PackagePtr = std::shared_ptr<const io::package::Package>;
    /// A picture of a symbol of the package.
    using Preview = std::function<QPixmap(const core::model::Document& drawing, const core::model::Entity& symbol, const QSize& size)>;

    explicit LibraryPanel(QWidget* parent = nullptr);

    void showPackages(std::span<const PackagePtr> packages, const Preview& preview);
    /// Shows one package; an unknown id shows them all.
    void choosePackage(const std::string& id);

    [[nodiscard]] int mapScale() const;
    void setMapScale(int scale);
    /// Of a drawing unit in the terrain.
    [[nodiscard]] double unitMillimetres() const;
    void setUnitMillimetres(double length);

signals:
    void symbolChosen(const pongocad::ui::LibraryPanel::PackagePtr& package, qulonglong symbol);
    void placementChanged();

private:
    [[nodiscard]] PackagePtr chosenPackage() const; ///< null for all of them
    void choose(const QListWidgetItem* item);
    void refresh();

    std::vector<PackagePtr> packages_{};
    QLineEdit* search_{nullptr};
    QComboBox* package_{nullptr};
    QListWidget* symbols_{nullptr};
    QWidget* mapRow_{nullptr};
    QComboBox* mapScale_{nullptr};
    QComboBox* unit_{nullptr};
    QLabel* details_{nullptr};
};

} // namespace pongocad::ui
