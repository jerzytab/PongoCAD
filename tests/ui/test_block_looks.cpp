// Looks of blocks in the main window: the block editor, its window, the grip of
// an insert and the window of INSERT.

#include <pongocad/core/model/Block.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/BlockChoiceDialog.hpp>
#include <pongocad/ui/BlockLooksDialog.hpp>
#include <pongocad/ui/BlockParametersDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/InsertBlockDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>

#include <array>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;
using Catch::Approx;
using pongocad::ui::BlockLooksDialog;
using pongocad::ui::CanvasWidget;
using pongocad::ui::MainWindow;

namespace {

/// A window with a saved drawing: "Okno", 100 long, inserted twice.
struct Session {
    QTemporaryDir folder;
    std::filesystem::path path;
    MainWindow window;
    CanvasWidget* canvas{nullptr};

    Session() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        path = std::filesystem::path{folder.path().toStdU16String()} / "rysunek.pongo";
        model::Document doc;
        model::Entity frame;
        frame.geometry = geo::Polyline::makeRectangle({0, 0}, {100, 20});
        const auto block = model::makeBlock("Okno", {}, {frame});
        doc.addEntity(model::Insert{block, {0, 0}, 1.0, 1.0, {}});
        doc.addEntity(model::Insert{block, {0, 100}, 1.0, 1.0, {}});
        REQUIRE(native::saveFile(doc, path));
        REQUIRE(window.openDrawingFile(QString::fromStdU16String(path.u16string())));
        canvas = window.findChild<CanvasWidget*>();
        REQUIRE(canvas != nullptr);
        canvas->resize(600, 400);
        canvas->zoomExtents();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(
            &window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command))
        );
    }
    void type(std::initializer_list<const char*> inputs) {
        for (const char* text : inputs) {
            INFO(text);
            REQUIRE(canvas->submitToolInput(QString::fromUtf8(text)));
        }
    }
    void click(const geo::Vec2& world) {
        const QPointF at = canvas->worldToScreen(world);
        for (const auto type : {QEvent::MouseMove, QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event{type, at, at, type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
                              type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier};
            QApplication::sendEvent(canvas, &event);
        }
    }
    void press(const char* button) { window.findChild<QPushButton*>(QString::fromLatin1(button))->click(); }
    void choose(const char* action) { window.findChild<QAction*>(QString::fromLatin1(action))->trigger(); }
    /// Opens the window of looks and gives it to `work` before it is accepted.
    template <typename Work>
    void looks(Work work) {
        QTimer::singleShot(0, [work] {
            auto* dialog = qobject_cast<BlockLooksDialog*>(QApplication::activeModalWidget());
            REQUIRE(dialog != nullptr);
            work(*dialog);
            dialog->accept();
        });
        choose("BVSTATE");
    }
    [[nodiscard]] QComboBox& shown() { return *window.findChild<QComboBox*>(QStringLiteral("blockLook")); }
    void show(int at) {
        shown().setCurrentIndex(at);
        emit shown().activated(at);
    }
    [[nodiscard]] model::Document saved() {
        run("ZAPISZ");
        auto loaded = native::loadFile(path);
        REQUIRE(loaded);
        return std::move(*loaded);
    }
};

} // namespace

TEST_CASE("Two looks are drawn in the block editor and chosen on an insert", "[ui][block][looks]") {
    Session s;
    const std::vector chosen{model::EntityId{1}};
    s.canvas->setSelection(chosen);
    s.run("EDYTORBLOKU");
    CHECK(s.shown().isHidden());
    s.looks([](BlockLooksDialog& dialog) {
        dialog.findChild<QLineEdit*>(QStringLiteral("looksName"))->setText(QStringLiteral("Widok"));
        dialog.findChild<QPushButton*>(QStringLiteral("addLook"))->click();
        auto* list = dialog.findChild<QListWidget*>(QStringLiteral("looks"));
        REQUIRE(list->count() == 2);
        list->item(0)->setText(QStringLiteral("Z góry"));
        list->item(1)->setText(QStringLiteral("Z przodu"));
    });
    CHECK_FALSE(s.shown().isHidden());
    REQUIRE(s.shown().count() == 3);
    s.show(2);
    s.run("LINIA");
    s.type({"0,0", "0,200"});
    s.canvas->finishActiveTool();
    CHECK_FALSE(s.canvas->grab().isNull());

    // The rectangle goes from the second look, the line is not in the first.
    const std::vector rectangle{model::EntityId{1}};
    s.canvas->setSelection(rectangle);
    s.choose("BVHIDE");
    CHECK(s.canvas->selectedEntityIds().empty());
    s.canvas->selectAll();
    CHECK(s.canvas->selectedEntityIds().size() == 1);
    s.show(1);
    s.canvas->selectAll();
    REQUIRE(s.canvas->selectedEntityIds().size() == 1);
    CHECK(s.canvas->selectedEntityIds().front() == model::EntityId{1});
    s.choose("BVMODE"); // the others too, faded
    s.canvas->selectAll();
    CHECK(s.canvas->selectedEntityIds().size() == 2);
    CHECK_FALSE(s.canvas->grab().isNull());
    s.press("saveBlockEdit");

    const auto block = s.saved().findBlock("Okno");
    REQUIRE(block->traits.behavior.looks.all.size() == 2);
    REQUIRE(block->entities.size() == 2);
    CHECK(s.saved().entities()[0].boundingBox().height() == Approx(20));

    s.run("ORTO");
    s.canvas->zoomExtents();
    const std::vector first{s.saved().entities()[0].id};
    s.canvas->setSelection(first);
    CHECK_FALSE(s.canvas->grab().isNull());
    s.click(block->traits.behavior.looks.position);
    auto* menu = s.canvas->findChild<QMenu*>(QStringLiteral("blockChoice"));
    REQUIRE(menu != nullptr);
    REQUIRE(menu->actions().size() == 2);
    CHECK(menu->actions()[0]->isChecked());
    CHECK(menu->actions()[1]->text() == QStringLiteral("Z przodu"));
    menu->actions()[1]->trigger();
    menu->close();
    CHECK(s.saved().entities()[0].boundingBox().height() == Approx(200));
    CHECK(s.saved().entities()[1].boundingBox().height() == Approx(20));
    s.run("COFNIJ");
    CHECK(s.saved().entities()[0].boundingBox().height() == Approx(20));
}

TEST_CASE("Undoing the looks brings back all the objects", "[ui][block][looks]") {
    Session s;
    s.run("POKAŻWWYGLĄDZIE"); // says why not
    s.run("WYGLĄDYBLOKU");
    s.run("INNEWYGLĄDY");
    const std::vector chosen{model::EntityId{1}};
    s.canvas->setSelection(chosen);
    s.run("EDYTORBLOKU");
    s.canvas->selectAll();
    s.run("UKRYJWWYGLĄDZIE"); // there are none yet
    s.looks([](BlockLooksDialog&) {});
    CHECK(s.shown().count() == 2);
    s.canvas->selectAll();
    s.run("UKRYJWWYGLĄDZIE");
    s.canvas->selectAll();
    CHECK(s.canvas->selectedEntityIds().empty());
    s.run("COFNIJ");
    s.run("COFNIJ");
    CHECK(s.shown().isHidden());
    s.canvas->selectAll();
    CHECK(s.canvas->selectedEntityIds().size() == 1);
    s.press("discardBlockEdit");
}

TEST_CASE("The window of looks checks the names", "[ui][block][looks]") {
    BlockLooksDialog dialog{{"View", {5, 6}, {{"Top", 1}, {"Front", 2}}}, QStringLiteral("Front")};
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("looks"));
    auto* error = dialog.findChild<QLabel*>(QStringLiteral("looksError"));
    list->item(1)->setText(QStringLiteral("Top"));
    dialog.accept();
    CHECK_FALSE(error->isHidden());
    CHECK(dialog.looks().all.size() == 2);

    list->item(1)->setText(QStringLiteral("Side"));
    list->setCurrentRow(1);
    dialog.findChild<QPushButton*>(QStringLiteral("lookUp"))->click();
    list->setCurrentRow(1);
    dialog.findChild<QPushButton*>(QStringLiteral("removeLook"))->click(); // "Top"
    dialog.findChild<QPushButton*>(QStringLiteral("addLook"))->click();
    dialog.accept();
    CHECK(dialog.result() == QDialog::Accepted);
    const auto& looks = dialog.looks();
    REQUIRE(looks.all.size() == 2);
    CHECK(looks.all[0].name == "Side");
    CHECK(looks.all[0].bit == 2);
    CHECK(looks.all[1].bit == 4); // not that of the deleted one
    CHECK(looks.position.x == Approx(5));
}

TEST_CASE("The window of INSERT offers the looks of the block", "[ui][block][looks]") {
    model::BlockTraits traits;
    traits.behavior.looks = {"View", {}, {{"Top", 1}, {"Front", 2}}};
    model::Entity line;
    line.geometry = geo::LineSegment{{0, 0}, {10, 0}};
    const std::array blocks{model::makeBlock("Door", {}, {line}, traits), model::makeBlock("Plain", {}, {line})};
    pongocad::tools::ToolSettings settings;
    settings.insertBlock = "Door";
    pongocad::ui::InsertBlockDialog dialog{blocks, settings, [](const auto&, const QSize& size) { return QPixmap{size}; }};
    auto* look = dialog.findChild<QComboBox*>(QStringLiteral("insertLook"));
    CHECK_FALSE(look->isHidden());
    CHECK(look->currentText() == QStringLiteral("Top"));
    look->setCurrentIndex(1);
    CHECK(dialog.settings().insertLook == "Front");
    dialog.findChild<QListWidget*>(QStringLiteral("insertBlocks"))->setCurrentRow(1);
    CHECK(look->isHidden());
    CHECK(dialog.settings().insertLook.empty());
}

TEST_CASE("The windows choose the looks a parameter and a list work in", "[ui][block][looks]") {
    model::BlockBehavior behavior;
    behavior.parameters = {{"Width", {0, 0}, {90, 0}}, {"Height", {0, 0}, {0, 200}}};
    {
        pongocad::ui::BlockParametersDialog plain{behavior};
        auto* table = plain.findChild<QTableWidget*>(QStringLiteral("blockParameters"));
        CHECK(table->isColumnHidden(table->columnCount() - 2));
    }
    behavior.looks = {"View", {5, 6}, {{"Top", 1}, {"Front", 2}}};
    behavior.parameters[1].offIn = 1;
    pongocad::ui::BlockParametersDialog dialog{behavior};
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("blockParameters"));
    const int column = table->columnCount() - 2;
    CHECK_FALSE(table->isColumnHidden(column));
    const auto button = [&](int row) { return qobject_cast<QToolButton*>(table->cellWidget(row, column)); };
    CHECK(button(1)->text() == QStringLiteral("Front"));
    const auto before = button(0)->text();
    button(0)->findChildren<QCheckBox*>()[1]->setChecked(false);
    CHECK(button(0)->text() == QStringLiteral("Top"));
    CHECK(before != button(0)->text());
    dialog.accept();
    CHECK(dialog.behavior().parameters[0].offIn == 2);
    CHECK(dialog.behavior().parameters[1].offIn == 1);

    pongocad::ui::BlockChoiceDialog list{behavior};
    list.findChild<QToolButton*>(QStringLiteral("choiceLooks"))->findChildren<QCheckBox*>()[0]->setChecked(false);
    list.accept();
    REQUIRE(list.behavior().choices.size() == 1);
    CHECK(list.behavior().choices[0].offIn == 1);
}

TEST_CASE("Clicking the mark of a list in the block editor moves its grip", "[ui][block][looks]") {
    Session s;
    const std::vector chosen{model::EntityId{1}};
    s.canvas->setSelection(chosen);
    s.run("EDYTORBLOKU");
    s.looks([](BlockLooksDialog&) {});
    s.canvas->zoomExtents();
    s.click({50, 30}); // over the rectangle of 100 by 20
    s.type({"20,15"}); // from where it was
    s.press("saveBlockEdit");
    CHECK(s.saved().findBlock("Okno")->traits.behavior.looks.position.distanceTo({70, 45}) < 1e-6);
}
