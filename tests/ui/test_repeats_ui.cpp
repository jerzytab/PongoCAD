// REPEATS: the window with shapes drawn many times.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <QDialog>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTreeWidget>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;

TEST_CASE("The window of REPEATS turns shapes into blocks", "[ui][repeats]") {
    model::Document document;
    std::vector<model::EntityId> first;
    for (int i = 0; i < 6; ++i) {
        const double x = i * 30.0;
        first.push_back(document.addEntity(geo::LineSegment{{x, 0}, {x + 5, 0}}));
        first.push_back(document.addEntity(geo::LineSegment{{x + 5, 0}, {x + 2, 4}}));
        first.push_back(document.addEntity(geo::Circle{{x + 2, 1}, 1}));
    }
    first.resize(3);
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("signs.pongo"));
    REQUIRE(io::native::saveFile(document, ui::toPath(path)));
    ui::MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    window.resize(1300, 800);
    window.show();
    auto* canvas = window.findChild<ui::CanvasWidget*>();
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    };
    const auto objects = [&] {
        canvas->selectAll();
        const auto count = canvas->selectedEntityIds().size();
        canvas->clearSelection();
        return count;
    };
    if (GENERATE(false, true)) {
        canvas->setSelection(first);
    }
    run("POWTÓRZENIA");
    auto* dialog = window.findChild<QDialog*>(QStringLiteral("repeatsDialog"));
    REQUIRE(dialog != nullptr);
    auto* list = dialog->findChild<QTreeWidget*>();
    REQUIRE(list->topLevelItemCount() == 1);
    CHECK(list->topLevelItem(0)->text(1) == QStringLiteral("3"));
    CHECK(list->topLevelItem(0)->text(2) == QStringLiteral("6"));
    CHECK(objects() == 18);
    list->setCurrentItem(list->topLevelItem(0));
    CHECK(canvas->selectedEntityIds().size() == 18);

    auto* replace = dialog->findChild<QPushButton*>(QStringLiteral("replaceRepeats"));
    list->topLevelItem(0)->setText(0, QStringLiteral("a*b"));
    replace->click();
    CHECK(objects() == 18); // not a name of a block
    list->topLevelItem(0)->setText(0, QStringLiteral("Znak"));
    replace->click();
    CHECK(objects() == 6);
    CHECK_FALSE(dialog->isVisible());
    run("_U");
    CHECK(objects() == 18);
}
