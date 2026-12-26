// FIELD: the dialog, the editor of texts and the cells of a table.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Fields.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/FieldDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/TableDialog.hpp>
#include <pongocad/ui/TextEditor.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QComboBox>
#include <QDate>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>

#include <optional>
#include <vector>

namespace {

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace ui = pongocad::ui;
using Kind = geo::TextFieldKind;

struct Desk {
    model::Document doc;
    pongocad::core::commands::UndoStack undo;
    ui::CanvasWidget canvas;
    model::EntityId circle{doc.addEntity(geo::Circle{{100, 100}, 10.0})};

    Desk() {
        canvas.setDocumentAndUndoStack(&doc, &undo);
        canvas.resize(1000, 700);
    }
    [[nodiscard]] geo::TextField radius() const {
        geo::TextField out{Kind::Object};
        out.object = circle.value;
        out.value = geo::TextObjectValue::Radius;
        out.decimals = 1;
        return out;
    }
    void click(const QPointF& at) {
        for (const auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
            QMouseEvent event{type, at, canvas.mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
            QApplication::sendEvent(&canvas, &event);
        }
    }
};

} // namespace

TEST_CASE("The field window offers what the object has", "[ui][field]") {
    Desk desk;
    model::FieldFacts facts;
    facts.file = "C:\\a\\Plan.pongo";
    facts.now = {2026, 12, 24, 8, 0};
    ui::FieldDialog dialog{desk.doc, facts, desk.radius()};
    CHECK(dialog.field() == desk.radius());
    CHECK(dialog.letters() == "10.0");
    auto* value = dialog.findChild<QComboBox*>(QStringLiteral("fieldValue"));
    value->setCurrentIndex(value->findData(static_cast<int>(geo::TextObjectValue::Area)));
    auto* factor = dialog.findChild<QComboBox*>(QStringLiteral("fieldFactor"));
    factor->setCurrentIndex(factor->findText(QStringLiteral("mm² → cm²")));
    CHECK(dialog.letters() == "3.1");

    auto* kinds = dialog.findChild<QListWidget*>(QStringLiteral("fieldKinds"));
    kinds->setCurrentRow(1);
    CHECK(dialog.letters() == "24.12.2026");
    kinds->setCurrentRow(3);
    CHECK(dialog.letters() == "Plan.pongo");
    CHECK(dialog.findChild<QLabel*>(QStringLiteral("fieldSample"))->text().endsWith(QStringLiteral("Plan.pongo")));

    ui::FieldDialog empty{desk.doc, facts, geo::TextField{Kind::Object}};
    empty.findChild<QPushButton*>(QStringLiteral("fieldPick"))->click();
    CHECK(empty.result() == ui::FieldDialog::kPickObject);
}

TEST_CASE("A field in the text editor is one letter", "[ui][field][texteditor]") {
    Desk desk;
    geo::Text text;
    text.content = "R=";
    const auto id = desk.doc.addEntity(text);
    REQUIRE(desk.canvas.editText(id));
    desk.canvas.insertField(desk.radius(), "10.0");
    auto* edit = desk.canvas.textEditor()->edit();
    CHECK(edit->toPlainText().size() == 3);
    edit->textCursor().insertText(QStringLiteral(" mm"), edit->currentCharFormat());
    edit->selectAll();
    desk.canvas.textEditor()->changeFormat([](geo::TextFormat& format) { format.bold = true; });

    std::optional<geo::TextField> asked;
    QObject::connect(&desk.canvas, &ui::CanvasWidget::fieldRequested, &desk.canvas, [&](const auto& field) { asked = field; });
    auto cursor = edit->textCursor();
    cursor.setPosition(2);
    cursor.setPosition(3, QTextCursor::KeepAnchor);
    edit->setTextCursor(cursor);
    desk.canvas.textEditor()->bar()->findChild<QToolButton*>(QStringLiteral("field"))->click();
    REQUIRE(asked);
    CHECK(*asked == desk.radius()); // the one that is selected
    auto twice = desk.radius();
    twice.factor = 2.0;
    desk.canvas.insertField(twice, "20.0");

    desk.canvas.finishTextEditing();
    const auto& made = std::get<geo::Text>(desk.doc.findEntity(id)->geometry);
    CHECK(made.content == "R=20.0 mm");
    REQUIRE(made.runs.size() == 3);
    CHECK(made.runs[1].format.field == twice);
    CHECK(made.runs[1].format.bold);
    CHECK_FALSE(made.runs[2].format.field);

    auto bigger = *desk.doc.findEntity(desk.circle);
    bigger.geometry = geo::Circle{{100, 100}, 15.0};
    desk.undo.executeAndPush(
        std::make_unique<pongocad::core::commands::ModifyEntitiesCommand>(
            std::vector{*desk.doc.findEntity(desk.circle)}, std::vector{bigger}, "CHANGE"
        ),
        desk.doc
    );
    REQUIRE(desk.canvas.editText(id));
    CHECK_FALSE(desk.canvas.textEditor()->isChanged());
    CHECK(desk.canvas.textEditor()->text().content == "R=30.0 mm");
}

TEST_CASE("An object is shown while a text is edited", "[ui][field]") {
    Desk desk;
    const auto id = desk.doc.addEntity(geo::Text{});
    desk.canvas.zoomTo({{80, 80}, {120, 120}});
    REQUIRE(desk.canvas.editText(id));
    std::vector<std::optional<model::EntityId>> given;
    const auto ask = [&] { desk.canvas.requestObject(QStringLiteral("?"), [&](auto object) { given.push_back(object); }); };
    ask();
    CHECK(desk.canvas.textEditor()->bar()->isHidden());
    desk.click(desk.canvas.worldToScreen({100, 100})); // nothing there: asks further
    CHECK(given.empty());
    desk.click(desk.canvas.worldToScreen({110, 100}));
    REQUIRE(given.size() == 1);
    CHECK(given[0] == desk.circle);
    CHECK(desk.canvas.isEditingText());
    CHECK_FALSE(desk.canvas.textEditor()->bar()->isHidden());
    ask();
    QKeyEvent escape{QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier};
    desk.canvas.handleDynamicKeyPress(&escape);
    REQUIRE(given.size() == 2);
    CHECK_FALSE(given[1]);
    CHECK(desk.canvas.isEditingText());
    ask();
    desk.canvas.startDrawTool(pongocad::tools::ToolKind::Line);
    CHECK(given.size() == 2); // something else began
}

TEST_CASE("A cell of a table gets a field", "[ui][field][table]") {
    Desk desk;
    ui::TableDialog dialog{desk.doc, geo::Table::make(2, 2, 40.0, 10.0), ui::TableDialog::Purpose::Edit};
    auto* button = dialog.findChild<QPushButton*>(QStringLiteral("tableField"));
    CHECK(button->isHidden()); // not in the block editor
    dialog.offerFields({}, geo::CellField{1, 0, desk.radius()});
    CHECK_FALSE(button->isHidden());
    QTimer::singleShot(50, &dialog, [&] {
        auto* field = dialog.findChild<ui::FieldDialog*>();
        REQUIRE(field != nullptr);
        field->accept();
    });
    for (int i = 0; i < 100 && dialog.table().fields.empty(); ++i) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    REQUIRE(dialog.table().fieldAt(1, 0) != nullptr);
    CHECK(dialog.table().cell(1, 0) == "10,0");
    dialog.findChild<QTableWidget*>(QStringLiteral("tableCells"))->item(1, 0)->setText(QStringLiteral("12"));
    CHECK(dialog.table().fieldAt(1, 0) == nullptr); // letters of the user

    const ui::MainWindow window;
    CHECK(window.isCommandAvailable(QStringLiteral("WSTAWPOLE")));
    CHECK(window.isCommandAvailable(QStringLiteral("AKTUALIZUJPOLE")));
}

TEST_CASE("Opening and saving a drawing write its fields", "[ui][field][project]") {
    const QTemporaryDir folder;
    const auto path = ui::toPath(folder.filePath(QStringLiteral("House.pongo")));
    model::Document doc;
    const auto field = [&](const geo::TextField& what) {
        geo::Text text;
        text.content = "old";
        geo::TextFormat format;
        format.field = what;
        text.setRuns({{0, 3, std::move(format)}});
        return doc.addEntity(text);
    };
    const auto file = field({Kind::FileName, {}, false});
    const auto saved = field({Kind::SaveDate, "yyyy"});
    REQUIRE(ui::saveDrawing(doc, path));
    ui::MainWindow window;
    REQUIRE(window.openDrawingFile(folder.filePath(QStringLiteral("House.pongo"))));
    CHECK_FALSE(window.isWindowModified()); // not a change of the user
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QStringLiteral("ZAPISZ")));
    const auto back = ui::loadDrawing(path);
    REQUIRE(back);
    const auto shown = [&](model::EntityId id) { return std::get<geo::Text>(back->document.findEntity(id)->geometry).content; };
    CHECK(shown(file) == "House");
    CHECK(shown(saved) == QDate::currentDate().toString(QStringLiteral("yyyy")).toStdString());
}
