// The coordinate system of the drawing: choosing it, and moving the drawing to another one.

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CoordinateSystemDialog.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>

#include <algorithm>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;
using Purpose = CoordinateSystemDialog::Purpose;

namespace {

constexpr int kMillimetres = 4;
constexpr int kMetres = 6;
const model::CoordinateSystem k2000{"EPSG:2178", ""};
const geo::Vec2 kWarsaw{7500683.2023, 5788489.8425};

void search(const CoordinateSystemDialog& dialog, const char* text) {
    dialog.findChild<QLineEdit*>(QStringLiteral("systemSearch"))->setText(QString::fromUtf8(text));
}

int shownRows(const CoordinateSystemDialog& dialog) {
    const auto* list = dialog.findChild<QTreeWidget*>(QStringLiteral("systems"));
    int out = 0;
    for (int i = 0; i < list->topLevelItemCount(); ++i) {
        out += list->topLevelItem(i)->isHidden() ? 0 : 1;
    }
    return out;
}

QString note(const CoordinateSystemDialog& dialog) {
    return dialog.findChild<QLabel*>(QStringLiteral("systemNote"))->text();
}

/// Chooses in the next window that opens.
void choose(const char* text) {
    QTimer::singleShot(0, [text] {
        auto* dialog = qobject_cast<CoordinateSystemDialog*>(QApplication::activeModalWidget());
        REQUIRE(dialog != nullptr);
        search(*dialog, text);
        dialog->accept();
    });
}

} // namespace

TEST_CASE("A coordinate system is found by its name, number and country", "[ui][map]") {
    CoordinateSystemDialog dialog{Purpose::Tell, {}, kMetres, kWarsaw};
    CHECK_FALSE(dialog.system().isSet());
    search(dialog, "2180");
    CHECK(dialog.system().code == "EPSG:2180");
    search(dialog, "pl-2000 7");
    CHECK(dialog.system().code == "EPSG:2178");
    CHECK(dialog.system().name == "ETRS89-POL [PL-ETRF2000] / CS2000/21");
    search(dialog, "germany utm");
    CHECK(shownRows(dialog) > 1);
    search(dialog, "no such thing");
    CHECK(shownRows(dialog) == 0);
    CHECK_FALSE(dialog.system().isSet());
}

TEST_CASE("The window warns of a wrong unit or zone", "[ui][map]") {
    CoordinateSystemDialog dialog{Purpose::Tell, k2000, kMetres, kWarsaw};
    CHECK(dialog.system().code == "EPSG:2178"); // the present one is chosen
    const auto good = note(dialog);
    auto* unit = dialog.findChild<QComboBox*>(QStringLiteral("mapUnit"));
    unit->setCurrentIndex(unit->findData(kMillimetres));
    CHECK(note(dialog) != good);
    unit->setCurrentIndex(unit->findData(kMetres));
    CHECK(note(dialog) == good);
    search(dialog, "2177");
    CHECK(note(dialog) != good);
}

TEST_CASE("The drawing is told its system and moved to another", "[ui][map]") {
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("map.pongo"));
    model::Document doc;
    const auto line = doc.addEntity(geo::LineSegment{kWarsaw, kWarsaw + geo::Vec2{100, 0}});
    REQUIRE(io::native::saveFile(doc, toPath(path)));
    MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    };
    const auto saved = [&] {
        run("_QSAVE");
        auto read = io::native::loadFile(toPath(path));
        REQUIRE(read);
        return *std::move(read);
    };
    const auto start = [&](const model::Document& now) { return std::get<geo::LineSegment>(now.findEntity(line)->geometry).start; };

    choose("2178");
    run("_MAPSYSTEM");
    auto now = saved();
    CHECK(now.coordinateSystem().code == "EPSG:2178");
    CHECK(now.units().insertUnit == kMetres);
    CHECK(start(now).distanceTo(kWarsaw) == 0.0);

    choose("2180");
    run("_MAPCONVERT");
    now = saved();
    CHECK(now.coordinateSystem().code == "EPSG:2180");
    CHECK(start(now).distanceTo({637231.0903, 486786.3937}) < 0.001);

    run("_U");
    now = saved();
    CHECK(now.coordinateSystem().code == "EPSG:2178");
    CHECK(start(now).distanceTo(kWarsaw) == 0.0);
    run("_U"); // the system and the unit together
    now = saved();
    CHECK_FALSE(now.coordinateSystem().isSet());
    CHECK(now.units().insertUnit == kMillimetres);
}

TEST_CASE("Nothing in the Map menu is greyed out", "[ui][map][menu]") {
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("menu.pongo"));
    REQUIRE(io::native::saveFile({}, toPath(path)));
    MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    const auto bars = window.findChildren<QMenuBar*>();
    REQUIRE(bars.size() == 1);
    const auto menus = bars.front()->actions();
    const auto map = std::ranges::find(menus, QStringLiteral("M&apa"), &QAction::text);
    const bool found = map != menus.end();
    REQUIRE(found);
    REQUIRE((*map)->menu()->actions().size() == 2);
    for (const auto* action : (*map)->menu()->actions()) {
        CHECK(action->isEnabled());
    }
}
