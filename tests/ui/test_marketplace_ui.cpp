// The Marketplace window against a small server on this computer.

#include <microcad/core/model/Block.hpp>
#include <microcad/io/package/Marketplace.hpp>
#include <microcad/ui/LibraryPanel.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/MarketClient.hpp>
#include <microcad/ui/MarketplaceDialog.hpp>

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
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>

#include <map>

using namespace microcad;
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
        files[QStringLiteral("/m/packages/%1.mcpack").arg(QString::fromStdString(added.id))] = file;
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
            QJsonDocument{QJsonObject{{"format", "microcad-marketplace"}, {"version", 1}, {"packages", entries}}}.toJson();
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
    QLabel* status{nullptr};

    void open(const QUrl& url) {
        dialog = std::make_unique<ui::MarketplaceDialog>(
            url,
            [this](const std::string& id) {
                const auto found = library.find(id);
                return found != library.end() ? found->second : nullptr;
            },
            [this](package::Package added) -> std::expected<void, package::PackageError> {
                const auto id = added.id;
                library[id] = std::make_shared<const package::Package>(std::move(added));
                return {};
            }
        );
        list = dialog->findChild<QListWidget*>(QStringLiteral("marketPackages"));
        get = dialog->findChild<QPushButton*>(QStringLiteral("marketGet"));
        updateAll = dialog->findChild<QPushButton*>(QStringLiteral("marketUpdateAll"));
        status = dialog->findChild<QLabel*>(QStringLiteral("marketStatus"));
        REQUIRE(settled());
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
    CHECK(shop.status->text().contains(QStringLiteral("Paczki: 2")));
    CHECK_FALSE(shop.updateAll->isEnabled());

    shop.dialog->findChild<QLineEdit*>(QStringLiteral("marketSearch"))->setText(QStringLiteral("drzewo")); // a symbol
    CHECK(shop.list->item(0)->isHidden());
    CHECK(shop.dialog->findChild<QPlainTextEdit*>(QStringLiteral("marketDetails"))->toPlainText().contains(QStringLiteral("OTZL drzewo")));
    shop.get->click();
    REQUIRE(shop.settled());
    CHECK(shop.library.contains("drzewa"));
    CHECK_FALSE(shop.library.contains("woda"));
    CHECK_FALSE(shop.get->isEnabled());
    CHECK(shop.status->text().contains(QStringLiteral("jest w bibliotece")));
    CHECK(market.asked == QStringList{QStringLiteral("/m/index.json"), QStringLiteral("/m/packages/drzewa.mcpack")});
    CHECK(market.lastRequest.contains("User-Agent: MicroCAD\r\n"));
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
    shop.list->setCurrentRow(2);
    CHECK(shop.get->isEnabled());
    CHECK(shop.get->text().contains(QStringLiteral("Zastąp")));
}

TEST_CASE("Changed or missing files are not installed", "[ui][marketplace]") {
    Market market;
    market.offer(signs("zmieniona", "0.1.0"));
    market.offer(signs("za-duza", "0.1.0"));
    market.offer(signs("brak", "0.1.0"));
    market.files[QStringLiteral("/m/packages/zmieniona.mcpack")].replace("hydrant", "hydranr");
    market.files[QStringLiteral("/m/packages/za-duza.mcpack")] += QByteArray(100'000, ' ');
    market.files.remove(QStringLiteral("/m/packages/brak.mcpack"));
    Shop shop;
    shop.open(market.url());
    for (const auto& [row, reason] : {
             std::pair{0, QStringLiteral("nie zgadza się ze spisem")}, std::pair{1, QStringLiteral("większy")},
             std::pair{2, QStringLiteral("nie ma tego pliku")},
         }) {
        shop.list->setCurrentRow(row);
        shop.get->click();
        REQUIRE(shop.settled());
        INFO(shop.status->text().toStdString());
        CHECK(shop.status->text().contains(reason));
        CHECK(shop.get->isEnabled()); // to try again
    }
    CHECK(shop.library.empty());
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
    ui::MarketplaceDialog* const dialog = new ui::MarketplaceDialog{market.url(), [](const auto&) { return nullptr; }, [](auto) {
        return std::expected<void, package::PackageError>{};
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
            CHECK(eventually([&] { return get->isEnabled(); }));
            get->click();
            CHECK(eventually([&] { return !get->isEnabled() && get->text() == QStringLiteral("Już w bibliotece"); }));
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
