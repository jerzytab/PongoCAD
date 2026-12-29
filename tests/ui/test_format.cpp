// The windows of the Format menu.

#include <pongocad/core/geometry/Annotation.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CurrentColorDialog.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/EntityPainter.hpp>
#include <pongocad/ui/LeaderStyleDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/PointStyleDialog.hpp>
#include <pongocad/ui/RenameDialog.hpp>
#include <pongocad/ui/ScaleListDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPainter>
#include <QPushButton>
#include <QTemporaryDir>
#include <QToolButton>

#include <algorithm>
#include <array>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace commands = pongocad::core::commands;
using namespace pongocad::ui;

namespace {

template <typename Widget>
Widget& in(const QWidget& window, const char* name) {
    auto* found = window.findChild<Widget*>(QLatin1String{name});
    INFO(name);
    REQUIRE(found != nullptr);
    return *found;
}

/// Pixels painted in a picture of 60 x 60 with the mark in the middle.
QImage pictureOf(const model::PointStyle& style) {
    QImage picture{60, 60, QImage::Format_RGB32};
    picture.fill(Qt::white);
    QPainter painter{&picture};
    painter.setPen(QPen{Qt::black, 1.0});
    drawPointMark(painter, {30.0, 30.0}, 10.0, style);
    return picture;
}

bool isInk(const QImage& picture, int x, int y) {
    bool ink = false;
    for (const int dx : {-1, 0, 1}) {
        for (const int dy : {-1, 0, 1}) {
            ink = ink || picture.pixelColor(x + dx, y + dy) != QColor{Qt::white};
        }
    }
    return ink;
}

} // namespace

TEST_CASE("Nothing in the Format menu is greyed out", "[ui][format][menu]") {
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("format.pongo"));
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
    check(window.findChild<QMenuBar*>()->actions()[4]->menu(), check);
}

TEST_CASE("The current color may be any", "[ui][format]") {
    CurrentColorDialog dialog{model::ColorRgb::fromByLayer()};
    auto& list = in<QListWidget>(dialog, "currentColors");
    CHECK(list.count() == 9);
    CHECK(dialog.color().byLayer);
    list.setCurrentRow(1);
    CHECK(dialog.color().byBlock);

    const auto pick = [&](const QColor& color) {
        dialog.ask = [color](const QColor&) { return color; };
        in<QPushButton>(dialog, "otherColor").click();
    };
    pick({12, 34, 56});
    CHECK(list.count() == 10);
    CHECK(dialog.color() == model::ColorRgb{12, 34, 56});
    pick({65, 43, 21}); // takes its place
    CHECK(list.count() == 10);
    CHECK(dialog.color() == model::ColorRgb{65, 43, 21});
    pick({}); // given up
    CHECK(dialog.color() == model::ColorRgb{65, 43, 21});
    CHECK(CurrentColorDialog{model::ColorRgb{1, 2, 3}}.color() == model::ColorRgb{1, 2, 3});
}

TEST_CASE("Point marks and their sizes", "[ui][format]") {
    using Style = model::PointStyle;
    const auto cross = pictureOf({Style::kCross, 0.0});
    CHECK(isInk(cross, 24, 24));
    CHECK_FALSE(isInk(cross, 30, 22));
    const auto plus = pictureOf({Style::kPlus, 0.0});
    CHECK(isInk(plus, 30, 22));
    CHECK_FALSE(isInk(plus, 24, 24));
    const auto framed = pictureOf({Style::kDot + Style::kCircle + Style::kSquare, 0.0});
    CHECK(isInk(framed, 30, 30));
    CHECK(isInk(framed, 20, 20));
    CHECK(isInk(framed, 37, 23));
    CHECK_FALSE(isInk(framed, 25, 30));
    CHECK_FALSE(isInk(pictureOf({Style::kNothing, 0.0}), 30, 30));

    const std::array<Style, 3> styles{{{}, {Style::kPlus + Style::kCircle, 12.5}, {Style::kTick, -5.0}}};
    for (const auto& style : styles) {
        CHECK(PointStyleDialog{style}.style() == style);
    }
    PointStyleDialog dialog{{}};
    CHECK_FALSE(in<QDoubleSpinBox>(dialog, "pointSize").isEnabled());
    in<QToolButton>(dialog, "pointMode98").click();
    in<QComboBox>(dialog, "pointUnit").setCurrentIndex(2);
    in<QDoubleSpinBox>(dialog, "pointSize").setValue(20.0);
    CHECK(dialog.style() == Style{98, 20.0});
}

TEST_CASE("Own scales are added to the list and removed", "[ui][format]") {
    ScaleListDialog dialog{{1.0, 0.01}};
    auto& list = in<QListWidget>(dialog, "scaleList");
    const auto add = [&](double scale) {
        dialog.ask = [scale] { return std::optional{scale}; };
        in<QPushButton>(dialog, "scaleAdd").click();
    };
    add(1.0 / 75.0);
    REQUIRE(list.count() == 3);
    CHECK(list.currentItem()->text() == QStringLiteral("1:75"));
    CHECK(list.currentRow() == 1);
    add(0.01); // is there already
    CHECK(list.count() == 3);
    auto& remove = in<QPushButton>(dialog, "scaleRemove");
    remove.click();
    remove.click();
    CHECK(dialog.scales() == std::vector{1.0});
    CHECK_FALSE(remove.isEnabled());
    in<QPushButton>(dialog, "scaleReset").click();
    CHECK(dialog.scales() == model::Document{}.scales());
}

TEST_CASE("The window of names renames at once", "[ui][format][rename]") {
    model::Document doc;
    commands::UndoStack undo;
    doc.addLayer("Sciany", model::ColorRgb{255, 0, 0});
    doc.addLayer("Okna", model::ColorRgb{255, 0, 0});
    RenameDialog dialog{doc, [&](auto change) { undo.executeAndPush(std::move(change), doc); }};
    auto& kinds = in<QListWidget>(dialog, "renameKinds");
    auto& names = in<QListWidget>(dialog, "renameNames");
    auto& name = in<QLineEdit>(dialog, "renameNew");
    auto& apply = in<QPushButton>(dialog, "renameApply");
    CHECK(kinds.count() == 12);
    CHECK(names.count() == 0); // no blocks
    CHECK_FALSE(apply.isEnabled());

    kinds.setCurrentRow(1);
    const auto found = names.findItems(QStringLiteral("Sciany"), Qt::MatchExactly);
    REQUIRE(found.size() == 1);
    names.setCurrentItem(found.front());
    name.setText(QStringLiteral("okna"));
    apply.click();
    CHECK_FALSE(undo.canUndo());
    CHECK_FALSE(in<QLabel>(dialog, "renameMessage").text().isEmpty());
    name.setText(QStringLiteral(" Mury "));
    apply.click();
    CHECK(undo.canUndo());
    CHECK(doc.findLayerByName("Mury") != nullptr);
    CHECK(names.currentItem()->text() == QStringLiteral("Mury"));
}

TEST_CASE("Leader styles are made in their window", "[ui][format][styles]") {
    model::Document doc;
    geo::Leader leader;
    leader.points = {{0, 0}, {10, 10}};
    leader.style = doc.currentLeaderStyle();
    const auto id = doc.addEntity(leader);
    LeaderStyleDialog dialog{doc};
    CHECK_FALSE(dialog.removeStyle()); // the only one
    REQUIRE(dialog.addStyle(QStringLiteral("Drobny")));
    CHECK_FALSE(dialog.addStyle(QStringLiteral("drobny")));
    in<QDoubleSpinBox>(dialog, "leaderTextHeight").setValue(1.8);
    in<QDoubleSpinBox>(dialog, "leaderArrowSize").setValue(0.0);
    const auto& made = dialog.styles().styles.at(1);
    CHECK(made.name == "Drobny");
    CHECK(made.textHeight == 1.8);
    CHECK(made.arrowSize == 0.0);
    CHECK(dialog.styles().current == 1);

    in<QComboBox>(dialog, "leaderStyle").setCurrentIndex(0);
    CHECK_FALSE(dialog.removeStyle()); // used
    REQUIRE(dialog.renameStyle(QStringLiteral("Opisy")));
    doc.setLeaderStyles(dialog.styles(), dialog.renames());
    CHECK(std::get<geo::Leader>(doc.findEntity(id)->geometry).style.name == "Opisy");
    CHECK(doc.leaderStyles().styles.size() == 2);
}
