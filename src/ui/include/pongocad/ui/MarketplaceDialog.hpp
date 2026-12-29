#pragma once

#include <pongocad/io/package/Marketplace.hpp>

#include <QDialog>
#include <QUrl>

#include <deque>
#include <expected>
#include <functional>
#include <memory>
#include <vector>

class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;

namespace pongocad::ui {

class MarketClient;

/// What the window does with the packages on this computer.
struct MarketLibrary {
    using PackagePtr = std::shared_ptr<const io::package::Package>;
    using Done = std::expected<void, io::package::PackageError>;

    std::function<std::vector<PackagePtr>()> packages;
    std::function<Done(io::package::Package package)> install; ///< replaces the one with that id
    std::function<Done(const std::string& id)> remove;
};

/// MARKETPLACE: all packages, those of the server and those installed, by
/// category. Here they are installed, updated and removed, also from files.
/// It asks the server only when opened or refreshed.
class MarketplaceDialog final : public QDialog {
    Q_OBJECT

public:
    enum class Category { All, Installed, Available, Outdated, File };

    MarketplaceDialog(const QUrl& address, MarketLibrary library, QString startFolder = {}, QWidget* parent = nullptr);

    void showCategory(Category category);
    /// Installs packages from files and shows the last one.
    void addFiles(const QStringList& paths);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    /// At least one of the two is there.
    struct Row {
        const io::package::MarketEntry* offered{nullptr}; ///< of index_
        MarketLibrary::PackagePtr own{};

        [[nodiscard]] const std::string& id() const { return offered != nullptr ? offered->id : own->id; }
        [[nodiscard]] const std::string& name() const { return offered != nullptr ? offered->name : own->name; }
        [[nodiscard]] io::package::MarketState state() const;
    };

    [[nodiscard]] QWidget* packagesPage();
    [[nodiscard]] QWidget* filePage();
    [[nodiscard]] Category category() const;
    [[nodiscard]] const Row* chosen() const;
    [[nodiscard]] std::vector<const io::package::MarketEntry*> outdated() const;
    void load();
    void fill(std::string chosen = {}); ///< the list anew; by default with the same package chosen
    void search();
    void refresh(); ///< the details and the buttons
    void download(std::vector<io::package::MarketEntry> packages);
    void downloadNext();
    void finish(const io::package::MarketEntry& entry, const std::expected<QByteArray, QString>& file);
    void removeChosen();

    MarketLibrary library_;
    QString folder_;
    MarketClient* client_{nullptr};
    io::package::MarketIndex index_{};
    std::vector<Row> rows_{};
    std::deque<io::package::MarketEntry> waiting_{};
    QStringList results_{};   ///< of the downloads since the last click
    bool busy_{false};
    QListWidget* categories_{nullptr};
    QStackedWidget* pages_{nullptr};
    QLineEdit* search_{nullptr};
    QListWidget* list_{nullptr};
    QLabel* title_{nullptr};
    QPlainTextEdit* details_{nullptr};
    QLabel* status_{nullptr};
    QPushButton* get_{nullptr};
    QPushButton* remove_{nullptr};
    QPushButton* updateAll_{nullptr};
    QPushButton* reload_{nullptr};
};

} // namespace pongocad::ui
