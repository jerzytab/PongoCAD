#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/TextEditor.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QKeyEvent>
#include <QMenu>
#include <QMouseEvent>
#include <QTextBlock>
#include <QTextEdit>
#include <QToolButton>

#include <utility>

namespace geo = microcad::core::geometry;
using geo::isClose;
using geo::Text;
using microcad::core::model::Document;
using microcad::ui::CanvasWidget;

namespace {

struct Desk {
    Document doc;
    microcad::core::commands::UndoStack undo;
    CanvasWidget canvas;

    Desk() {
        canvas.setDocumentAndUndoStack(&doc, &undo);
        canvas.resize(1000, 700);
    }

    void click(const QPointF& at, QEvent::Type type = QEvent::MouseButtonPress) {
        QMouseEvent event{type, at, canvas.mapToGlobal(at), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
        QApplication::sendEvent(&canvas, &event);
    }

    [[nodiscard]] QTextEdit& edit() const {
        REQUIRE(canvas.textEditor() != nullptr);
        return *canvas.textEditor()->edit();
    }

    template <typename Widget>
    [[nodiscard]] Widget& field(const char* name) const {
        auto* found = canvas.textEditor()->bar()->findChild<Widget*>(QLatin1String{name});
        REQUIRE(found != nullptr);
        return *found;
    }

    void press(int key, Qt::KeyboardModifiers modifiers = {}) {
        QKeyEvent event{QEvent::KeyPress, key, modifiers};
        QApplication::sendEvent(&edit(), &event);
    }

    void select(int from, int to) {
        auto cursor = edit().textCursor();
        cursor.setPosition(from);
        cursor.setPosition(to, QTextCursor::KeepAnchor);
        edit().setTextCursor(cursor);
    }

    [[nodiscard]] const Text& only() const {
        REQUIRE(doc.entityCount() == 1);
        return std::get<Text>(doc.entities().front().geometry);
    }
};

} // namespace

TEST_CASE("WTEKST is typed on the drawing", "[ui][text][texteditor]") {
    Desk desk;
    desk.canvas.startDrawTool(microcad::tools::ToolKind::TextMultiline);
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("0,0")));
    REQUIRE(desk.canvas.submitToolInput(QStringLiteral("80,-20")));
    CHECK(desk.canvas.activeDrawTool() == microcad::tools::ToolKind::None);

    desk.edit().textCursor().insertText(QStringLiteral("Zażółć"), desk.edit().currentCharFormat());
    desk.press(Qt::Key_Return);
    desk.press(Qt::Key_B, Qt::ControlModifier);
    CHECK(desk.field<QToolButton>("bold").isChecked());
    desk.edit().textCursor().insertText(QStringLiteral("gęślą"), desk.edit().currentCharFormat());
    CHECK(desk.doc.entityCount() == 0);
    desk.click({950.0, 650.0}); // beside the text
    CHECK(desk.canvas.textEditor() == nullptr);

    const auto& text = desk.only();
    CHECK(text.content == "Zażółć\ngęślą");
    CHECK(isClose(text.columnWidth, 80.0));
    REQUIRE(text.runs.size() == 1);
    CHECK(text.runs[0].format.bold);
    CHECK(text.content.substr(text.runs[0].from) == "gęślą");
    desk.undo.undo(desk.doc);
    CHECK(desk.doc.entityCount() == 0);
}

TEST_CASE("A text opened and closed is left as it was", "[ui][text][texteditor]") {
    Desk desk;
    Text text{{0.0, 0.0}, 5.0, geo::Angle{}, "Rzut\n\npiętra m2 x"};
    text.alignV = geo::TextAlignV::Top;
    text.columnWidth = 60.0;
    std::vector<geo::TextRun> runs(3);
    runs[0] = {0, 8, {}};
    runs[0].format.underline = true;
    runs[0].format.color = geo::Rgb{10, 20, 30};
    runs[1] = {15, 16, {}};
    runs[1].format.script = geo::TextScript::Super;
    runs[1].format.heightFactor = 1.5;
    runs[2] = {17, 18, {}};
    runs[2].format.oblique = geo::Angle::fromDegrees(20.0);
    runs[2].format.tracking = 1.2;
    runs[2].format.widthFactor = 0.8;
    runs[2].format.font = "Verdana";
    text.setRuns(runs);
    const auto id = desk.doc.addEntity(text);
    REQUIRE(desk.canvas.editText(id));
    CHECK_FALSE(desk.canvas.textEditor()->isChanged());
    CHECK(desk.canvas.textEditor()->text().runs == text.runs);
    // Zooming only changes the picture.
    desk.canvas.zoomExtents();
    CHECK_FALSE(desk.canvas.textEditor()->isChanged());
    desk.canvas.finishTextEditing();
    CHECK_FALSE(desk.undo.canUndo());
    CHECK(desk.only().runs == text.runs);
}

TEST_CASE("The bar changes only the selected letters", "[ui][text][texteditor]") {
    Desk desk;
    Text text{{0.0, 0.0}, 5.0, geo::Angle{}, "Rzut piętra"};
    const auto id = desk.doc.addEntity(text);
    const auto at = desk.canvas.worldToScreen(text.frameCenter());
    desk.click(at, QEvent::MouseButtonDblClick);
    REQUIRE(desk.canvas.textEditor() != nullptr);
    desk.select(5, 11);
    desk.field<QToolButton>("italic").click();
    desk.field<QToolButton>("overline").click();
    auto& color = desk.field<QComboBox>("textColor");
    emit color.activated(1);
    auto& height = desk.field<QComboBox>("textHeight");
    height.setEditText(QStringLiteral("7,5"));
    emit height.activated(-1);
    desk.field<QDoubleSpinBox>("widthFactor").setValue(1.2);
    desk.field<QToolButton>("upper").click();
    CHECK(desk.edit().textCursor().selectedText() == QStringLiteral("PIĘTRA"));
    // The bar shows what is selected.
    desk.select(0, 4);
    CHECK_FALSE(desk.field<QToolButton>("italic").isChecked());
    CHECK(height.currentText() == QStringLiteral("5"));
    CHECK(color.currentIndex() == 0);
    desk.select(5, 11);
    CHECK(height.currentText() == QStringLiteral("7,5"));
    desk.press(Qt::Key_Return, Qt::ControlModifier);
    CHECK(desk.canvas.textEditor() == nullptr);

    const auto& now = std::get<Text>(desk.doc.findEntity(id)->geometry);
    CHECK(now.content == "Rzut PIĘTRA");
    REQUIRE(now.runs.size() == 1);
    CHECK(now.runs[0].from == 5);
    const auto& format = now.runs[0].format;
    CHECK(format.italic);
    CHECK(format.overline);
    CHECK_FALSE(format.bold);
    CHECK(format.color == geo::Rgb{255, 0, 0});
    CHECK(isClose(format.heightFactor, 1.5));
    CHECK(isClose(format.widthFactor.value(), 1.2));
    CHECK(isClose(now.height, 5.0));
    desk.undo.undo(desk.doc);
    CHECK(desk.only().content == "Rzut piętra");
}

TEST_CASE("What the whole text gets is its own", "[ui][text][texteditor]") {
    Desk desk;
    Text text{{0.0, 0.0}, 5.0, geo::Angle{}, "Rzut\nA"};
    text.alignV = geo::TextAlignV::Top;
    text.columnWidth = 40.0;
    REQUIRE(desk.canvas.editText(desk.doc.addEntity(text)));
    desk.edit().selectAll();
    desk.field<QDoubleSpinBox>("oblique").setValue(15.0);
    auto& height = desk.field<QComboBox>("textHeight");
    height.setEditText(QStringLiteral("10"));
    emit height.activated(-1);
    desk.field<QToolButton>("right").click();
    emit desk.field<QToolButton>("spacing").menu()->actions()[1]->triggered();
    desk.field<QToolButton>("ok").click();
    const auto& now = desk.only();
    CHECK(now.runs.empty());
    CHECK(isClose(now.shownOblique().degrees(), 15.0));
    CHECK(isClose(now.height, 10.0));
    CHECK(isClose(now.spacingFactor, 1.5));
    CHECK(now.alignH == geo::TextAlignH::Right);
    CHECK(geo::areClose(now.position, geo::Vec2{40.0, 0.0})); // the frame did not move
}

TEST_CASE("Undo in the editor takes back letters and formats", "[ui][text][texteditor]") {
    Desk desk;
    REQUIRE(desk.canvas.editText(desk.doc.addEntity(Text{{0.0, 0.0}, 5.0, geo::Angle{}, "Opis"})));
    desk.select(0, 2);
    desk.field<QToolButton>("bold").click();
    CHECK(desk.canvas.textEditor()->isChanged());
    desk.field<QToolButton>("undo").click();
    CHECK_FALSE(desk.canvas.textEditor()->isChanged());
    desk.field<QToolButton>("redo").click();
    CHECK(desk.canvas.textEditor()->isChanged());
    desk.field<QToolButton>("undo").click();
    desk.press(Qt::Key_Escape); // nothing to ask about
    CHECK(desk.canvas.textEditor() == nullptr);
    CHECK_FALSE(desk.undo.canUndo());
}

TEST_CASE("Emptied texts go away, attributes and locked ones do not open", "[ui][text][texteditor]") {
    Desk desk;
    const auto id = desk.doc.addEntity(Text{{0.0, 0.0}, 5.0, geo::Angle{}, "Opis"});
    REQUIRE(desk.canvas.editText(id));
    desk.edit().selectAll();
    desk.press(Qt::Key_Delete);
    desk.canvas.startDrawTool(microcad::tools::ToolKind::Line); // another command keeps the change
    CHECK(desk.canvas.textEditor() == nullptr);
    CHECK(desk.doc.entityCount() == 0);
    desk.canvas.cancelActiveTool();

    Text tag{{0.0, 0.0}, 5.0, geo::Angle{}, "NR"};
    tag.attribute.emplace();
    CHECK_FALSE(desk.canvas.editText(desk.doc.addEntity(tag)));
    CHECK_FALSE(desk.canvas.editText(desk.doc.addEntity(geo::Circle{{0.0, 0.0}, 3.0})));
}

TEST_CASE("Lines are broken only at spaces, as on the drawing", "[ui][text][texteditor]") {
    Desk desk;
    Text text{{0.0, 0.0}, 5.0, geo::Angle{}, "AAAA BBBB-CCCC"};
    text.alignV = geo::TextAlignV::Top;
    text.columnWidth = 1.05 * text.lineWidth("AAAA BBBB-"); // the end does not fit
    REQUIRE(desk.canvas.editText(desk.doc.addEntity(text)));
    CHECK(desk.canvas.textEditor()->text().content == text.content);
    CHECK(desk.canvas.textEditor()->text().lines().front() == "AAAA");
    desk.edit().moveCursor(QTextCursor::End);
    QKeyEvent hyphen{QEvent::KeyPress, Qt::Key_Minus, Qt::NoModifier, QStringLiteral("-")};
    QApplication::sendEvent(&desk.edit(), &hyphen);
    CHECK_FALSE(desk.edit().toPlainText().contains(QLatin1Char{'-'}));
    desk.canvas.finishTextEditing();
    CHECK(desk.only().content == "AAAA BBBB-CCCC-");
}

TEST_CASE("In the window the keys go to the text, a command ends it", "[ui][text][texteditor]") {
    microcad::ui::MainWindow window;
    auto* canvas = window.findChild<CanvasWidget*>();
    REQUIRE(canvas != nullptr);
    emit canvas->dynamicCommandSubmitted(QStringLiteral("WTEKST"));
    REQUIRE(canvas->submitToolInput(QStringLiteral("0,0")));
    REQUIRE(canvas->submitToolInput(QStringLiteral("80,-20")));
    REQUIRE(canvas->textEditor() != nullptr);
    for (const auto& [key, letter] : {std::pair{Qt::Key_L, "l"}, {Qt::Key_Space, " "}, {Qt::Key_E, "e"}}) {
        QKeyEvent event{QEvent::KeyPress, key, Qt::NoModifier, QString::fromLatin1(letter)};
        QApplication::sendEvent(canvas->textEditor()->edit(), &event);
    }
    CHECK(canvas->textEditor()->text().content == "l e");
    emit canvas->dynamicCommandSubmitted(QStringLiteral("LINIA"));
    CHECK(canvas->textEditor() == nullptr);
    CHECK(canvas->activeDrawTool() == microcad::tools::ToolKind::Line);
    canvas->cancelActiveTool();
    canvas->selectAll();
    REQUIRE(canvas->selectedEntityIds().size() == 1);
    emit canvas->dynamicCommandSubmitted(QStringLiteral("TEKSTEDYCJA"));
    REQUIRE(canvas->textEditor() != nullptr);
    CHECK(canvas->textEditor()->text().content == "l e");
}
