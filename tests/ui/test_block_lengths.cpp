// Lengths of blocks in the main window: the block editor, the window with
// limits, and the grips of inserts.

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/BlockChoiceDialog.hpp>
#include <pongocad/ui/BlockParametersDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QShortcut>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;
using Catch::Approx;
using pongocad::ui::BlockParametersDialog;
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
    [[nodiscard]] model::Document saved() {
        run("ZAPISZ");
        auto loaded = native::loadFile(path);
        REQUIRE(loaded);
        return std::move(*loaded);
    }
    [[nodiscard]] double widthOf(std::size_t index) {
        return saved().entities()[index].boundingBox().width();
    }
};

} // namespace

TEST_CASE("A length added in the block editor is pulled on one insert", "[ui][block][lengths]") {
    Session s;
    const std::vector chosen{model::EntityId{1}};
    s.canvas->setSelection(chosen);
    s.run("EDYTORBLOKU");
    s.choose("addLength");
    s.type({"0,0", "100,0", "Szerokość"});
    s.choose("addStretch");
    s.type({"90,-5", "110,25"});
    s.canvas->finishActiveTool(); // Enter: all of the change
    s.press("saveBlockEdit");

    const auto block = s.saved().findBlock("Okno");
    REQUIRE(block->traits.behavior.parameters.size() == 1);
    CHECK(block->traits.behavior.parameters[0].name == "Szerokość");
    CHECK(block->traits.behavior.parameters[0].actions.size() == 1);

    s.run("ORTO"); // the pointer goes level
    s.canvas->zoomExtents();
    const auto inserts = s.saved().entities();
    const std::vector first{inserts[0].id};
    s.canvas->setSelection(first);
    CHECK_FALSE(s.canvas->grab().isNull());
    s.click({100, 0});
    CHECK_FALSE(s.canvas->grab().isNull()); // with the length by the pointer
    s.click({60, 0});
    CHECK(s.widthOf(0) == Approx(60).margin(1.0));
    CHECK(s.widthOf(1) == Approx(100));

    s.run("COFNIJ");
    CHECK(s.widthOf(0) == Approx(100));
}

TEST_CASE("The window of lengths takes limits and sizes", "[ui][block][lengths]") {
    model::BlockParameter width{"Szerokość", {0, 0}, {100, 0}};
    width.actions = {{{{90, -5}, {110, 25}}, 1.0, false}, {{{-5, -5}, {5, 25}}, 1.0, false}};
    model::BlockParameter height{"Wysokość", {0, 0}, {0, 20}};
    BlockParametersDialog dialog{{{width, height}}};
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("blockParameters"));
    auto* error = dialog.findChild<QLabel*>(QStringLiteral("blockParametersError"));
    REQUIRE(table->rowCount() == 2);

    table->item(0, 4)->setText(QStringLiteral("dużo"));
    dialog.accept();
    CHECK(dialog.result() != QDialog::Accepted);
    CHECK_FALSE(error->text().isEmpty());

    table->item(0, 4)->setText(QStringLiteral("50,5"));
    table->item(0, 5)->setText(QStringLiteral("40"));
    dialog.accept();
    CHECK(dialog.result() != QDialog::Accepted); // more than the most

    table->item(0, 5)->setText(QStringLiteral("400"));
    table->item(0, 7)->setText(QStringLiteral("120; 80"));
    table->cellWidget(0, 8)->findChild<QCheckBox*>()->setChecked(true);
    table->selectRow(1);
    dialog.findChild<QPushButton*>(QStringLiteral("removeParameter"))->click();
    REQUIRE(table->rowCount() == 1);
    dialog.accept();
    REQUIRE(dialog.result() == QDialog::Accepted);
    const auto& read = dialog.behavior().parameters;
    REQUIRE(read.size() == 1);
    CHECK(read[0].least == Approx(50.5));
    CHECK(read[0].most == Approx(400));
    CHECK(read[0].sizes == std::vector{80.0, 120.0});
    CHECK(read[0].bothWays);
    CHECK_FALSE(read[0].actions[0].atStart);
    CHECK(read[0].actions[1].atStart); // the frame at the other end
}

TEST_CASE("Commands of lengths need the block editor", "[ui][block][lengths]") {
    Session s;
    s.run("DŁUGOŚCIBLOKU"); // no window that would wait here
    s.run("DŁUGOŚĆBLOKU");
    s.canvas->cancelActiveTool();
    CHECK_FALSE(s.window.isWindowModified());

    const std::vector chosen{model::EntityId{1}};
    s.canvas->setSelection(chosen);
    s.run("EDYTORBLOKU");
    s.run("DŁUGOŚCIBLOKU"); // still nothing to show
    s.run("DŁUGOŚĆBLOKU");
    s.type({"0,0", "100,0"});
    s.canvas->finishActiveTool(); // Enter: the offered name
    QTimer::singleShot(0, [] {
        auto* dialog = qobject_cast<BlockParametersDialog*>(QApplication::activeModalWidget());
        REQUIRE(dialog != nullptr);
        dialog->findChild<QTableWidget*>(QStringLiteral("blockParameters"))->item(0, 6)->setText(QStringLiteral("10"));
        dialog->accept();
    });
    s.run("DŁUGOŚCIBLOKU");
    s.press("saveBlockEdit");
    const auto lengths = s.saved().findBlock("Okno")->traits.behavior.parameters;
    REQUIRE(lengths.size() == 1);
    CHECK(lengths[0].step == Approx(10));
}

TEST_CASE("One click mirrors an insert and a menu sets its size", "[ui][block][lengths]") {
    Session s;
    const std::vector chosen{model::EntityId{1}};
    s.canvas->setSelection(chosen);
    s.run("EDYTORBLOKU");
    s.choose("addLength");
    s.type({"0,0", "100,0", "Szerokość"});
    s.choose("addStretch");
    s.type({"90,-5", "110,25"});
    s.canvas->finishActiveTool();
    s.choose("addFlip");
    s.type({"30,0", "0,20"}); // counted from the first
    s.canvas->finishActiveTool(); // the whole block
    s.type({"Strona"});
    CHECK_FALSE(s.canvas->grab().isNull());
    QTimer::singleShot(0, [] {
        auto* dialog = qobject_cast<pongocad::ui::BlockChoiceDialog*>(QApplication::activeModalWidget());
        REQUIRE(dialog != nullptr);
        dialog->findChild<QPushButton*>(QStringLiteral("addChoiceRow"))->click();
        dialog->findChild<QTableWidget*>(QStringLiteral("choiceRows"))->item(1, 1)->setText(QStringLiteral("60"));
        dialog->accept();
    });
    s.run("LISTAROZMIARÓW");
    s.press("saveBlockEdit");

    s.run("ORTO");
    s.canvas->zoomExtents();
    const std::vector first{s.saved().entities()[0].id};
    s.canvas->setSelection(first);
    const double left = s.saved().entities()[0].boundingBox().min.x;
    CHECK_FALSE(s.canvas->grab().isNull());
    s.click({30, 0});
    CHECK(s.saved().entities()[0].boundingBox().min.x == Approx(left - 40)); // mirrored about x = 30
    s.click({30, 0});
    CHECK(s.saved().entities()[0].boundingBox().min.x == Approx(left));

    s.click({50, 0}); // the list, in the middle of the length
    auto* menu = s.canvas->findChild<QMenu*>(QStringLiteral("blockChoice"));
    REQUIRE(menu != nullptr);
    REQUIRE(menu->actions().size() == 2);
    CHECK(menu->actions()[0]->isChecked());
    CHECK(menu->actions()[1]->text() == QStringLiteral("60"));
    menu->actions()[1]->trigger();
    menu->close();
    CHECK(s.widthOf(0) == Approx(60));
    s.run("COFNIJ");
    CHECK(s.widthOf(0) == Approx(100));
}

TEST_CASE("The window of parameters keeps lists in step with names", "[ui][block][lengths]") {
    model::BlockParameter width{"Width", {0, 0}, {100, 0}};
    model::BlockParameter turn{"Turn", {0, 0}, {0, 90}};
    turn.kind = model::BlockParameterKind::Turn;
    model::BlockBehavior behavior{{width, turn}, {{"Size", {}, {"Width"}, {{"100", {100}}}}}};
    BlockParametersDialog dialog{behavior};
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("blockParameters"));
    CHECK(table->cellWidget(1, 8) == nullptr);
    table->item(0, 0)->setText(QStringLiteral("Size")); // taken by the list
    dialog.accept();
    CHECK(dialog.result() != QDialog::Accepted);
    table->item(0, 0)->setText(QStringLiteral("Breadth"));
    table->item(1, 4)->setText(QStringLiteral("-90"));
    dialog.accept();
    CHECK(dialog.result() != QDialog::Accepted); // a turn needs both limits
    table->item(1, 5)->setText(QStringLiteral("0"));
    dialog.accept();
    REQUIRE(dialog.result() == QDialog::Accepted);
    CHECK(dialog.behavior().choices.at(0).parameters.at(0) == "Breadth");
    CHECK(dialog.behavior().parameters[1].least == Approx(-1.5707963));
}

TEST_CASE("The window of a list checks the sizes", "[ui][block][lengths]") {
    model::BlockParameter width{"Width", {0, 0}, {100, 0}};
    width.most = 200;
    const model::BlockParameter height{"Height", {0, 0}, {0, 50}};
    pongocad::ui::BlockChoiceDialog dialog{{{width, height}, {}}};
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("choiceRows"));
    REQUIRE(table->rowCount() == 1);
    table->item(0, 1)->setText(QStringLiteral("300"));
    dialog.accept();
    CHECK(dialog.result() != QDialog::Accepted); // more than the width allows
    table->item(0, 1)->setText(QStringLiteral("90"));
    dialog.accept();
    REQUIRE(dialog.result() == QDialog::Accepted);
    const auto& list = dialog.behavior().choices.at(0);
    CHECK(list.rows.at(0).name == "90 × 50");
    CHECK(list.position.distanceTo({50, 0}) < 1e-9);
}

TEST_CASE("The window of a table has angles, sides, looks and descriptions", "[ui][block][lengths]") {
    const model::BlockParameter width{"Width", {0, 0}, {100, 0}};
    model::BlockParameter turn{"Turn", {0, 0}, {0, 100}};
    turn.kind = model::BlockParameterKind::Turn;
    model::BlockParameter side{"Side", {0, 0}, {0, 100}};
    side.kind = model::BlockParameterKind::Flip;
    model::BlockBehavior behavior{{width, turn, side}, {}, {"Look", {}, {{"Plan", 1}, {"Front", 2}}}};
    pongocad::ui::BlockChoiceDialog dialog{behavior};
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("choiceRows"));
    CHECK(table->isColumnHidden(2)); // only lengths at first
    for (auto* box : dialog.findChildren<QCheckBox*>()) {
        box->setChecked(true);
    }
    auto* texts = dialog.findChild<QLineEdit*>(QStringLiteral("choiceTexts"));
    texts->setText(QStringLiteral("Part number, Weight"));
    emit texts->editingFinished();
    REQUIRE(table->columnCount() == 7);
    table->setCurrentCell(0, 0);
    const auto yes = qobject_cast<QComboBox*>(table->cellWidget(0, 3))->itemText(1);
    QApplication::clipboard()->setText(QStringLiteral("A\t80\t30\t\t\t100-A\t5\nB\t120,5\t-45\t%1\tFront\t100-B\t7\n").arg(yes));
    for (auto* shortcut : table->findChildren<QShortcut*>()) {
        emit shortcut->activated();
    }
    REQUIRE(table->rowCount() == 2);
    texts->setText(QStringLiteral("Weight")); // the other column goes
    dialog.accept();
    REQUIRE(dialog.result() == QDialog::Accepted);
    const auto& made = dialog.behavior().choices.at(0);
    CHECK(made.texts == std::vector<std::string>{"Weight"});
    REQUIRE(made.rows.size() == 2);
    CHECK(made.rows[0].look == 0);
    CHECK(made.rows[1].look == 2);
    CHECK(made.rows[1].texts == std::vector<std::string>{"7"});
    CHECK(made.rows[1].values[0] == Approx(120.5));
    CHECK(made.rows[1].values[1] == Approx(-0.7853982));
    CHECK(made.rows[1].values[2] == 1.0);

    pongocad::ui::BlockChoiceDialog again{dialog.behavior()};
    again.accept();
    CHECK(again.behavior() == dialog.behavior());
}

TEST_CASE("A block aligned in the editor turns to a line by its grip", "[ui][block][lengths]") {
    Session s;
    s.canvas->setSelection(std::vector{model::EntityId{1}});
    s.run("EDYTORBLOKU");
    s.choose("addAlignment");
    s.type({"0,0", "50,0"});
    s.press("saveBlockEdit");
    REQUIRE(s.saved().findBlock("Okno")->traits.behavior.alignment);

    s.run("LINIA");
    s.type({"300,0", "@0,300"});
    s.canvas->finishActiveTool();
    s.canvas->zoomExtents();
    s.canvas->setSelection(std::vector{model::EntityId{1}});
    s.click({0, 0});
    s.click({302, 100});
    const auto doc = s.saved();
    const auto& insert = std::get<model::Insert>(doc.entities()[0].geometry);
    CHECK(insert.position.distanceTo({300, 100}) < 3.0);
    CHECK(insert.position.x == Approx(300));
    CHECK(insert.toDrawing({100, 0}).x == Approx(300));
}

TEST_CASE("The window of parameters removes the alignment", "[ui][block][lengths]") {
    model::BlockBehavior behavior;
    behavior.alignment = model::BlockAlignment{};
    BlockParametersDialog dialog{behavior};
    dialog.findChild<QCheckBox*>(QStringLiteral("aligns"))->setChecked(false);
    dialog.accept();
    REQUIRE(dialog.result() == QDialog::Accepted);
    CHECK(dialog.behavior().empty());
}

TEST_CASE("The corner of a block changes its width and height", "[ui][block][lengths]") {
    Session s;
    s.canvas->setSelection(std::vector{model::EntityId{1}});
    s.run("EDYTORBLOKU");
    s.run("PARAMETRBLOKU");
    s.type({"X", "0,0", "100,20", "Szer", "Wys"});
    s.run("DZIAŁANIEBLOKU");
    s.type({"60,12", "90,-5", "105,25", "1"});
    s.press("saveBlockEdit");
    REQUIRE(s.saved().findBlock("Okno")->traits.behavior.partnerOf(0) == 1U);

    s.canvas->zoomExtents();
    s.canvas->setSelection(std::vector{model::EntityId{1}});
    s.click({100, 20});
    s.click({150, 60});
    const auto doc = s.saved();
    const auto& insert = std::get<model::Insert>(doc.entities()[0].geometry);
    CHECK(model::lengthOf(*insert.block, 0) == Approx(150).margin(2));
    CHECK(model::lengthOf(*insert.block, 1) == Approx(60).margin(2));
}

TEST_CASE("The window of parameters keeps two values with one grip alike", "[ui][block][lengths]") {
    model::BlockBehavior behavior;
    behavior.parameters = {{"Width", {0, 0}, {100, 0}}, {"Height", {0, 0}, {0, 50}}};
    behavior.parameters[0].joined = true;
    BlockParametersDialog dialog{behavior};
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("blockParameters"));
    const auto boxes = table->findChildren<QCheckBox*>();
    REQUIRE(boxes.size() == 2);
    boxes[1]->setChecked(true); // grows both ways
    dialog.accept();
    REQUIRE(dialog.result() == QDialog::Accepted);
    CHECK(dialog.behavior().parameters[0].bothWays);
    CHECK(dialog.behavior().parameters[1].bothWays);
    CHECK(dialog.behavior().partnerOf(0) == 1U);
}

TEST_CASE("Constraints added in the block editor shape each insert", "[ui][block][lengths][constraints]") {
    Session s;
    s.canvas->setSelection(std::vector{model::EntityId{1}});
    s.run("EDYTORBLOKU");
    s.canvas->setSelection(std::vector{model::EntityId{1}});
    s.choose("tieAll");
    s.canvas->setSelection(std::vector<model::EntityId>{});
    s.choose("sizeAligned");
    s.click({40, 0}); // the lower side
    s.type({"120", "Szer"});
    s.choose("sizeAligned");
    s.click({0, 11});
    s.canvas->finishActiveTool(); // as drawn
    s.type({"Wys"});
    CHECK_FALSE(s.canvas->grab().isNull()); // with the signs and the dimensions
    s.press("saveBlockEdit");

    const auto doc = s.saved();
    const auto block = doc.findBlock("Okno");
    REQUIRE(block->traits.behavior.parameters.size() == 2);
    CHECK(block->traits.behavior.constraints.size() == 4);
    CHECK(model::lengthOf(*block, 0) == Approx(120));
    CHECK(s.widthOf(0) == Approx(120));

    s.canvas->zoomExtents();
    s.canvas->setSelection(std::vector{model::EntityId{1}});
    s.run("ORTO");
    s.click({120, 0});
    s.click({60, 0});
    CHECK(s.widthOf(0) == Approx(60).margin(1.0));
    CHECK(s.widthOf(1) == Approx(120));
}

TEST_CASE("The window of parameters changes a measured value", "[ui][block][lengths][constraints]") {
    model::BlockParameter width{"Szer", {0, 0}, {100, 0}};
    width.measure = model::BlockMeasure{model::MeasureKind::Distance, {{model::EntityId{1}, 0, model::ConstraintSpot::Start}, {model::EntityId{1}, 0, model::ConstraintSpot::End}}};
    model::BlockParameter slope{"Skos", {0, 0}, {100, 0}};
    slope.kind = model::BlockParameterKind::Turn;
    slope.measure = model::BlockMeasure{model::MeasureKind::Angle, {{model::EntityId{1}}, {model::EntityId{2}}}, 0.5};
    BlockParametersDialog same{{{width, slope}}};
    same.accept();
    CHECK(same.values().empty());

    BlockParametersDialog dialog{{{width, slope}}};
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("blockParameters"));
    CHECK(table->cellWidget(0, 8) == nullptr); // it does not grow both ways
    table->item(1, 2)->setText(QStringLiteral("200"));
    dialog.accept();
    CHECK(dialog.result() != QDialog::Accepted);
    table->item(1, 2)->setText(QStringLiteral("30"));
    dialog.accept();
    REQUIRE(dialog.result() == QDialog::Accepted);
    REQUIRE(dialog.values().size() == 2);
    CHECK(dialog.values()[0].x == Approx(100));
    CHECK(dialog.values()[1].x == Approx(0.5235987756));
}

TEST_CASE("The window of parameters counts formulas and variables", "[ui][block][lengths][formulas]") {
    const auto measured = [](std::string name, double length) {
        model::BlockParameter p{std::move(name), {0, 0}, {length, 0}};
        p.measure = model::BlockMeasure{model::MeasureKind::Distance, {{model::EntityId{1}, 0, model::ConstraintSpot::Start}, {model::EntityId{1}, 0, model::ConstraintSpot::End}}};
        return p;
    };
    BlockParametersDialog dialog{{{measured("Szer", 100), measured("Grub", 8)}}};
    constexpr int kDrawn = 2;
    constexpr int kFormula = 3;
    constexpr int kLeast = 4;
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("blockParameters"));
    auto* variables = dialog.findChild<QTableWidget*>(QStringLiteral("blockVariables"));
    REQUIRE(variables != nullptr);
    table->item(1, kLeast)->setText(QStringLiteral("5"));
    table->item(1, kFormula)->setText(QStringLiteral("Szer / 10"));
    CHECK(table->item(1, kDrawn)->text() == "10");
    CHECK_FALSE(table->item(1, kDrawn)->flags().testFlag(Qt::ItemIsEditable));
    CHECK(table->item(1, kLeast)->text().isEmpty());
    table->item(0, kDrawn)->setText(QStringLiteral("200"));
    CHECK(table->item(1, kDrawn)->text() == "20");

    dialog.findChild<QPushButton*>(QStringLiteral("addVariable"))->click();
    REQUIRE(variables->rowCount() == 1);
    variables->item(0, 0)->setText(QStringLiteral("dziel"));
    variables->item(0, 1)->setText(QStringLiteral("4"));
    table->item(1, kFormula)->setText(QStringLiteral("Szer/dziel"));
    CHECK(table->item(1, kDrawn)->text() == "50");
    table->item(0, 0)->setText(QStringLiteral("Długość")); // formulas follow
    CHECK(table->item(1, kFormula)->text() == "Długość/dziel");
    variables->item(0, 0)->setText(QStringLiteral("d"));
    CHECK(table->item(1, kFormula)->text() == "Długość/d");

    variables->item(0, 1)->setText(QStringLiteral("Grub"));
    CHECK(table->item(1, kDrawn)->text() == "?");
    dialog.accept(); // a circle
    CHECK(dialog.result() != QDialog::Accepted);
    CHECK_FALSE(dialog.findChild<QLabel*>(QStringLiteral("blockParametersError"))->text().isEmpty());
    variables->item(0, 1)->setText(QStringLiteral("5"));
    dialog.accept();
    REQUIRE(dialog.result() == QDialog::Accepted);
    CHECK(dialog.behavior().parameters[1].formula == "Długość/d");
    CHECK(dialog.behavior().variables == std::vector{model::BlockVariable{"d", "5"}});
    REQUIRE(dialog.values().size() == 2);
    CHECK(dialog.values()[1].x == Approx(40));

    BlockParametersDialog again{dialog.behavior()};
    again.findChild<QTableWidget*>(QStringLiteral("blockVariables"))->selectRow(0);
    again.findChild<QPushButton*>(QStringLiteral("removeVariable"))->click();
    CHECK(again.behavior().parameters[1].formula == "Długość/(5)");
}

TEST_CASE("A dimension added with a formula follows the others", "[ui][block][lengths][formulas]") {
    Session s;
    s.canvas->setSelection(std::vector{model::EntityId{1}});
    s.run("EDYTORBLOKU");
    s.canvas->setSelection(std::vector{model::EntityId{1}});
    s.choose("tieAll");
    s.canvas->setSelection(std::vector<model::EntityId>{});
    s.choose("sizeAligned");
    s.click({40, 0});
    s.type({"100", "Szer"});
    s.choose("sizeAligned");
    s.click({0, 11});
    s.type({"Szer / 4", "Wys"});
    CHECK_FALSE(s.canvas->grab().isNull());
    s.press("saveBlockEdit");

    const auto doc = s.saved();
    const auto block = doc.findBlock("Okno");
    REQUIRE(block->traits.behavior.parameters.size() == 2);
    CHECK(block->traits.behavior.parameters[1].formula == "Szer / 4");
    CHECK(model::lengthOf(*block, 1) == Approx(25));
    s.canvas->zoomExtents();
    s.canvas->setSelection(std::vector{model::EntityId{1}});
    CHECK(model::blockGrips(std::get<model::Insert>(doc.entities()[0].geometry)).size() == 1);
    s.run("ORTO");
    s.click({100, 0});
    s.click({60, 0});
    CHECK(s.widthOf(0) == Approx(60).margin(1.0));
    const auto after = s.saved();
    const auto& insert = std::get<model::Insert>(after.entities()[0].geometry);
    CHECK(model::lengthOf(*insert.block, 1) == Approx(model::lengthOf(*insert.block, 0) / 4));
}
