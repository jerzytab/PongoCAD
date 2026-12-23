// Lengths of blocks in the main window: the block editor, the window with
// limits, and the grips of inserts.

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/io/native/NativeSerializer.hpp>
#include <microcad/ui/BlockLengthsDialog.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QLabel>
#include <QMouseEvent>
#include <QPushButton>
#include <QSettings>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace native = microcad::io::native;
using Catch::Approx;
using microcad::ui::BlockLengthsDialog;
using microcad::ui::CanvasWidget;
using microcad::ui::MainWindow;

namespace {

/// A window with a saved drawing: "Okno", 100 long, inserted twice.
struct Session {
    QTemporaryDir folder;
    std::filesystem::path path;
    MainWindow window;
    CanvasWidget* canvas{nullptr};

    Session() {
        QSettings{}.remove(QStringLiteral("files/recent"));
        path = std::filesystem::path{folder.path().toStdU16String()} / "rysunek.mcad";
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
    s.press("BPARAMETER");
    s.type({"0,0", "100,0", "Szerokość"});
    s.press("BACTION");
    s.type({"90,-5", "110,25"});
    s.canvas->finishActiveTool(); // Enter: all of the change
    s.press("saveBlockEdit");

    const auto block = s.saved().findBlock("Okno");
    REQUIRE(block->traits.lengths.size() == 1);
    CHECK(block->traits.lengths[0].name == "Szerokość");
    CHECK(block->traits.lengths[0].stretches.size() == 1);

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
    model::BlockLength width{"Szerokość", {0, 0}, {100, 0}};
    width.stretches = {{{{90, -5}, {110, 25}}, 1.0, false}, {{{-5, -5}, {5, 25}}, 1.0, false}};
    model::BlockLength height{"Wysokość", {0, 0}, {0, 20}};
    BlockLengthsDialog dialog{{width, height}};
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("blockLengths"));
    auto* error = dialog.findChild<QLabel*>(QStringLiteral("blockLengthsError"));
    REQUIRE(table->rowCount() == 2);

    table->item(0, 2)->setText(QStringLiteral("dużo"));
    dialog.accept();
    CHECK(dialog.result() != QDialog::Accepted);
    CHECK_FALSE(error->text().isEmpty());

    table->item(0, 2)->setText(QStringLiteral("50,5"));
    table->item(0, 3)->setText(QStringLiteral("40"));
    dialog.accept();
    CHECK(dialog.result() != QDialog::Accepted); // more than the most

    table->item(0, 3)->setText(QStringLiteral("400"));
    table->item(0, 5)->setText(QStringLiteral("120; 80"));
    table->cellWidget(0, 6)->findChild<QCheckBox*>()->setChecked(true);
    table->selectRow(1);
    dialog.findChild<QPushButton*>(QStringLiteral("removeLength"))->click();
    REQUIRE(table->rowCount() == 1);
    dialog.accept();
    REQUIRE(dialog.result() == QDialog::Accepted);
    const auto& read = dialog.lengths();
    REQUIRE(read.size() == 1);
    CHECK(read[0].least == Approx(50.5));
    CHECK(read[0].most == Approx(400));
    CHECK(read[0].sizes == std::vector{80.0, 120.0});
    CHECK(read[0].bothWays);
    CHECK_FALSE(read[0].stretches[0].atStart);
    CHECK(read[0].stretches[1].atStart); // the frame at the other end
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
        auto* dialog = qobject_cast<BlockLengthsDialog*>(QApplication::activeModalWidget());
        REQUIRE(dialog != nullptr);
        dialog->findChild<QTableWidget*>(QStringLiteral("blockLengths"))->item(0, 4)->setText(QStringLiteral("10"));
        dialog->accept();
    });
    s.run("DŁUGOŚCIBLOKU");
    s.press("saveBlockEdit");
    const auto lengths = s.saved().findBlock("Okno")->traits.lengths;
    REQUIRE(lengths.size() == 1);
    CHECK(lengths[0].step == Approx(10));
}
