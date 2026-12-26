// The Tools menu and the window of data extraction.

#include <pongocad/core/model/Block.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/DataExtractionDialog.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QCheckBox>
#include <QComboBox>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>

#include <array>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using namespace pongocad::ui;

TEST_CASE("Nothing in the Tools menu is greyed out", "[ui][tools][menu]") {
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("tools.pongo"));
    REQUIRE(pongocad::io::native::saveFile({}, toPath(path)));
    MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    const auto check = [](const QMenu* menu, const auto& self) -> void {
        for (const auto* action : menu->actions()) {
            INFO(action->text().toStdString());
            CHECK((action->isSeparator() || action->isEnabled()));
            if (action->menu() != nullptr) {
                self(action->menu(), self);
            }
        }
    };
    check(window.findChild<QMenuBar*>()->actions()[5]->menu(), check);
}

TEST_CASE("The window of data extraction shows the list it will insert", "[ui][tools][data]") {
    model::Entity part;
    part.geometry = geo::Circle{{0, 0}, 1};
    const auto block = model::makeBlock("Okno", {}, {part});
    model::Document doc;
    const auto first = doc.addEntity(model::Insert{.block = block});
    doc.addEntity(model::Insert{.block = block});
    doc.addEntity(geo::LineSegment{{0, 0}, {2500, 0}});

    const std::array selection{first};
    DataExtractionDialog dialog{doc, selection};
    const auto* preview = dialog.findChild<QTableWidget*>(QStringLiteral("dataPreview"));
    auto* selected = dialog.findChild<QCheckBox*>(QStringLiteral("dataSelected"));
    REQUIRE((preview != nullptr && selected != nullptr));
    REQUIRE(preview->rowCount() == 1);
    CHECK(preview->item(0, 1)->text() == QStringLiteral("1"));
    selected->setChecked(false);
    CHECK(preview->item(0, 1)->text() == QStringLiteral("2"));
    const auto table = dialog.table(2.5);
    CHECK(table.rows.size() == 3);
    CHECK(table.cell(2, 0) == "Okno");

    dialog.findChild<QComboBox*>(QStringLiteral("dataKind"))->setCurrentIndex(1);
    REQUIRE(preview->rowCount() == 1);
    CHECK(preview->item(0, 1)->text() == QStringLiteral("Linia"));
    CHECK(preview->item(0, 3)->text() == QStringLiteral("2,5")); // millimetres to metres
    CHECK(dialog.csv().contains(";2,5;"));

    const model::Document empty;
    const DataExtractionDialog nothing{empty, {}};
    CHECK_FALSE(nothing.findChild<QPushButton*>(QStringLiteral("dataInsert"))->isEnabled());
}
