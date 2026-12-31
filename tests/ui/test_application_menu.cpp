// The menu under the logo and what it imports, exports and publishes.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/PurgeDialog.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QApplication>
#include <QDialog>
#include <QEnterEvent>
#include <QFile>
#include <QCheckBox>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QLineEdit>
#include <QMenu>
#include <QPointer>
#include <QScrollArea>
#include <QSettings>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;

namespace {

QByteArray bytesOf(const QString& path) {
    QFile file{path};
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
}

struct Office {
    QTemporaryDir folder;
    pongocad::ui::MainWindow window;
    pongocad::ui::CanvasWidget* canvas{window.findChild<pongocad::ui::CanvasWidget*>()};
    QPointer<QDialog> menu{};

    Office() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        QSettings{}.remove(QStringLiteral("files/pinned"));
        window.resize(1300, 800);
        window.show();
    }
    ~Office() { QSettings{}.remove(QStringLiteral("files/recent")); }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    void open() {
        QMetaObject::invokeMethod(&window, "showApplicationMenu", Qt::DirectConnection);
        menu = window.findChild<QDialog*>(QStringLiteral("applicationMenu"));
        REQUIRE(menu);
    }
    [[nodiscard]] QWidget* page() const { return menu->findChild<QScrollArea*>(QStringLiteral("applicationMenuPage"))->widget(); }
    [[nodiscard]] QStringList options() const {
        QStringList out;
        for (const auto* button : page()->findChildren<QAbstractButton*>()) {
            if (button->objectName().startsWith(QStringLiteral("recent"))) {
                continue; // the order, the size of icons and buttons of the rows
            }
            out << (button->isEnabled() ? button->text() : QStringLiteral("(%1)").arg(button->text()));
        }
        return out;
    }
    [[nodiscard]] QAbstractButton* button(const QWidget* in, const char* text) const {
        for (auto* one : in->findChildren<QAbstractButton*>()) {
            if (one->text() == QString::fromUtf8(text)) {
                return one;
            }
        }
        FAIL("no button " << text);
        return nullptr;
    }
    void point(const char* row) {
        QEnterEvent enter{QPointF{5, 5}, QPointF{5, 5}, QPointF{5, 5}};
        QCoreApplication::sendEvent(button(menu, row), &enter);
    }
    static void wait(int ms) {
        QEventLoop loop;
        QTimer::singleShot(ms, &loop, &QEventLoop::quit);
        loop.exec();
    }
    [[nodiscard]] QString path(const char* name) const { return folder.filePath(QString::fromUtf8(name)); }
    QString drawing(const char* name, model::DrawingUnits units = {}) {
        model::Document document;
        document.setUnits(units);
        const auto layer = document.addLayer("Walls", model::ColorRgb{255, 0, 0});
        document.addEntity(geo::Circle{geo::Vec2{10, 0}, 5}, layer);
        document.addEntity(geo::LineSegment{geo::Vec2{0, 0}, geo::Vec2{10, 0}}, layer);
        REQUIRE(native::saveFile(document, std::filesystem::path{path(name).toStdU16String()}));
        return path(name);
    }
    [[nodiscard]] int objects() {
        canvas->selectAll();
        const auto count = static_cast<int>(canvas->selectedEntityIds().size());
        canvas->clearSelection();
        return count;
    }
};

QStringList list(std::initializer_list<const char*> texts) {
    QStringList out;
    for (const char* text : texts) {
        out << QString::fromUtf8(text);
    }
    return out;
}

} // namespace

TEST_CASE("A row of the application menu shows its options", "[ui][menu]") {
    Office office;
    office.run("NOWY");
    office.open();
    office.point("Eksportuj");
    CHECK(office.options().isEmpty()); // not at once: the cursor may only pass
    office.wait(250);
    CHECK(office.options() == list({"PDF", "DXF", "DWG"}));
    office.point("Zamknij");
    QEnterEvent enter{QPointF{5, 5}, QPointF{5, 5}, QPointF{5, 5}};
    QCoreApplication::sendEvent(office.page()->parentWidget()->parentWidget(), &enter); // on the way to an option
    office.wait(250);
    CHECK(office.options() == list({"PDF", "DXF", "DWG"}));

    office.button(office.menu, "Import")->click(); // has no command of its own
    CHECK(office.menu->isVisible());
    CHECK(office.options() == list({"Obiekty z rysunku", "Rysunek jako podkład", "Obraz", "PDF"}));
    office.point("Drukuj");
    office.wait(250);
    CHECK(office.options() == list({"Drukuj", "(Ustawienia strony)"})); // the model has no page
    office.point("Opublikuj");
    office.wait(250);
    CHECK(office.options() == list({"(Wszystkie układy w jednym PDF)", "Spakuj do wysłania", "Paczka"}));
    office.point("Zapisz");
    office.wait(250);
    CHECK(office.options().isEmpty()); // back to recent drawings
}

TEST_CASE("Away from the rows the application menu shows recent drawings again", "[ui][menu]") {
    Office office;
    REQUIRE(office.window.openDrawingFile(office.drawing("house.pongo")));
    office.open();
    const auto leave = [&](QObject* what) {
        QEvent event{QEvent::Leave};
        QCoreApplication::sendEvent(what, &event);
    };
    auto* page = office.menu->findChild<QScrollArea*>(QStringLiteral("applicationMenuPage"));
    office.point("Opublikuj");
    office.wait(250);
    CHECK(office.options().size() == 3);
    leave(office.button(office.menu, "Opublikuj"));
    QEnterEvent enter{QPointF{5, 5}, QPointF{5, 5}, QPointF{5, 5}};
    QCoreApplication::sendEvent(page, &enter); // to the options
    office.wait(400);
    CHECK(office.options().size() == 3);
    leave(page);
    office.wait(400);
    CHECK(office.options() == list({"house.pongo"}));
}

TEST_CASE("Recent drawings are pinned and taken off the list, also those that are gone", "[ui][menu]") {
    Office office;
    for (const char* name : {"a.pongo", "b.pongo", "c.pongo"}) {
        REQUIRE(office.window.openDrawingFile(office.drawing(name)));
    }
    REQUIRE(QFile::remove(office.path("b.pongo")));
    const auto choose = [&](const char* row, const char* action) {
        auto* dots = office.button(office.page(), row)->findChild<QAbstractButton*>(QStringLiteral("recentDots"));
        REQUIRE(dots->isEnabled());
        dots->click();
        auto* menu = office.button(office.page(), row)->findChild<QMenu*>(QStringLiteral("recentMenu"));
        REQUIRE(menu != nullptr);
        REQUIRE(menu->actions().size() == 2);
        const auto actions = menu->actions();
        const auto found = std::ranges::find(actions, QString::fromUtf8(action), &QAction::text);
        const bool isThere = found != actions.end();
        REQUIRE(isThere);
        (*found)->trigger();
        // Without a screen every popup closes together with the first one.
        delete office.menu;
        office.open();
    };
    office.open();
    CHECK(office.options() == list({"c.pongo", "b.pongo", "a.pongo"}));
    choose("a.pongo", "Przypnij na górze");
    CHECK(office.options() == list({"a.pongo", "c.pongo", "b.pongo"}));
    CHECK(QSettings{}.value(QStringLiteral("files/pinned")).toStringList().size() == 1);
    choose("b.pongo", "Usuń z listy");
    CHECK(office.options() == list({"a.pongo", "c.pongo"}));
    choose("a.pongo", "Odepnij");
    CHECK(QSettings{}.value(QStringLiteral("files/pinned")).toStringList().isEmpty());
}

TEST_CASE("The three dots of the start page have the options of the right button", "[ui][menu]") {
    Office office;
    REQUIRE(office.window.openDrawingFile(office.drawing("house.pongo")));
    QAbstractButton* dots = nullptr;
    for (auto* one : office.window.findChildren<QAbstractButton*>(QStringLiteral("recentDots"))) {
        dots = one; // the application menu is closed, so only the start page has them
    }
    REQUIRE(dots != nullptr);
    dots->click();
    auto* menu = dots->parentWidget()->findChild<QMenu*>(QStringLiteral("recentMenu"));
    REQUIRE(menu != nullptr);
    QStringList texts;
    for (const auto* action : menu->actions()) {
        if (!action->isSeparator()) {
            texts << action->text();
        }
    }
    CHECK(texts == list({"Otwórz", "Kopiuj ścieżkę", "Otwórz folder", "Przypnij na górze", "Usuń z listy"}));
}

TEST_CASE("Options of the application menu work", "[ui][menu]") {
    Office office;
    auto* tabs = office.window.findChild<QTabBar*>(QStringLiteral("drawingTabs"));
    office.open();
    office.point("Zapisz jako");
    office.wait(250);
    CHECK(office.options() == list({"(Rysunek PongoCAD)", "(Rysunek DXF)", "(Rysunek DWG)", "(Wersja)"})); // there is no drawing
    office.point("Nowy");
    office.wait(250);
    office.button(office.page(), "Rysunek")->click();
    CHECK(tabs->count() == 2);
    office.run("NOWY");
    CHECK(tabs->count() == 3);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK_FALSE(office.menu);

    office.open();
    office.point("Zamknij");
    office.wait(250);
    office.button(office.page(), "Wszystkie rysunki")->click();
    CHECK(tabs->count() == 1);

    REQUIRE(office.window.openDrawingFile(office.drawing("house.pongo")));
    office.run("ZAMKNIJ");
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    office.open();
    CHECK(office.options() == list({"house.pongo"}));
    office.button(office.page(), "house.pongo")->click();
    CHECK(tabs->count() == 2);
}

TEST_CASE("The application menu finds commands", "[ui][menu]") {
    Office office;
    office.run("NOWY");
    office.open();
    auto* search = office.menu->findChild<QLineEdit*>();
    search->setText(QStringLiteral("okr"));
    REQUIRE_FALSE(office.options().isEmpty());
    CHECK(office.options().front().startsWith(QString::fromUtf8("OKRĄG")));
    search->setText(QStringLiteral("qqqq"));
    CHECK(office.options().isEmpty());
    search->setText(QStringLiteral("okrąg"));
    QMetaObject::invokeMethod(search, "returnPressed");
    CHECK(office.canvas->activeDrawTool() == pongocad::tools::ToolKind::Circle);
}

TEST_CASE("Objects of a file are imported into the drawing", "[ui][menu]") {
    Office office;
    office.run("NOWY");
    model::DrawingUnits metres;
    metres.insertUnit = 6; // metres
    REQUIRE(office.window.importFile(office.drawing("metres.pongo", metres))); // into millimetres
    CHECK(office.objects() == 2);
    CHECK(office.window.findChild<QTabBar*>(QStringLiteral("drawingTabs"))->count() == 2);
    REQUIRE(office.window.exportDxf(office.path("out.dxf")));
    CHECK(QFile::exists(office.path("out.dxf")));
    CHECK_FALSE(office.window.windowTitle().contains(QStringLiteral("out"))); // only a copy
    CHECK(office.window.isWindowModified());

    const auto copy = pongocad::ui::loadDrawing(pongocad::ui::toPath(office.path("out.dxf")));
    REQUIRE(copy);
    CHECK(copy->document.findLayerByName("Walls") != nullptr);
    int circles = 0;
    for (const auto& entity : copy->document.entities()) {
        if (const auto* circle = std::get_if<geo::Circle>(&entity.geometry)) {
            ++circles;
            CHECK(circle->radius == Catch::Approx(5000.0));
            CHECK(circle->center.x == Catch::Approx(10000.0));
        }
    }
    CHECK(circles == 1);
    office.run("COFNIJ");
    CHECK(office.objects() == 0);
}

TEST_CASE("All layouts go into one PDF", "[ui][menu]") {
    Office office;
    office.run("NOWY");
    office.run("NOWYUKŁAD");
    office.run("NOWYUKŁAD");
    office.open();
    office.point("Opublikuj");
    office.wait(250);
    CHECK(office.options().contains(QStringLiteral("Wszystkie układy w jednym PDF")));
    office.menu->close();
    REQUIRE(office.window.publishLayouts(office.path("all.pdf")));
    QFile pdf{office.path("all.pdf")};
    REQUIRE(pdf.open(QIODevice::ReadOnly));
    CHECK(pdf.readAll().contains("/Count 2"));
}

TEST_CASE("PURGE deletes what is checked", "[ui][menu]") {
    Office office;
    model::Document document;
    const auto inside = document.addLayer("Inside", model::ColorRgb{255, 0, 0});
    model::Entity part;
    part.id = model::EntityId{1};
    part.layerId = inside;
    part.geometry = geo::Circle{geo::Vec2{0, 0}, 5};
    REQUIRE(document.defineBlock(model::makeBlock("Window", {}, {part})));
    REQUIRE(native::saveFile(document, std::filesystem::path{office.path("purge.pongo").toStdU16String()}));
    REQUIRE(office.window.openDrawingFile(office.path("purge.pongo")));

    const auto purge = [&](auto act) {
        bool seen = false;
        QTimer::singleShot(0, [&] {
            auto* dialog = office.window.findChild<pongocad::ui::PurgeDialog*>();
            REQUIRE(dialog != nullptr);
            seen = true;
            act(*dialog, *dialog->findChild<QTreeWidget*>());
        });
        office.run("CZYŚĆ");
        CHECK(seen);
    };
    const auto summary = [](const QDialog& dialog) { return dialog.findChild<QLabel*>(QStringLiteral("purgeSummary"))->text(); };

    purge([&](QDialog& dialog, QTreeWidget& tree) {
        REQUIRE(tree.topLevelItemCount() == 2);
        CHECK(tree.topLevelItem(0)->text(0) == QStringLiteral("Bloki (1)"));
        CHECK(tree.topLevelItem(1)->childCount() == 5); // four of every new drawing
        CHECK(summary(dialog) == QString::fromUtf8("Do usunięcia: 6"));
        tree.topLevelItem(0)->setCheckState(0, Qt::Unchecked);
        QCoreApplication::processEvents();
        CHECK(summary(dialog) == QString::fromUtf8("Do usunięcia: 4\nZaznaczone, ale używane przez coś, co zostaje: 1"));
        dialog.findChild<QPushButton*>(QStringLiteral("purge"))->click();
    });
    purge([&](QDialog& dialog, QTreeWidget& tree) {
        REQUIRE(tree.topLevelItemCount() == 2);
        CHECK(tree.topLevelItem(1)->child(0)->text(0) == QStringLiteral("Inside"));
        dialog.findChild<QPushButton*>(QStringLiteral("purge"))->click();
    });
    purge([&](QDialog& dialog, QTreeWidget& tree) {
        CHECK(tree.topLevelItemCount() == 0);
        CHECK_FALSE(dialog.findChild<QPushButton*>(QStringLiteral("purge"))->isEnabled());
        dialog.reject();
    });
    office.run("COFNIJ");
    purge([&](QDialog& dialog, QTreeWidget& tree) {
        CHECK(tree.topLevelItemCount() == 2);
        dialog.reject();
    });
}

TEST_CASE("The Draw menu begins circles and arcs in the chosen way", "[ui][menu]") {
    Office office;
    office.run("NOWY");
    const auto choose = [&](const char* text, pongocad::tools::ToolKind kind) {
        const auto actions = office.window.findChildren<QAction*>();
        const auto found = std::ranges::find_if(actions, [&](const QAction* a) { return a->text() == QString::fromUtf8(text); });
        const bool isThere = found != actions.end();
        REQUIRE(isThere);
        (*found)->trigger();
        REQUIRE(office.canvas->activeDrawTool() == kind);
    };
    choose("Styczny, styczny, s&tyczny", pongocad::tools::ToolKind::Circle);
    CHECK_FALSE(office.canvas->submitToolInput(QStringLiteral("5"))); // objects first
    choose("Środek, &średnica", pongocad::tools::ToolKind::Circle);
    REQUIRE(office.canvas->submitToolInput(QStringLiteral("0,0")));
    REQUIRE(office.canvas->submitToolInput(QStringLiteral("10")));
    CHECK(office.canvas->toolSettings().circleRadius == 5.0);
    choose("Środek, &promień", pongocad::tools::ToolKind::Circle);
    REQUIRE(office.canvas->submitToolInput(QStringLiteral("0,0")));
    REQUIRE(office.canvas->submitToolInput(QStringLiteral("10")));
    CHECK(office.canvas->toolSettings().circleRadius == 10.0);

    choose("Początek, koniec, p&romień", pongocad::tools::ToolKind::Arc);
    for (const char* typed : {"0,0", "10,0", "5"}) { // start, end, radius
        REQUIRE(office.canvas->submitToolInput(QString::fromLatin1(typed)));
    }
    CHECK(office.canvas->activeDrawTool() == pongocad::tools::ToolKind::None);

    choose("Prze&dłuż", pongocad::tools::ToolKind::Lengthen);
}

TEST_CASE("Opening a DWG warns until it is switched off", "[ui][file][dwg]") {
    const QString key = QStringLiteral("files/dwgWarningOff");
    QSettings{}.remove(key);
    const QString path = QStringLiteral(PONGOCAD_TEST_DRAWINGS "/plan_2000.dwg");
    int shown = 0;
    const auto open = [&](bool switchOff) {
        Office office;
        QTimer look;
        QObject::connect(&look, &QTimer::timeout, &office.window, [&] {
            if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
                ++shown;
                REQUIRE(box->checkBox() != nullptr);
                box->checkBox()->setChecked(switchOff);
                box->accept();
            }
        });
        look.start(20);
        REQUIRE(office.window.openDrawingFile(path));
        QCoreApplication::processEvents();
    };
    open(false);
    CHECK(shown == 1);
    open(true);
    CHECK(shown == 2);
    open(false);
    CHECK(shown == 2);
    QSettings{}.remove(key);
}

TEST_CASE("A copy is saved as DWG, never over an open one", "[ui][menu][dwg]") {
    const QString key = QStringLiteral("files/dwgWarningOff");
    QSettings{}.setValue(key, true); // it would wait for an answer
    Office office;
    const QString original = office.path("żółty.dwg");
    REQUIRE(QFile::copy(QStringLiteral(PONGOCAD_TEST_DRAWINGS "/plan_2000.dwg"), original));
    REQUIRE(office.window.openDrawingFile(original));
    const auto dwg = [](const QString& name) { return pongocad::ui::loadDrawing(pongocad::ui::toPath(name)); };

    // A message would stop here: the copy holds everything.
    const QString copy = office.path("kopia ż.dwg");
    REQUIRE(office.window.exportDwg(copy));
    CHECK_FALSE(office.window.windowTitle().contains(QStringLiteral("kopia")));
    const auto again = dwg(copy);
    REQUIRE(again);
    CHECK(again->document.entityCount() == dwg(original)->document.entityCount());
    CHECK(again->document.findLayerByName("Ściany") != nullptr);
    REQUIRE(again->document.findBlock("NOWY") != nullptr);
    CHECK(again->document.findBlock("NOWY")->entities.size() == 1);
    CHECK(office.window.exportDwg(copy)); // a copy may be made anew
    CHECK_FALSE(QFile::exists(office.path("kopia ż - oryginał.dwg")));

    const auto contents = bytesOf(original);
    QTimer look;
    QString said;
    QObject::connect(&look, &QTimer::timeout, &office.window, [&] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) {
            said = box->text();
            box->accept();
        }
    });
    look.start(20);
    CHECK_FALSE(office.window.exportDwg(original));
    CHECK(said.contains(QStringLiteral("inną nazwę")));
    CHECK(bytesOf(original) == contents);
    QSettings{}.remove(key);
}

TEST_CASE("An opened DWG is saved in its file, and the one of another program is kept", "[ui][menu][dwg]") {
    const QString key = QStringLiteral("files/dwgWarningOff");
    QSettings{}.setValue(key, true);
    QSettings{}.remove(QStringLiteral("files/writtenDwg"));
    const QString sample = QStringLiteral(PONGOCAD_TEST_DRAWINGS "/plan_2000.dwg");
    QTemporaryDir folder;
    const QString file = folder.filePath(QString::fromUtf8("żółty.dwg"));
    const QString kept = folder.filePath(QString::fromUtf8("żółty - oryginał.dwg"));
    const QString second = folder.filePath(QString::fromUtf8("żółty - oryginał 2.dwg"));
    REQUIRE(QFile::copy(sample, file));
    const auto count = [&] {
        const auto loaded = pongocad::ui::loadDrawing(pongocad::ui::toPath(file));
        return loaded ? loaded->document.entityCount() : 0;
    };
    const auto objects = count();
    {
        Office office;
        REQUIRE(office.window.openDrawingFile(file));
        office.run("_LINE");
        for (const char* typed : {"0,0", "10,0"}) {
            REQUIRE(office.canvas->submitToolInput(QString::fromLatin1(typed)));
        }
        office.canvas->cancelActiveTool();
        CHECK(office.window.isWindowModified());
        office.run("_QSAVE"); // a window asking for a name would stop here
        CHECK_FALSE(office.window.isWindowModified());
        CHECK(office.window.windowTitle().contains(QString::fromUtf8("żółty.dwg")));
        CHECK(bytesOf(kept) == bytesOf(sample));
        CHECK(bytesOf(file) != bytesOf(sample));
        office.run("_QSAVE");
        CHECK_FALSE(QFile::exists(second));
    }
    {
        Office office;
        REQUIRE(office.window.openDrawingFile(file)); // what PongoCAD has written is not kept again
        CHECK(count() == objects + 1);
        office.run("_QSAVE");
        CHECK_FALSE(QFile::exists(second));
    }
    // Changed meanwhile by another program.
    QFile::remove(file);
    REQUIRE(QFile::copy(sample, file));
    {
        QFile changed{file};
        REQUIRE(changed.open(QIODevice::Append));
        changed.write("\0\0\0\0", 4);
    }
    const auto contents = bytesOf(file);
    Office office;
    REQUIRE(office.window.openDrawingFile(file));
    office.run("_QSAVE");
    CHECK(bytesOf(second) == contents);
    CHECK(bytesOf(kept) == bytesOf(sample));
    QSettings{}.remove(key);
}
