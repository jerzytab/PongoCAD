// SEARCH: commands, layers, settings and drawings from one field.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/LayerCombo.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QPointer>
#include <QSettings>
#include <QShortcut>
#include <QTabBar>
#include <QTemporaryDir>

using namespace pongocad;
namespace model = core::model;

namespace {

struct Finder {
    QTemporaryDir folder;
    ui::MainWindow window;
    ui::CanvasWidget* canvas{window.findChild<ui::CanvasWidget*>()};
    QPointer<QDialog> search{};

    Finder() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        window.resize(1300, 800);
        window.show();
    }
    ~Finder() { QSettings{}.remove(QStringLiteral("files/recent")); }

    QString openHouse() {
        model::Document document;
        document.addLayer("Ściany nośne", model::ColorRgb{255, 0, 0});
        document.addLayer("Ściany stare", model::ColorRgb{0, 255, 0});
        const QString path = folder.filePath(QStringLiteral("dom.pongo"));
        REQUIRE(io::native::saveFile(document, ui::toPath(path)));
        REQUIRE(window.openDrawingFile(path));
        return path;
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    void open() {
        for (auto* shortcut : window.findChildren<QShortcut*>()) {
            if (shortcut->key() == QKeySequence{QStringLiteral("Ctrl+Shift+K")}) {
                emit shortcut->activated();
            }
        }
        search = window.findChild<QDialog*>(QStringLiteral("searchWindow"));
        REQUIRE(search);
    }
    [[nodiscard]] QLineEdit* field() const { return search->findChild<QLineEdit*>(); }
    [[nodiscard]] QStringList type(const char* text) const {
        field()->setText(QString::fromUtf8(text));
        QStringList out;
        const auto* list = search->findChild<QListWidget*>();
        for (int i = 0; i < list->count(); ++i) {
            if (list->item(i)->flags().testFlag(Qt::ItemIsEnabled)) {
                out << list->item(i)->text();
            }
        }
        return out;
    }
    void press(int key) const {
        QKeyEvent down{QEvent::KeyPress, key, Qt::NoModifier};
        QCoreApplication::sendEvent(field(), &down);
    }
};

QString text(const char* utf8) {
    return QString::fromUtf8(utf8);
}

} // namespace

TEST_CASE("The search starts commands found by a name or a description", "[ui][search]") {
    Finder finder;
    finder.openHouse();
    finder.open();
    CHECK_FALSE(finder.type("").isEmpty()); // the recent ones
    CHECK(finder.type("okrag").value(0).startsWith(text("OKRĄG")));
    CHECK(finder.type("circle").value(0).startsWith(text("OKRĄG")));
    CHECK_FALSE(finder.type("lustrzane odbicie").isEmpty()); // only in a description
    CHECK(finder.type("qqqq").isEmpty());
    finder.press(Qt::Key_Return); // nothing to start
    REQUIRE(finder.search);
    CHECK(finder.search->isVisible());

    REQUIRE(finder.type("okrag").size() > 1);
    finder.press(Qt::Key_Down);
    CHECK(finder.search->findChild<QListWidget*>()->currentRow() == 1);
    finder.press(Qt::Key_Up);
    finder.press(Qt::Key_Return);
    CHECK(finder.canvas->activeDrawTool() == tools::ToolKind::Circle);

    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    finder.open();
    finder.press(Qt::Key_Escape);
    CHECK(finder.canvas->activeDrawTool() == tools::ToolKind::Circle); // it goes on
}

TEST_CASE("The search makes a layer current", "[ui][search]") {
    Finder finder;
    finder.openHouse();
    finder.open();
    REQUIRE(finder.type("sciany no").value(0) == text("Ściany nośne"));
    finder.press(Qt::Key_Return);
    CHECK(finder.window.findChild<ui::LayerCombo*>()->currentText() == text("Ściany nośne"));
}

TEST_CASE("The search shows a setting and opens a drawing", "[ui][search]") {
    Finder finder;
    const QString path = finder.openHouse();
    finder.open();
    REQUIRE(finder.type("kostke widoku").value(0) == text("Kostkę widoku w rogu"));
    finder.press(Qt::Key_Return);
    QCoreApplication::processEvents();
    auto* cube = finder.window.findChild<QCheckBox*>(QStringLiteral("showViewCube"));
    REQUIRE(cube != nullptr);
    CHECK(cube->isVisible());
    CHECK(finder.window.focusWidget() == cube);

    // No drawing is in sight now, so nothing that needs one is offered.
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    finder.open();
    CHECK(finder.type("sciany").isEmpty());
    CHECK_FALSE(finder.type("okrag").value(0).startsWith(text("OKRĄG")));
    REQUIRE(finder.type("dom.pongo") == QStringList{text("dom.pongo")});
    finder.press(Qt::Key_Return);
    CHECK_FALSE(cube->isVisible());
    CHECK(finder.window.findChild<QTabBar*>(QStringLiteral("drawingTabs"))->count() == 3); // not opened twice
}
