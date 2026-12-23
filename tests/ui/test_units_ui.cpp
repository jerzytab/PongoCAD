// UNITS: the dialogs, and what the window shows afterwards.

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/HatchDialog.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/PropertiesPanel.hpp>
#include <microcad/ui/UnitsDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>

#include <vector>

namespace {

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
using microcad::ui::UnitsDialog;
using microcad::ui::ZeroDirectionDialog;

const model::DrawingUnits kGeodetic{
    .angle = model::AngleFormat::Grads, .anglePrecision = 0, .clockwise = true, .zeroDirection = 90.0, .insertUnit = 6
};

QComboBox* combo(const QDialog& dialog, const char* name) {
    auto* found = dialog.findChild<QComboBox*>(QString::fromLatin1(name));
    REQUIRE(found != nullptr);
    return found;
}

} // namespace

TEST_CASE("The units dialog gives back what it got", "[ui][units]") {
    for (int length = 1; length <= 5; ++length) {
        for (int angle = 0; angle <= 4; ++angle) {
            for (int precision = 0; precision <= 8; ++precision) {
                const model::DrawingUnits units{
                    static_cast<model::LengthFormat>(length), precision, static_cast<model::AngleFormat>(angle),
                    precision, precision % 2 == 0, 12.5, length
                };
                CHECK(UnitsDialog{units}.units() == units);
            }
        }
    }
}

TEST_CASE("Choices in the units dialog", "[ui][units]") {
    UnitsDialog dialog{{}};
    combo(dialog, "angleFormat")->setCurrentText(QStringLiteral("Grady"));
    CHECK(combo(dialog, "anglePrecision")->currentText() == QStringLiteral("0.00g"));
    combo(dialog, "anglePrecision")->setCurrentText(QStringLiteral("0g"));
    dialog.findChild<QCheckBox*>(QStringLiteral("anglesClockwise"))->setChecked(true);
    combo(dialog, "insertUnit")->setCurrentText(QStringLiteral("Metry"));
    auto expected = kGeodetic;
    expected.zeroDirection = 0.0;
    CHECK(dialog.units() == expected);

    // As in AutoCAD's sample.
    const UnitsDialog geodetic{kGeodetic};
    const auto sample = geodetic.findChild<QLabel*>(QStringLiteral("unitsSample"))->text();
    CHECK(sample.startsWith(QStringLiteral("1.5,2.0039\n3<50g\n")));
    CHECK(sample.endsWith(QStringLiteral("Północ")));

    combo(dialog, "lengthFormat")->setCurrentText(QStringLiteral("Architektoniczne"));
    CHECK(combo(dialog, "lengthPrecision")->currentText() == QStringLiteral("0'-0 1/16\""));
}

TEST_CASE("The direction dialog", "[ui][units]") {
    auto units = kGeodetic;
    ZeroDirectionDialog dialog{units};
    QStringList labels;
    for (const auto* label : dialog.findChildren<QLabel*>()) {
        labels << label->text();
    }
    for (const char* text : {"0g", "300g", "200g", "100g"}) {
        CHECK(labels.contains(QString::fromLatin1(text)));
    }
    CHECK(dialog.findChild<QRadioButton*>(QStringLiteral("side1"))->isChecked()); // North
    CHECK(dialog.direction() == 90.0);
    dialog.findChild<QRadioButton*>(QStringLiteral("side3"))->setChecked(true);
    CHECK(dialog.direction() == 270.0);

    dialog.findChild<QRadioButton*>(QStringLiteral("sideOther"))->setChecked(true);
    auto* angle = dialog.findChild<QLineEdit*>(QStringLiteral("zeroAngle"));
    auto* ok = dialog.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
    const auto type = [&](const char* text) {
        angle->setText(QString::fromUtf8(text));
        angle->setModified(true);
        emit angle->textChanged(angle->text());
    };
    type("350"); // clockwise grads from the East
    CHECK(geo::isClose(dialog.direction().value(), 45.0, 1e-9));
    type("bzdura");
    CHECK_FALSE(dialog.direction().has_value());
    CHECK_FALSE(ok->isEnabled());
    type("30d");
    CHECK(ok->isEnabled());
    CHECK(geo::isClose(dialog.direction().value(), 330.0, 1e-9));

    units.zeroDirection = 33.123456789;
    CHECK(ZeroDirectionDialog{units}.direction() == 33.123456789); // untouched
    CHECK(microcad::ui::directionName(units).endsWith(QStringLiteral("od wschodu")));
}

TEST_CASE("The palette and the hatch dialog use the units", "[ui][units][properties]") {
    model::Document doc;
    doc.setUnits(kGeodetic);
    const std::vector ids{doc.addEntity(geo::Text{{0, 0}, 2.5, {}, "A"})};
    microcad::ui::PropertiesPanel panel;
    panel.showSheet(doc, microcad::tools::describeSelection(doc, ids));
    double typed = -1.0;
    panel.setEditCallback([&](const std::string&, const auto& value) { typed = std::get<double>(value); });
    auto* angle = qobject_cast<QLineEdit*>(panel.editorFor("rotation"));
    REQUIRE(angle != nullptr);
    CHECK(angle->text() == QStringLiteral("100g"));
    angle->setText(QStringLiteral("50"));
    angle->setModified(true);
    emit angle->editingFinished();
    CHECK(geo::isClose(typed, 45.0, 1e-9));

    microcad::tools::ToolSettings settings;
    settings.hatchRotation = 0.0;
    microcad::ui::HatchDialog dialog{settings, nullptr, doc.units()};
    auto* rotation = dialog.findChild<QDoubleSpinBox*>(QStringLiteral("hatchRotation"));
    REQUIRE(rotation != nullptr);
    CHECK(rotation->text() == QStringLiteral("100g"));
    CHECK(geo::isClose(rotation->valueFromText(QStringLiteral("50")), 45.0, 1e-9));
    CHECK(dialog.settings().hatchRotation == 0.0);
    rotation->stepUp(); // the shown angle grows
    CHECK(dialog.settings().hatchRotation == -1.0);
}

TEST_CASE("JEDN is a command of the window", "[ui][units]") {
    const microcad::ui::MainWindow window;
    for (const char* name : {"JEDN", "JED", "UNITS", "JEDNOSTKI"}) {
        CHECK(window.isCommandAvailable(QString::fromLatin1(name)));
    }
}

TEST_CASE("The canvas tells when a direction was picked or given up", "[ui][units]") {
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    microcad::ui::CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&doc, &undo);
    canvas.resize(400, 300);
    int ended = 0;
    QObject::connect(&canvas, &microcad::ui::CanvasWidget::toolEnded, &canvas, [&](microcad::tools::ToolKind kind) {
        ended += kind == microcad::tools::ToolKind::PickDirection ? 1 : 0;
    });
    canvas.startDrawTool(microcad::tools::ToolKind::PickDirection);
    REQUIRE(canvas.submitToolInput(QStringLiteral("0,0")));
    REQUIRE(canvas.submitToolInput(QStringLiteral("0,5")));
    CHECK(ended == 1);
    CHECK(geo::isClose(canvas.toolSettings().pickedDirection.value(), 0.5 * geo::kPi, 1e-12));
    canvas.startDrawTool(microcad::tools::ToolKind::PickDirection);
    canvas.cancelActiveTool();
    CHECK(ended == 2);
    CHECK_FALSE(canvas.toolSettings().pickedDirection.has_value());
}

TEST_CASE("Measuring commands and their menu items", "[ui][inquiry]") {
    const microcad::ui::MainWindow window;
    for (const char* name : {"ZMIERZGEOM", "ZMG", "MEA", "ODLEG", "ODLEGŁOŚĆ", "DI", "POLE", "AREA", "ZMIERZPROMIEŃ", "ZMIERZKĄT", "ID", "LISTA", "LI",
                             "PODZIEL", "DIV", "ZMIERZ", "ME"}) {
        INFO(name);
        CHECK(window.isCommandAvailable(QString::fromUtf8(name)));
    }
    CHECK_FALSE(window.isCommandAvailable(QStringLiteral("WSTAWPOLE"))); // a text field, not an area
}

TEST_CASE("Measuring with typed answers on the canvas", "[ui][inquiry]") {
    model::Document doc;
    microcad::core::commands::UndoStack undo;
    microcad::ui::CanvasWidget canvas;
    canvas.setDocumentAndUndoStack(&doc, &undo);
    canvas.resize(400, 300);
    QStringList lines;
    QObject::connect(&canvas, &microcad::ui::CanvasWidget::consoleMessageRequested, &canvas, [&](const QString& line) {
        lines << line;
    });
    canvas.startDrawTool(microcad::tools::ToolKind::Distance);
    REQUIRE(canvas.submitToolInput(QStringLiteral("0,0")));
    REQUIRE(canvas.submitToolInput(QStringLiteral("w")));
    REQUIRE(canvas.submitToolInput(QStringLiteral("@10,0")));
    REQUIRE(canvas.submitToolInput(QStringLiteral("@0,5")));
    canvas.finishActiveTool();
    CHECK(lines.contains(QStringLiteral("Odległość = 15.0000")));
    canvas.startDrawTool(microcad::tools::ToolKind::Area);
    for (const char* corner : {"0,0", "4,0", "4,4"}) {
        REQUIRE(canvas.submitToolInput(QString::fromLatin1(corner)));
    }
    canvas.finishActiveTool();
    CHECK(lines.contains(QStringLiteral("Pole = 8.0000, obwód = 13.6569")));
    CHECK(doc.entityCount() == 0);
}

TEST_CASE("LISTA opens a window with what it found", "[ui][inquiry]") {
    microcad::ui::MainWindow window;
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QStringLiteral("NOWY")));
    auto* canvas = window.findChild<microcad::ui::CanvasWidget*>();
    REQUIRE(canvas != nullptr);
    canvas->startDrawTool(microcad::tools::ToolKind::Circle);
    REQUIRE(canvas->submitToolInput(QStringLiteral("0,0")));
    REQUIRE(canvas->submitToolInput(QStringLiteral("10")));
    canvas->selectAll();
    canvas->startDrawTool(microcad::tools::ToolKind::List);
    const auto* listing = window.findChild<QDialog*>(QStringLiteral("listing"));
    REQUIRE(listing != nullptr);
    const auto text = listing->findChild<QPlainTextEdit*>()->toPlainText();
    CHECK(text.startsWith(QStringLiteral("Okrąg")));
    CHECK(text.contains(QStringLiteral("Pole: 314.1593")));
}
