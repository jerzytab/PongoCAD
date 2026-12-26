// Hyperlinks, layouts from other drawings and the Insert menu.

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/HyperlinkDialog.hpp>
#include <pongocad/ui/HyperlinkTarget.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDesktopServices>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTimer>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace ui = pongocad::ui;

namespace {

/// Gets the addresses in place of the browser.
class Browser final : public QObject {
    Q_OBJECT
public:
    Browser() {
        for (const auto* scheme : {"https", "file"}) {
            QDesktopServices::setUrlHandler(QLatin1String{scheme}, this, "open");
        }
    }
    ~Browser() override {
        for (const auto* scheme : {"https", "file"}) {
            QDesktopServices::unsetUrlHandler(QLatin1String{scheme});
        }
    }
    Q_SLOT void open(const QUrl& url) { opened << url; }
    QList<QUrl> opened;
};

struct Desk {
    QTemporaryDir folder;
    ui::MainWindow window;
    ui::CanvasWidget* canvas{nullptr};

    [[nodiscard]] QString path(const char* name) const { return folder.filePath(QLatin1String{name}); }
    void save(const model::Document& document, const char* name) const {
        REQUIRE(pongocad::io::native::saveFile(document, ui::toPath(path(name))));
    }

    Desk() {
        model::Document document;
        document.addEntity(geo::LineSegment{{0, 0}, {1000, 1000}});
        document.setLayouts({document.makeLayout()});
        document.setNamedViews({{"Hala", {}, {{100, 100}, 50, 50, {}}}});
        save(document, "main.pongo");
        window.resize(1200, 800);
        window.show();
        REQUIRE(window.openDrawingFile(path("main.pongo")));
        QCoreApplication::processEvents();
        canvas = window.findChild<ui::CanvasWidget*>();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    void ctrlClick() {
        const auto at = canvas->worldToScreen({500, 500});
        for (const auto type : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event{type, at, canvas->mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::ControlModifier};
            QApplication::sendEvent(canvas, &event);
        }
        QCoreApplication::processEvents();
    }
    void setLink(const char* address, const char* place = "") {
        const model::EntityId line{1};
        canvas->setSelection(std::span{&line, 1});
        QTimer::singleShot(0, &window, [=] {
            auto* dialog = qobject_cast<ui::HyperlinkDialog*>(QApplication::activeModalWidget());
            REQUIRE(dialog != nullptr);
            dialog->findChild<QLineEdit*>(QStringLiteral("linkAddress"))->setText(QString::fromUtf8(address));
            dialog->findChild<QComboBox*>(QStringLiteral("linkPlace"))->setEditText(QString::fromUtf8(place));
            dialog->findChild<QPushButton*>(QStringLiteral("linkOk"))->click();
        });
        run("HIPERŁĄCZE");
        canvas->setSelection({});
    }
};

/// Answers the next question; gives how many there were.
struct Answer {
    int asked{0};
    QTimer timer;
    explicit Answer(QMessageBox::StandardButton with) {
        QObject::connect(&timer, &QTimer::timeout, [this, with] {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                ++asked;
                box->button(with)->click();
            }
        });
        timer.start(5);
    }
};

} // namespace

TEST_CASE("Addresses of hyperlinks are told apart", "[ui][hyperlink]") {
    using Kind = ui::HyperlinkTarget::Kind;
    const auto target = [](const char* address, const char* folder = "C:/rysunki") {
        return ui::hyperlinkTarget(QString::fromUtf8(address), QString::fromUtf8(folder));
    };
    CHECK(target("www.example.com")->page == QUrl{QStringLiteral("https://www.example.com")});
    CHECK(target("mailto:a@example.com")->kind == Kind::Page);
    for (const auto* refused : {"", "javascript://x", "ms-settings://a", "ftp://example.com/a", "http://", "search-ms://a"}) {
        CAPTURE(refused);
        CHECK_FALSE(target(refused));
    }
    CHECK(target("../b/plan.pongo")->file == QStringLiteral("C:/b/plan.pongo"));
    CHECK(target("plan.DXF")->isTrusted());
    CHECK_FALSE(target("plan.pongo", ""));
    CHECK(target("file:///C:/a/karta.pdf")->kind == Kind::Document);
    CHECK_FALSE(target("karta.pdf")->isTrusted());
    CHECK(target("\\\\serwer\\a\\plan.pongo")->network);
    CHECK_FALSE(target("//serwer/a/plan.pongo")->isTrusted());
    CHECK_FALSE(target("file://serwer/a/plan.pongo")->isTrusted());
    for (const auto* program : {"a.exe", "a.pdf.exe", "a.pdf.exe.", "a.lnk", "a.bat", "a", "a.url", "a.html"}) {
        CAPTURE(program);
        CHECK(target(program)->kind == Kind::Other);
    }
}

TEST_CASE("Ctrl and a click open the hyperlink of an object", "[ui][hyperlink]") {
    Desk desk;
    Browser browser;
    desk.ctrlClick();
    CHECK(browser.opened.isEmpty());

    desk.setLink("https://example.com/a");
    desk.ctrlClick();
    REQUIRE(browser.opened.size() == 1);
    CHECK(browser.opened[0] == QUrl{QStringLiteral("https://example.com/a")});
    CHECK(desk.canvas->selectedEntityIds().empty());

    SECTION("a named view and a layout") {
        desk.setLink("", "hala");
        desk.ctrlClick();
        CHECK(geo::areClose(desk.canvas->shownArea().center, {100, 100}, 1e-6));
        desk.run("ZOOMZAKRES");
        desk.setLink("", "Układ1");
        desk.ctrlClick();
        CHECK(desk.canvas->isPaperSpace());
    }
    SECTION("another drawing, next to this one") {
        desk.save({}, "other.pongo");
        desk.setLink("other.pongo");
        desk.ctrlClick();
        CHECK(desk.window.windowTitle().contains(QStringLiteral("other")));
    }
    SECTION("a file is opened after a question, a program never") {
        for (const auto* name : {"karta.pdf", "program.exe"}) {
            QFile file{desk.path(name)};
            REQUIRE(file.open(QIODevice::WriteOnly));
        }
        desk.setLink("karta.pdf");
        {
            Answer no{QMessageBox::No};
            desk.ctrlClick();
            CHECK(no.asked == 1);
            CHECK(browser.opened.size() == 1);
        }
        {
            Answer yes{QMessageBox::Yes};
            desk.ctrlClick();
            REQUIRE(browser.opened.size() == 2);
            CHECK(browser.opened[1].fileName() == QStringLiteral("karta.pdf"));
            desk.setLink("program.exe");
            desk.ctrlClick();
            REQUIRE(browser.opened.size() == 3);
            CHECK_FALSE(browser.opened[2].toString().contains(QStringLiteral("program")));
        }
    }
    SECTION("undone") {
        desk.run("COFNIJ");
        desk.ctrlClick();
        CHECK(browser.opened.size() == 1);
    }
}

TEST_CASE("Layouts of another drawing are chosen from a list", "[ui][layout][insert]") {
    Desk desk;
    model::Document other;
    auto first = other.makeLayout();
    first.name = "Rzut";
    auto second = first;
    second.id = model::SpaceId{first.id.value + 1};
    second.name = "Przekrój";
    other.setLayouts({first, second});
    other.setCurrentSpace(second.id);
    other.addEntity(geo::LineSegment{{10, 10}, {200, 10}});
    other.setCurrentSpace({});
    desk.save(other, "template.pongo");
    QTimer::singleShot(0, &desk.window, [] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        REQUIRE(dialog != nullptr);
        auto* list = dialog->findChild<QListWidget*>(QStringLiteral("templateLayouts"));
        REQUIRE(list->count() == 2);
        list->setCurrentRow(1);
        dialog->accept();
    });
    REQUIRE(desk.window.addLayoutsOf(desk.path("template.pongo")));
    CHECK(desk.canvas->isPaperSpace());
    const auto* tab = desk.window.findChild<QAbstractButton*>(QStringLiteral("layoutTab2"));
    REQUIRE(tab != nullptr);
    CHECK(tab->text() == QString::fromUtf8("Przekrój"));
    desk.run("COFNIJ");
    CHECK_FALSE(desk.canvas->isPaperSpace());

    desk.save({}, "empty.pongo");
    CHECK_FALSE(desk.window.addLayoutsOf(desk.path("empty.pongo")));
}

TEST_CASE("Nothing in the Insert menu is greyed out", "[ui][insert][menu]") {
    Desk desk;
    const auto* menu = desk.window.findChild<QMenuBar*>()->actions()[3]->menu();
    for (const auto* action : menu->actions()) {
        INFO(action->text().toStdString());
        CHECK((action->isSeparator() || action->isEnabled()));
        CHECK(action->menu() == nullptr);
    }
}

#include "test_insert.moc"
