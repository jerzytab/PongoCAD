// The Marketplace window against a small server on this computer.

#include <pongocad/core/model/Block.hpp>
#include <pongocad/io/package/Marketplace.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/LibraryPanel.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/MarketClient.hpp>
#include <pongocad/ui/MarketplaceDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCryptographicHash>
#include <QDeadlineTimer>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTimer>

#include <map>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;
namespace package = io::package;

namespace {

/// Keeps going until it is so, at most five seconds.
template <typename Condition>
bool eventually(Condition condition) {
    const QDeadlineTimer deadline{5000};
    while (!condition() && !deadline.hasExpired()) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return condition();
}

package::Package signs(const char* id, const char* version, const char* symbol = "SUWH hydrant") {
    package::Package out;
    out.id = id;
    out.name = std::string{"Paczka "} + id;
    out.version = version;
    out.author = "Ktoś";
    model::Entity circle;
    circle.geometry = geo::Circle{{}, 1.0};
    circle.layerId = model::LayerId{1};
    out.drawing.addEntity(model::Insert{model::makeBlock(symbol, {}, {circle}), {}, 1.0, 1.0, {}});
    return out;
}

struct Market {
    QTcpServer server;
    QMap<QString, QByteArray> files;
    QStringList asked;
    QByteArray lastRequest;
    QJsonArray entries;

    Market() {
        REQUIRE(server.listen(QHostAddress::LocalHost));
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            auto* socket = server.nextPendingConnection();
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                lastRequest = socket->readAll();
                const QString path = QString::fromLatin1(lastRequest.split(' ').value(1));
                asked.append(path);
                const bool found = files.contains(path);
                const QByteArray body = files.value(path);
                socket->write(
                    (found ? QByteArray{"HTTP/1.1 200 OK"} : QByteArray{"HTTP/1.1 404 Not Found"}) + "\r\nContent-Length: "
                    + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body
                );
                socket->disconnectFromHost();
            });
            QObject::connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        });
        publish();
    }
    void offer(const package::Package& added) {
        const auto file = QByteArray::fromStdString(package::serialize(added));
        files[QStringLiteral("/m/packages/%1.pongopack").arg(QString::fromStdString(added.id))] = file;
        QJsonArray symbols;
        for (const auto* symbol : package::symbolsOf(added)) {
            symbols.append(QString::fromStdString(std::get<model::Insert>(symbol->geometry).blockName()));
        }
        entries.append(QJsonObject{
            {"id", QString::fromStdString(added.id)}, {"name", QString::fromStdString(added.name)},
            {"version", QString::fromStdString(added.version)}, {"author", QString::fromStdString(added.author)},
            {"symbols", symbols}, {"size", file.size()},
            {"sha256", QString::fromLatin1(QCryptographicHash::hash(file, QCryptographicHash::Sha256).toHex())},
        });
        publish();
    }
    void publish() {
        files[QStringLiteral("/m/index.json")] =
            QJsonDocument{QJsonObject{{"format", "pongocad-marketplace"}, {"version", 1}, {"packages", entries}}}.toJson();
    }
    [[nodiscard]] QUrl url() const { return QUrl{QStringLiteral("http://127.0.0.1:%1/m").arg(server.serverPort())}; }
};

/// The window with a library of its own.
struct Shop {
    std::map<std::string, std::shared_ptr<const package::Package>> library;
    std::unique_ptr<ui::MarketplaceDialog> dialog;
    QListWidget* list{nullptr};
    QPushButton* get{nullptr};
    QPushButton* updateAll{nullptr};
    QPushButton* remove{nullptr};
    QLabel* status{nullptr};

    void open(const QUrl& url) {
        dialog = std::make_unique<ui::MarketplaceDialog>(
            url,
            ui::MarketLibrary{
                .packages = [this] {
                    std::vector<ui::MarketLibrary::PackagePtr> out;
                    for (const auto& [id, package] : library) {
                        out.push_back(package);
                    }
                    return out;
                },
                .install = [this](package::Package added) -> ui::MarketLibrary::Done {
                    const auto id = added.id;
                    library[id] = std::make_shared<const package::Package>(std::move(added));
                    return {};
                },
                .remove = [this](const std::string& id) -> ui::MarketLibrary::Done {
                    library.erase(id);
                    return {};
                },
            }
        );
        list = dialog->findChild<QListWidget*>(QStringLiteral("marketPackages"));
        get = dialog->findChild<QPushButton*>(QStringLiteral("marketGet"));
        updateAll = dialog->findChild<QPushButton*>(QStringLiteral("marketUpdateAll"));
        remove = dialog->findChild<QPushButton*>(QStringLiteral("marketRemove"));
        status = dialog->findChild<QLabel*>(QStringLiteral("marketStatus"));
        REQUIRE(settled());
    }
    [[nodiscard]] QStringList shown() const {
        QStringList out;
        for (int i = 0; i < list->count(); ++i) {
            if (!list->item(i)->isHidden()) {
                out.append(list->item(i)->text());
            }
        }
        return out;
    }
    void choose(const char* id) {
        const auto found = list->findItems(QStringLiteral("Paczka %1").arg(QString::fromLatin1(id)), Qt::MatchExactly);
        REQUIRE(found.size() == 1);
        list->setCurrentItem(found.front());
    }
    [[nodiscard]] QString details() const {
        return dialog->findChild<QPlainTextEdit*>(QStringLiteral("marketDetails"))->toPlainText();
    }
    [[nodiscard]] bool settled() const {
        return eventually([this] { return dialog->findChild<QPushButton*>(QStringLiteral("marketReload"))->isEnabled(); });
    }
};

} // namespace

TEST_CASE("Marketplace lists packages and downloads the chosen one", "[ui][marketplace]") {
    Market market;
    market.offer(signs("woda", "0.1.0"));
    market.offer(signs("drzewa", "0.1.0", "OTZL drzewo"));
    Shop shop;
    shop.open(market.url());
    REQUIRE(shop.list->count() == 2);
    CHECK(shop.status->text().contains(QStringLiteral("Marketplace: 2")));
    CHECK_FALSE(shop.get->isEnabled()); // nothing is chosen yet
    CHECK(shop.details().contains(QStringLiteral("Zaznacz paczkę")));
    CHECK_FALSE(shop.updateAll->isEnabled());

    shop.dialog->findChild<QLineEdit*>(QStringLiteral("marketSearch"))->setText(QStringLiteral("drzewo")); // a symbol
    CHECK(shop.shown() == QStringList{QStringLiteral("Paczka drzewa")});
    CHECK(shop.details().contains(QStringLiteral("OTZL drzewo")));
    shop.get->click();
    REQUIRE(shop.settled());
    CHECK(shop.library.contains("drzewa"));
    CHECK_FALSE(shop.library.contains("woda"));
    CHECK_FALSE(shop.get->isEnabled());
    CHECK(shop.status->text().contains(QStringLiteral("Zainstalowano")));
    CHECK(market.asked == QStringList{QStringLiteral("/m/index.json"), QStringLiteral("/m/packages/drzewa.pongopack")});
    CHECK(market.lastRequest.toLower().contains("user-agent: pongocad\r\n")); // Qt before 6.9 writes the name in small letters
    CHECK_FALSE(market.lastRequest.toLower().contains("cookie"));
}

TEST_CASE("Marketplace updates all outdated packages, not those of others", "[ui][marketplace]") {
    Market market;
    Shop shop;
    for (const char* id : {"a", "b", "c"}) {
        market.offer(signs(id, "0.10"));
        shop.library[id] = std::make_shared<const package::Package>(signs(id, "0.9"));
    }
    auto other = signs("c", "0.1");
    other.author = "Kto inny";
    shop.library["c"] = std::make_shared<const package::Package>(other);
    shop.open(market.url());
    REQUIRE(shop.updateAll->isEnabled());
    shop.updateAll->click();
    REQUIRE(shop.settled());
    CHECK(shop.library["a"]->version == "0.10");
    CHECK(shop.library["b"]->version == "0.10");
    CHECK(shop.library["c"]->version == "0.1");
    CHECK_FALSE(shop.updateAll->isEnabled());
    shop.choose("c");
    CHECK(shop.get->isEnabled());
    CHECK(shop.get->text().contains(QStringLiteral("Zastąp")));
}

TEST_CASE("Changed or missing files are not installed", "[ui][marketplace]") {
    Market market;
    market.offer(signs("zmieniona", "0.1.0"));
    market.offer(signs("za-duza", "0.1.0"));
    market.offer(signs("brak", "0.1.0"));
    market.files[QStringLiteral("/m/packages/zmieniona.pongopack")].replace("hydrant", "hydranr");
    market.files[QStringLiteral("/m/packages/za-duza.pongopack")] += QByteArray(100'000, ' ');
    market.files.remove(QStringLiteral("/m/packages/brak.pongopack"));
    Shop shop;
    shop.open(market.url());
    for (const auto& [id, reason] : {
             std::pair{"zmieniona", QStringLiteral("nie zgadza się ze spisem")}, std::pair{"za-duza", QStringLiteral("większy")},
             std::pair{"brak", QStringLiteral("nie ma tego pliku")},
         }) {
        shop.choose(id);
        shop.get->click();
        REQUIRE(shop.settled());
        INFO(shop.status->text().toStdString());
        CHECK(shop.status->text().contains(reason));
        CHECK(shop.get->isEnabled()); // to try again
    }
    CHECK(shop.library.empty());
}

TEST_CASE("Categories show installed, available and outdated packages", "[ui][marketplace]") {
    using Category = ui::MarketplaceDialog::Category;
    Market market;
    market.offer(signs("nowa", "0.1.0"));
    market.offer(signs("stara", "0.2.0"));
    Shop shop;
    shop.library["stara"] = std::make_shared<const package::Package>(signs("stara", "0.1.0"));
    shop.library["wlasna"] = std::make_shared<const package::Package>(signs("wlasna", "1.0", "Moja studnia")); // not on the server
    shop.open(market.url());
    const auto names = [](std::initializer_list<const char*> ids) {
        QStringList out;
        for (const char* id : ids) {
            out.append(QStringLiteral("Paczka %1").arg(QString::fromLatin1(id)));
        }
        return out;
    };
    CHECK(shop.shown() == names({"nowa", "stara", "wlasna"}));
    CHECK(shop.dialog->windowTitle() == QStringLiteral("Marketplace | Wszystkie (3)"));
    const auto* categories = shop.dialog->findChild<QListWidget*>(QStringLiteral("marketCategories"));
    CHECK(categories->item(3)->text().contains(QStringLiteral("(1)")));
    shop.dialog->showCategory(Category::Available);
    CHECK(shop.shown() == names({"nowa"}));
    shop.dialog->showCategory(Category::Outdated);
    CHECK(shop.shown() == names({"stara"}));
    shop.dialog->showCategory(Category::Installed);
    CHECK(shop.shown() == names({"stara", "wlasna"}));
    shop.choose("wlasna");
    CHECK_FALSE(shop.get->isEnabled());
    CHECK(shop.details().contains(QStringLiteral("Moja studnia")));

    // Removing asks first.
    for (const bool agree : {false, true}) {
        QTimer::singleShot(0, shop.dialog.get(), [agree] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            REQUIRE(box != nullptr);
            for (auto* button : box->buttons()) {
                if ((box->buttonRole(button) == QMessageBox::DestructiveRole) == agree) {
                    button->click();
                    return;
                }
            }
        });
        shop.remove->click();
        CHECK(shop.library.contains("wlasna") != agree);
    }
    CHECK(shop.shown() == names({"stara"}));
    CHECK_FALSE(shop.remove->isEnabled());

    // Without the server the installed ones are still there.
    market.files.clear();
    shop.open(market.url());
    CHECK(shop.shown() == names({"stara"}));
    shop.choose("stara");
    CHECK(shop.remove->isEnabled());
}

TEST_CASE("Own package is added from a file", "[ui][marketplace]") {
    Market market;
    Shop shop;
    shop.open(market.url());
    const QTemporaryDir folder;
    const QString good = folder.filePath(QStringLiteral("moja.pongopack"));
    const QString bad = folder.filePath(QStringLiteral("zla.pongopack"));
    REQUIRE(package::saveFile(signs("moja", "0.1.0"), ui::toPath(good)));
    REQUIRE(QFile{bad}.open(QIODevice::WriteOnly));
    shop.dialog->showCategory(ui::MarketplaceDialog::Category::File);
    CHECK(shop.dialog->findChild<QPushButton*>(QStringLiteral("marketAddFile"))->isEnabled());
    shop.dialog->addFiles({good, bad});
    CHECK(shop.library.contains("moja"));
    CHECK(shop.library.size() == 1);
    CHECK(shop.status->text().contains(QStringLiteral("zla.pongopack")));
    CHECK(shop.shown() == QStringList{QStringLiteral("Paczka moja")});
    CHECK(shop.remove->isEnabled()); // it is chosen
}

TEST_CASE("Marketplace says what is wrong when there is no index", "[ui][marketplace]") {
    Market market;
    Shop shop;
    shop.open(market.url());
    CHECK(shop.status->text().contains(QStringLiteral("nie ma jeszcze żadnej paczki")));
    market.files.clear();
    shop.open(market.url());
    CHECK(shop.status->text().contains(QStringLiteral("nie ma tego pliku")));
    shop.open(QUrl{QStringLiteral("http://example.com/")}); // refused without asking anyone
    CHECK(shop.status->text().contains(QStringLiteral("https://")));
    CHECK_FALSE(shop.get->isEnabled());
}

TEST_CASE("Only encrypted addresses are allowed, or this computer", "[ui][marketplace]") {
    CHECK(ui::MarketClient::isAllowed(QUrl{"https://example.com/index.json"}));
    CHECK(ui::MarketClient::isAllowed(QUrl{"http://127.0.0.1:8000/index.json"}));
    CHECK_FALSE(ui::MarketClient::isAllowed(QUrl{"http://example.com/index.json"}));
    CHECK_FALSE(ui::MarketClient::isAllowed(QUrl{"http://127.0.0.1.example.com/"}));
    CHECK_FALSE(ui::MarketClient::isAllowed(QUrl{"file:///C:/index.json"}));
    CHECK(ui::MarketClient::isAllowed(ui::MarketClient::address()));
}

TEST_CASE("Window can be closed while something is downloaded", "[ui][marketplace]") {
    Market market;
    ui::MarketplaceDialog* const dialog = new ui::MarketplaceDialog{market.url(), ui::MarketLibrary{
        .packages = [] { return std::vector<ui::MarketLibrary::PackagePtr>{}; }, .install = {}, .remove = {}
    }};
    delete dialog;
    const QDeadlineTimer deadline{200};
    CHECK(eventually([&] { return deadline.hasExpired(); })); // the answer comes to nobody
}

TEST_CASE("MARKETPLACE puts the package into the library panel", "[ui][marketplace]") {
    Market market;
    market.offer(signs("woda", "0.1.0"));
    QSettings{}.setValue(QStringLiteral("library/marketplace"), market.url().toString());
    {
        ui::MainWindow window;
        QTimer::singleShot(0, &window, [] {
            auto* dialog = qobject_cast<ui::MarketplaceDialog*>(QApplication::activeModalWidget());
            REQUIRE(dialog != nullptr);
            auto* get = dialog->findChild<QPushButton*>(QStringLiteral("marketGet"));
            auto* list = dialog->findChild<QListWidget*>(QStringLiteral("marketPackages"));
            CHECK(eventually([&] { return list->count() == 1; }));
            list->setCurrentRow(0);
            CHECK(eventually([&] { return get->isEnabled(); }));
            get->click();
            CHECK(eventually([&] { return !get->isEnabled() && get->text() == QStringLiteral("Zainstalowana"); }));
            // On the start page there is a message about where to look.
            QTimer::singleShot(0, dialog, [dialog] {
                QTimer::singleShot(50, qApp, [] {
                    if (auto* box = QApplication::activeModalWidget()) {
                        box->close();
                    }
                });
                dialog->reject();
            });
        });
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QStringLiteral("MKT")));
        const auto* symbols = window.findChild<ui::LibraryPanel*>()->findChild<QListWidget*>(QStringLiteral("librarySymbols"));
        CHECK(symbols->count() == 1);
    }
    QDir{QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/packages")}.removeRecursively();
    QSettings{}.remove(QStringLiteral("library"));
}
