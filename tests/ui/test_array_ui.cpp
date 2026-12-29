#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/ui/ArrayDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QRadioButton>
#include <QSpinBox>
#include <QTimer>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
using Catch::Approx;
using pongocad::tools::ArrayForm;
using pongocad::tools::ToolKind;
using pongocad::ui::ArrayDialog;

namespace {

template <typename Widget>
Widget* part(const QDialog& dialog, const char* name) {
    auto* found = dialog.findChild<Widget*>(QString::fromLatin1(name));
    REQUIRE(found != nullptr);
    return found;
}

} // namespace

TEST_CASE("The window of an array", "[ui][array]") {
    const model::Ucs ucs{{100.0, 0.0}, {}};
    ArrayDialog dialog{{}, ucs, {}, 1, {107.0, 3.0}};
    const auto number = [&](const char* name) { return part<QDoubleSpinBox>(dialog, name); };
    auto* ok = part<QPushButton>(dialog, "arrayOk");
    CHECK(ok->isEnabled());
    part<QSpinBox>(dialog, "arrayRows")->setValue(2);
    number("arrayColumnSpacing")->setValue(0.0);
    CHECK(dialog.form().rows == 2);
    CHECK_FALSE(ok->isEnabled());
    CHECK_FALSE(part<QLabel>(dialog, "arrayProblem")->text().isEmpty());

    part<QRadioButton>(dialog, "arrayPolar")->click();
    CHECK(dialog.form().polar);
    CHECK(ok->isEnabled());
    number("arrayCentreX")->setValue(5.0);
    CHECK(geo::areClose(dialog.form().centre, {105.0, 0.0})); // typed in the UCS

    // Each method leaves another field to the program.
    auto* method = part<QComboBox>(dialog, "arrayMethod");
    auto* count = part<QSpinBox>(dialog, "arrayCount");
    CHECK_FALSE(number("arrayStep")->isEnabled());
    count->setValue(6);
    CHECK(number("arrayStep")->value() == Approx(60.0));
    const auto choose = [&](int index) {
        method->setCurrentIndex(index);
        emit method->activated(index);
    };
    choose(2);
    CHECK_FALSE(count->isEnabled());
    CHECK(count->value() == 6);
    number("arrayStep")->setValue(45.0);
    CHECK(count->value() == 8);
    choose(1);
    CHECK_FALSE(number("arrayFill")->isEnabled());
    CHECK(count->isEnabled());
    CHECK(count->value() == 8);
    CHECK(number("arrayFill")->value() == Approx(360.0));
    CHECK(number("arrayFill")->valueFromText(QStringLiteral("360")) == Approx(360.0));
    CHECK(number("arrayFill")->valueFromText(QStringLiteral("-90")) == Approx(-90.0));

    // The base point matters only to items that are not turned.
    auto* middle = part<QCheckBox>(dialog, "arrayBaseInMiddle");
    CHECK_FALSE(middle->isEnabled());
    part<QCheckBox>(dialog, "arrayTurnItems")->setChecked(false);
    CHECK(middle->isEnabled());
    CHECK(number("arrayBaseX")->value() == Approx(7.0));
    middle->setChecked(false);
    CHECK(geo::areClose(dialog.form().base.value(), {107.0, 3.0}));

    const ArrayDialog empty{{}, {}, {}, 0, {}};
    CHECK_FALSE(part<QPushButton>(empty, "arrayOk")->isEnabled());
    CHECK_FALSE(part<QPushButton>(empty, "arrayPreview")->isEnabled());
}

TEST_CASE("SZYKKLAS goes from its window to the drawing and back", "[ui][array]") {
    pongocad::ui::MainWindow window;
    const auto run = [&](const char* line) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(line)));
    };
    run("_NEW");
    auto* canvas = window.findChild<pongocad::ui::CanvasWidget*>();
    REQUIRE(canvas != nullptr);
    run("_LINE");
    for (const char* at : {"10,0", "20,0"}) {
        REQUIRE(canvas->submitToolInput(QString::fromLatin1(at)));
    }
    canvas->finishActiveTool();
    int shown = 0;
    const auto inDialog = [&](auto act) {
        QTimer::singleShot(30, canvas, [&shown, act] {
            auto* dialog = qobject_cast<ArrayDialog*>(QApplication::activeModalWidget());
            REQUIRE(dialog != nullptr);
            ++shown;
            act(*dialog);
        });
    };
    const auto click = [](const char* name) { return [name](ArrayDialog& dialog) { part<QPushButton>(dialog, name)->click(); }; };
    canvas->clearSelection();
    inDialog(click("arrayObjects"));
    run("SZYKKLAS");
    REQUIRE(shown == 1);
    CHECK(canvas->activeDrawTool() == ToolKind::PickObjects);
    canvas->selectAll();
    inDialog([](ArrayDialog& dialog) {
        CHECK(part<QPushButton>(dialog, "arrayOk")->isEnabled());
        part<QSpinBox>(dialog, "arrayRows")->setValue(1);
        part<QSpinBox>(dialog, "arrayColumns")->setValue(3);
        part<QPushButton>(dialog, "arrayPickColumnSpacing")->click();
    });
    canvas->finishActiveTool();
    QApplication::processEvents();
    REQUIRE(shown == 2);
    CHECK(canvas->activeDrawTool() == ToolKind::PickPoint);
    CHECK(canvas->submitToolInput(QStringLiteral("0,0")));
    QApplication::processEvents();
    CHECK(canvas->activeDrawTool() == ToolKind::PickPoint);
    inDialog([](ArrayDialog& dialog) {
        CHECK(dialog.form().columnSpacing == Approx(25.0));
        CHECK(dialog.form().columns == 3);
        part<QPushButton>(dialog, "arrayPreview")->click();
    });
    CHECK(canvas->submitToolInput(QStringLiteral("25,0")));
    QApplication::processEvents();
    REQUIRE(shown == 3);
    CHECK(canvas->activeDrawTool() == ToolKind::ArrayPreview);

    // Esc goes back, Enter makes it.
    inDialog(click("arrayPreview"));
    canvas->cancelActiveTool();
    QApplication::processEvents();
    REQUIRE(shown == 4);
    canvas->finishActiveTool();
    canvas->selectAll();
    CHECK(canvas->selectedEntityIds().size() == 3);

    // Another command ends the picking, and the window stays away.
    inDialog(click("arrayPickSpacings"));
    run("SZYKKLAS");
    REQUIRE(shown == 5);
    run("_LINE");
    QApplication::processEvents();
    CHECK(canvas->activeDrawTool() == ToolKind::Line);
    canvas->cancelActiveTool();
    QApplication::processEvents();
    CHECK(QApplication::activeModalWidget() == nullptr);
}
