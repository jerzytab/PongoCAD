// FIND: the window beside the drawing.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/FindDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QCoreApplication>
#include <QLabel>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QTreeWidget>

#include <vector>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace ui = pongocad::ui;

TEST_CASE("FIND shows places and replaces them", "[ui][find]") {
    QTemporaryDir folder;
    model::Document document;
    geo::Text text;
    text.content = "Salon";
    document.addEntity(text);
    text.position = {5000, 0};
    document.addEntity(text);
    const auto sheet = document.makeLayout();
    document.setLayouts({sheet});
    document.setCurrentSpace(sheet.id);
    document.addEntity(text);
    document.setCurrentSpace({});
    const auto path = folder.filePath(QStringLiteral("find.pongo"));
    REQUIRE(pongocad::io::native::saveFile(document, ui::toPath(path)));

    ui::MainWindow window;
    window.resize(1200, 800);
    window.show();
    REQUIRE(window.openDrawingFile(path));
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    };
    run("ZNAJDŹ");
    auto* dialog = window.findChild<ui::FindDialog*>();
    REQUIRE(dialog != nullptr);
    CHECK(dialog->isVisible());
    auto* what = dialog->findChild<QLineEdit*>(QStringLiteral("findWhat"));
    auto* with = dialog->findChild<QLineEdit*>(QStringLiteral("replaceWith"));
    auto* list = dialog->findChild<QTreeWidget*>(QStringLiteral("found"));
    const auto press = [&](const char* name) { dialog->findChild<QAbstractButton*>(QLatin1String{name})->click(); };
    auto* canvas = window.findChild<ui::CanvasWidget*>();

    what->setText(QStringLiteral("salon"));
    REQUIRE(list->topLevelItemCount() == 3);
    press("findNext");
    press("findNext");
    REQUIRE(canvas->selectedEntityIds().size() == 1);
    CHECK(canvas->selectedEntityIds()[0] == model::EntityId{2});
    CHECK(canvas->screenToWorld(QPointF(canvas->rect().center())).x > 4900);

    with->setText(QStringLiteral("Mały salon"));
    press("replaceOne"); // and goes on to the third, on the sheet
    CHECK(list->topLevelItemCount() == 3);
    CHECK(list->indexOfTopLevelItem(list->currentItem()) == 2);
    CHECK(list->topLevelItem(1)->text(0) == QString::fromUtf8("Mały salon"));

    run("COFNIJ");
    press("replaceAll"); // the list was of another state
    CHECK(list->topLevelItem(0)->text(0) == QString::fromUtf8("Mały salon"));
    CHECK(dialog->findChild<QLabel*>(QStringLiteral("findSummary"))->text().contains(u'3'));
    what->setText(QStringLiteral("m?ły s*"));
    CHECK(list->topLevelItemCount() == 0);
    press("wildcards");
    CHECK(list->topLevelItemCount() == 3);
    what->setText(QStringLiteral("nic takiego"));
    CHECK(list->topLevelItemCount() == 0);
    press("findNext");
}

TEST_CASE("FIND replaces only in the selected objects", "[ui][find]") {
    QTemporaryDir folder;
    model::Document document;
    geo::Text text;
    text.content = "Salon";
    std::vector<model::EntityId> ids;
    for (int i = 0; i < 4; ++i) {
        text.position = {1000.0 * i, 0};
        ids.push_back(document.addEntity(text));
    }
    const auto path = folder.filePath(QStringLiteral("find.pongo"));
    REQUIRE(pongocad::io::native::saveFile(document, ui::toPath(path)));
    ui::MainWindow window;
    window.resize(1200, 800);
    window.show();
    REQUIRE(window.openDrawingFile(path));
    auto* canvas = window.findChild<ui::CanvasWidget*>();
    const auto select = [&](std::vector<model::EntityId> chosen) {
        canvas->setSelection(chosen);
        canvas->grab(); // that is when it tells about it
        QCoreApplication::processEvents();
    };
    const auto open = [&] {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8("ZNAJDŹ")));
        QCoreApplication::processEvents();
    };
    select({ids[1], ids[2]});
    open();
    auto* dialog = window.findChild<ui::FindDialog*>();
    REQUIRE(dialog != nullptr);
    auto* only = dialog->findChild<QAbstractButton*>(QStringLiteral("onlySelected"));
    auto* list = dialog->findChild<QTreeWidget*>(QStringLiteral("found"));
    const auto press = [&](const char* name) {
        dialog->findChild<QAbstractButton*>(QLatin1String{name})->click();
        canvas->grab();
        QCoreApplication::processEvents();
    };
    dialog->findChild<QLineEdit*>(QStringLiteral("findWhat"))->setText(QStringLiteral("salon"));
    dialog->findChild<QLineEdit*>(QStringLiteral("replaceWith"))->setText(QStringLiteral("Hol"));
    CHECK(list->topLevelItemCount() == 4); // not before it is asked for
    press("findNext"); // selects what it shows
    CHECK(only->text().contains(u'2'));
    only->click();
    REQUIRE(list->topLevelItemCount() == 2);
    press("findNext");
    CHECK(list->topLevelItemCount() == 2);
    select({});
    CHECK(list->topLevelItemCount() == 2);
    select({ids[0], ids[1], ids[2]}); // the user changes their mind
    CHECK(list->topLevelItemCount() == 3);
    press("replaceAll");
    CHECK(list->topLevelItemCount() == 0);
    only->click();
    CHECK(list->topLevelItemCount() == 1);

    only->click();
    dialog->close();
    select({});
    open();
    CHECK_FALSE(only->isChecked());
    CHECK_FALSE(only->isEnabled());
    CHECK(list->topLevelItemCount() == 1);

    select({ids[0]});
    CHECK(only->isEnabled());
    only->click();
    REQUIRE(window.openDrawingFile([&] {
        const auto other = folder.filePath(QStringLiteral("other.pongo"));
        REQUIRE(pongocad::io::native::saveFile(document, ui::toPath(other)));
        return other;
    }()));
    canvas->grab();
    dialog->refresh();
    CHECK_FALSE(only->isChecked());
    CHECK(list->topLevelItemCount() == 4);
}
