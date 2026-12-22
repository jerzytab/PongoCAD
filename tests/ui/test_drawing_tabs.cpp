// Several drawings open at once, each in a tab.

#include <microcad/io/native/NativeSerializer.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QCloseEvent>
#include <QDir>
#include <QFrame>
#include <QMessageBox>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace native = microcad::io::native;
using microcad::tools::ToolKind;
using microcad::ui::CanvasWidget;

namespace {

struct Desk {
    QTemporaryDir folder;
    microcad::ui::MainWindow window;
    CanvasWidget* canvas{window.findChild<CanvasWidget*>()};
    QTabBar* tabs{window.findChild<QTabBar*>(QStringLiteral("drawingTabs"))};
    int asked{0};

    Desk() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        canvas->resize(600, 400);
    }
    void run(const QString& command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, command));
    }
    void line(const char* to) {
        run(QStringLiteral("LINIA"));
        REQUIRE(canvas->submitToolInput(QStringLiteral("0,0")));
        REQUIRE(canvas->submitToolInput(QString::fromUtf8(to)));
        canvas->cancelActiveTool();
    }
    [[nodiscard]] int objects() {
        canvas->selectAll();
        const auto count = static_cast<int>(canvas->selectedEntityIds().size());
        canvas->clearSelection();
        return count;
    }
    QString file(const char* name, int circles) {
        const auto path = std::filesystem::path{folder.path().toStdU16String()} / name;
        model::Document doc;
        for (int i = 0; i < circles; ++i) {
            doc.addEntity(geo::Circle{{i * 10.0, 0}, 3.0});
        }
        REQUIRE(native::saveFile(doc, path));
        return QString::fromStdU16String(path.u16string());
    }
    void pressClose(int tab) {
        auto* button = qobject_cast<QToolButton*>(tabs->tabButton(tab, QTabBar::RightSide));
        REQUIRE(button != nullptr);
        button->click();
    }
    /// Answers the next question about changes.
    void answer(const QString& choice) {
        QTimer::singleShot(0, &window, [this, choice] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            REQUIRE(box != nullptr);
            ++asked;
            for (auto* button : box->buttons()) {
                if (button->text() == choice) {
                    button->click();
                    return;
                }
            }
            box->reject();
        });
    }
    [[nodiscard]] QStringList names() const {
        QStringList out;
        for (int i = 0; i < tabs->count(); ++i) {
            out << tabs->tabText(i);
        }
        return out;
    }
};

QStringList list(std::initializer_list<const char*> names) {
    QStringList out;
    for (const char* name : names) {
        out << QString::fromUtf8(name);
    }
    return out;
}

} // namespace

TEST_CASE("New drawings get tabs and keep their contents", "[ui][tabs]") {
    Desk desk;
    CHECK(desk.names() == list({"Początek"})); // the program starts there
    desk.run(QStringLiteral("NOWY"));
    CHECK(desk.names() == list({"Początek", "Rysunek1"}));
    desk.line("50,0");
    const double scale = desk.canvas->viewport().pixelsPerUnit();
    desk.window.findChild<QToolButton*>(QStringLiteral("newDrawingTab"))->click();
    CHECK(desk.names() == list({"Początek", "Rysunek1*", "Rysunek2"}));
    CHECK(desk.tabs->currentIndex() == 2);
    CHECK(desk.objects() == 0);
    desk.line("10,0");
    desk.line("20,0");
    desk.canvas->zoomExtents();

    desk.tabs->setCurrentIndex(1);
    CHECK(desk.objects() == 1);
    CHECK(desk.canvas->viewport().pixelsPerUnit() == scale);
    CHECK(desk.window.windowTitle().contains(QStringLiteral("Rysunek1")));
    // Undo is that of the shown drawing.
    desk.run(QStringLiteral("COFNIJ"));
    CHECK(desk.objects() == 0);
    CHECK(desk.names() == list({"Początek", "Rysunek1*", "Rysunek2*"}));
    desk.tabs->setCurrentIndex(2);
    CHECK(desk.objects() == 2);
    desk.run(QStringLiteral("COFNIJ"));
    CHECK(desk.objects() == 1);
}

TEST_CASE("A tool under way ends with a change of the tab", "[ui][tabs]") {
    Desk desk;
    desk.run(QStringLiteral("NOWY"));
    desk.run(QStringLiteral("NOWY"));
    desk.run(QStringLiteral("LINIA"));
    REQUIRE(desk.canvas->submitToolInput(QStringLiteral("0,0")));
    desk.tabs->setCurrentIndex(1);
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);
    CHECK(desk.objects() == 0);
}

TEST_CASE("Files open in tabs, each once", "[ui][tabs]") {
    Desk desk;
    const auto first = desk.file("a.mcad", 1);
    const auto second = desk.file("b.mcad", 2);
    REQUIRE(desk.window.openDrawingFile(first));
    REQUIRE(desk.window.openDrawingFile(second));
    CHECK(desk.names() == list({"Początek", "a.mcad", "b.mcad"}));
    CHECK(desk.objects() == 2);
    REQUIRE(desk.window.openDrawingFile(first));
    CHECK(desk.tabs->count() == 3);
    CHECK(desk.tabs->currentIndex() == 1);
    CHECK(desk.objects() == 1);

    // Saved where it came from, and only it.
    desk.line("5,5");
    desk.tabs->setCurrentIndex(2);
    desk.tabs->setCurrentIndex(1);
    desk.run(QStringLiteral("ZAPISZ"));
    CHECK(desk.names() == list({"Początek", "a.mcad", "b.mcad"}));
    const auto stored = native::loadFile(std::filesystem::path{first.toStdU16String()});
    REQUIRE(stored.has_value());
    CHECK(stored->entityCount() == 2);
    CHECK(native::loadFile(std::filesystem::path{second.toStdU16String()})->entityCount() == 2);
}

TEST_CASE("Tabs close, with a question only about changes", "[ui][tabs]") {
    Desk desk;
    REQUIRE(desk.window.openDrawingFile(desk.file("a.mcad", 1)));
    REQUIRE(desk.window.openDrawingFile(desk.file("b.mcad", 2)));
    REQUIRE(desk.window.openDrawingFile(desk.file("c.mcad", 3)));
    desk.pressClose(1); // not the shown one
    CHECK(desk.names() == list({"Początek", "b.mcad", "c.mcad"}));
    CHECK(desk.tabs->currentIndex() == 2);
    CHECK(desk.objects() == 3);

    desk.line("5,5");
    desk.tabs->setCurrentIndex(1);
    desk.answer(QStringLiteral("Anuluj"));
    desk.pressClose(2);
    CHECK(desk.asked == 1);
    CHECK(desk.tabs->count() == 3);
    CHECK(desk.objects() == 4); // shown for the question

    desk.tabs->setCurrentIndex(1);
    desk.answer(QStringLiteral("Zapisz"));
    desk.pressClose(2);
    CHECK(desk.asked == 2);
    CHECK(desk.names() == list({"Początek", "b.mcad"}));
    CHECK(desk.objects() == 2);
    const auto path = std::filesystem::path{desk.folder.path().toStdU16String()} / "c.mcad";
    CHECK(native::loadFile(path)->entityCount() == 4);
}

TEST_CASE("Without drawings there is the start page", "[ui][tabs]") {
    Desk desk;
    desk.run(QStringLiteral("NOWY"));
    desk.run(QStringLiteral("NOWY"));
    desk.run(QStringLiteral("ZAMKNIJWSZYSTKO"));
    CHECK(desk.names() == list({"Początek"}));
    CHECK(desk.tabs->currentIndex() == 0);
    const auto enabled = [&](const char* command) {
        for (auto* action : desk.window.findChildren<QAction*>()) {
            if (action->property("mcadCommand").toString() == QString::fromUtf8(command)) {
                return action->isEnabled();
            }
        }
        return false;
    };
    CHECK_FALSE(enabled("ZAPISZ"));
    CHECK_FALSE(enabled("ZAMKNIJ"));
    CHECK(enabled("NOWY"));
    desk.run(QStringLiteral("LINIA"));
    CHECK(desk.canvas->activeDrawTool() == ToolKind::None);

    desk.run(QStringLiteral("NOWY"));
    CHECK(desk.names() == list({"Początek", "Rysunek3"}));
    CHECK(enabled("ZAPISZ"));
    desk.line("5,5");
    CHECK(desk.objects() == 1);
}

TEST_CASE("A block edited in one tab waits there", "[ui][tabs]") {
    Desk desk;
    const auto path = std::filesystem::path{desk.folder.path().toStdU16String()} / "blok.mcad";
    model::Document doc;
    model::Entity circle;
    circle.geometry = geo::Circle{{0, 0}, 10.0};
    doc.addEntity(model::Insert{model::makeBlock("Okno", {}, {circle}), {0, 0}, 1.0, 1.0, {}});
    REQUIRE(native::saveFile(doc, path));
    REQUIRE(desk.window.openDrawingFile(QString::fromStdU16String(path.u16string())));
    emit desk.canvas->blockEditRequested(QStringLiteral("Okno"));
    desk.line("50,0");
    const auto* bar = desk.window.findChild<QFrame*>(QStringLiteral("blockEditBar"));
    CHECK_FALSE(bar->isHidden());
    desk.run(QStringLiteral("NOWY"));
    CHECK(bar->isHidden());
    CHECK(desk.names() == list({"Początek", "blok.mcad*", "Rysunek1"}));
    desk.tabs->setCurrentIndex(1);
    CHECK_FALSE(bar->isHidden());
    CHECK(desk.objects() == 2);
    desk.window.findChild<QPushButton*>(QStringLiteral("saveBlockEdit"))->click();
    CHECK(desk.objects() == 1); // the insert
    desk.run(QStringLiteral("ZAPISZ"));
    CHECK(native::loadFile(path)->findBlock("Okno")->entities.size() == 2);
}

TEST_CASE("Closing the program asks about every changed drawing", "[ui][tabs]") {
    Desk desk;
    desk.run(QStringLiteral("NOWY"));
    desk.line("5,5");
    desk.run(QStringLiteral("NOWY"));
    desk.run(QStringLiteral("NOWY"));
    desk.line("7,7");

    QDir copies{QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/autosave")};
    const auto before = copies.entryList({QStringLiteral("*.mcad")}).size();
    for (auto* timer : desk.window.findChildren<QTimer*>()) {
        if (timer->interval() == 5 * 60 * 1000) {
            QMetaObject::invokeMethod(timer, "timeout");
        }
    }
    copies.refresh();
    CHECK(copies.entryList({QStringLiteral("*.mcad")}).size() == before + 2);

    QCloseEvent refused;
    desk.answer(QStringLiteral("Anuluj"));
    QApplication::sendEvent(&desk.window, &refused);
    CHECK_FALSE(refused.isAccepted());
    CHECK(desk.asked == 1);
    CHECK(desk.tabs->currentIndex() == 1);
    CHECK(desk.tabs->count() == 4);

    QCloseEvent closed;
    desk.answer(QStringLiteral("Nie zapisuj"));
    // The second question comes when the first one is answered.
    QTimer::singleShot(0, &desk.window, [&] { desk.answer(QStringLiteral("Nie zapisuj")); });
    QApplication::sendEvent(&desk.window, &closed);
    CHECK(closed.isAccepted());
    CHECK(desk.asked == 3);
    copies.refresh();
    CHECK(copies.entryList({QStringLiteral("*.mcad")}).size() == before);
}

TEST_CASE("The first drawing is fitted to the canvas as shown", "[ui][tabs]") {
    Desk desk;
    desk.window.resize(1300, 800);
    desk.window.show();
    QApplication::processEvents();
    CHECK_FALSE(desk.canvas->isVisible());
    REQUIRE(desk.window.openDrawingFile(desk.file("a.mcad", 5)));
    const auto size = desk.canvas->size();
    const double scale = desk.canvas->viewport().pixelsPerUnit();
    QApplication::processEvents();
    CHECK(desk.canvas->isVisible());
    CHECK(desk.canvas->size() == size);
    desk.canvas->zoomExtents();
    CHECK(desk.canvas->viewport().pixelsPerUnit() == scale);

    // Nothing between the only tab and the plus.
    desk.run(QStringLiteral("ZAMKNIJ"));
    QApplication::processEvents();
    const auto* plus = desk.window.findChild<QToolButton*>(QStringLiteral("newDrawingTab"));
    CHECK(desk.tabs->minimumSizeHint().width() < 10); // with any font
    CHECK(plus->x() - (desk.tabs->x() + desk.tabs->tabRect(0).right()) < 8);
}
