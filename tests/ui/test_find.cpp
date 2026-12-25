// FIND: the window beside the drawing.

#include <microcad/io/native/NativeSerializer.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/DocumentFile.hpp>
#include <microcad/ui/FindDialog.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QCoreApplication>
#include <QLabel>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QTreeWidget>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace ui = microcad::ui;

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
    const auto path = folder.filePath(QStringLiteral("find.mcad"));
    REQUIRE(microcad::io::native::saveFile(document, ui::toPath(path)));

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
