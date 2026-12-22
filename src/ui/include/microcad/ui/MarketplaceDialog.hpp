#pragma once

#include <microcad/io/package/Marketplace.hpp>

#include <QDialog>
#include <QUrl>

#include <deque>
#include <expected>
#include <functional>
#include <memory>

class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;

namespace microcad::ui {

class MarketClient;

/// MARKETPLACE: packages to be downloaded, and later versions of those
/// installed. It asks the server only when opened or refreshed.
class MarketplaceDialog final : public QDialog {
    Q_OBJECT

public:
    using Installed = std::function<std::shared_ptr<const io::package::Package>(const std::string& id)>;
    using Install = std::function<std::expected<void, io::package::PackageError>(io::package::Package package)>;

    MarketplaceDialog(const QUrl& address, Installed installed, Install install, QWidget* parent = nullptr);

private:
    [[nodiscard]] const io::package::MarketEntry* chosen() const;
    [[nodiscard]] io::package::MarketState stateOf(const io::package::MarketEntry& entry) const;
    [[nodiscard]] std::vector<const io::package::MarketEntry*> outdated() const;
    void load();
    void fill();   ///< the list anew
    void search();
    void refresh(); ///< the details and the buttons
    void download(std::vector<io::package::MarketEntry> packages);
    void downloadNext();
    void finish(const io::package::MarketEntry& entry, const std::expected<QByteArray, QString>& file);

    Installed installed_;
    Install install_;
    MarketClient* client_{nullptr};
    io::package::MarketIndex index_{};
    std::deque<io::package::MarketEntry> waiting_{};
    QStringList results_{};   ///< of the downloads since the last click
    bool busy_{false};
    QLineEdit* search_{nullptr};
    QListWidget* list_{nullptr};
    QPlainTextEdit* details_{nullptr};
    QLabel* status_{nullptr};
    QPushButton* get_{nullptr};
    QPushButton* updateAll_{nullptr};
    QPushButton* reload_{nullptr};
};

} // namespace microcad::ui
