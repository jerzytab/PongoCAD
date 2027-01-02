// Notes pinned to objects: their windows, pins and report.

#include "../../src/ui/src/NotesReport.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QFile>
#include <QImage>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

struct Noted {
    QTemporaryDir folder;
    QString path{folder.filePath(QStringLiteral("plan.pongo"))};
    ui::MainWindow window;
    ui::CanvasWidget* canvas{window.findChild<ui::CanvasWidget*>()};

    explicit Noted(const model::Document& document) {
        REQUIRE(io::native::saveFile(document, ui::toPath(path)));
        REQUIRE(window.openDrawingFile(path));
        window.resize(1300, 800);
        window.show();
        canvas->zoomExtents();
        QCoreApplication::processEvents();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    /// Fills in the window that is about to open.
    static void answer(const QString& text, int state) {
        QTimer::singleShot(0, [text, state] {
            auto* dialog = QApplication::activeModalWidget();
            REQUIRE(dialog != nullptr);
            dialog->findChild<QPlainTextEdit*>(QStringLiteral("noteText"))->setPlainText(text);
            dialog->findChild<QComboBox*>(QStringLiteral("noteState"))->setCurrentIndex(state);
            dialog->findChild<QPushButton*>(QStringLiteral("noteOk"))->click();
        });
    }
    [[nodiscard]] std::vector<model::Note> saved() {
        run("_QSAVE");
        const auto read = io::native::loadFile(ui::toPath(path));
        REQUIRE(read);
        return read->notes();
    }
};

} // namespace

TEST_CASE("Notes are written, listed, changed and deleted", "[ui][notes]") {
    QSettings{}.clear();
    model::Document document;
    const auto circle = document.addEntity(geo::Circle{{0, 0}, 50});
    document.addEntity(geo::LineSegment{{-200, -200}, {200, 200}});
    Noted drawing{document};

    const std::vector ids{circle};
    drawing.canvas->setSelection(ids);
    Noted::answer(QStringLiteral("Zła średnica\nsprawdzić na budowie"), 0);
    drawing.run("UWAGA");
    auto notes = drawing.saved();
    REQUIRE(notes.size() == 1);
    CHECK(notes.front().number == 1);
    CHECK(notes.front().objects == ids);
    CHECK_FALSE(notes.front().written.empty());
    CHECK(notes.front().text == "Zła średnica\nsprawdzić na budowie");

    // A click on the pin opens the list at the note.
    static_cast<void>(drawing.canvas->grab());
    const auto corner = drawing.canvas->viewport().worldToScreen({50, 50});
    const QPointF pin = corner + QPointF{12, -12};
    QMouseEvent press{QEvent::MouseButtonPress, pin, drawing.canvas->mapToGlobal(pin), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier};
    QApplication::sendEvent(drawing.canvas, &press);
    auto* dialog = drawing.window.findChild<QDialog*>(QStringLiteral("notesDialog"));
    REQUIRE(dialog != nullptr);
    auto* list = dialog->findChild<QTreeWidget*>();
    REQUIRE(list->topLevelItemCount() == 1);
    CHECK(list->currentItem() == list->topLevelItem(0));
    CHECK(list->topLevelItem(0)->text(1) == QStringLiteral("Zła średnica"));
    CHECK(drawing.canvas->selectedEntityIds().size() == 1);

    Noted::answer(QStringLiteral("Poprawione"), 2);
    dialog->findChild<QPushButton*>(QStringLiteral("editNote"))->click();
    notes = drawing.saved();
    CHECK(notes.front().state == model::NoteState::Done);
    CHECK(list->topLevelItem(0)->text(1) == QStringLiteral("Poprawione"));
    dialog->findChild<QComboBox*>(QStringLiteral("noteStates"))->setCurrentIndex(1); // to do only
    CHECK(list->topLevelItemCount() == 0);
    dialog->findChild<QComboBox*>(QStringLiteral("noteStates"))->setCurrentIndex(0);

    drawing.canvas->setSelection(ids); // the note stays without its object
    drawing.run("_ERASE");
    CHECK(drawing.saved().size() == 1);
    list->setCurrentItem(list->topLevelItem(0));
    dialog->findChild<QPushButton*>(QStringLiteral("removeNote"))->click();
    CHECK(drawing.saved().empty());
    drawing.run("_U");
    CHECK(drawing.saved().size() == 1);
}

TEST_CASE("The report of notes has the drawing, photos and long texts", "[ui][notes]") {
    const QTemporaryDir folder;
    QImage photo{400, 300, QImage::Format_RGB32};
    photo.fill(Qt::darkCyan);
    const auto file = folder.filePath(QStringLiteral("photo.png"));
    REQUIRE(photo.save(file));
    model::Document document;
    const auto circle = document.addEntity(geo::Circle{{0, 0}, 50});
    const auto point = document.addEntity(geo::Point{{300, 0}});
    const auto line = document.addEntity(geo::ConstructionLine{.base = {0, 100}, .direction = {1, 0}});
    std::string longText;
    for (int i = 0; i < 400; ++i) {
        longText += "Ściana działowa jest o 5 cm za krótka. ";
    }
    const std::vector<model::Note> notes{
        {.number = 1, .objects = {circle}, .text = "Zła średnica", .picture = file.toStdString(), .author = "Anna", .written = "2027-01-02T14:30:00"},
        {.number = 2, .objects = {point}, .text = longText, .picture = "C:/nowhere/gone.jpg", .state = model::NoteState::Done},
        {.number = 3, .objects = {line}, .text = "Oś", .state = model::NoteState::InProgress},
        {.number = 4, .objects = {model::EntityId{999}}, .place = {10, 10}, .text = "Usunięte"},
    };
    const auto path = folder.filePath(QStringLiteral("report.pdf"));
    REQUIRE(ui::writeNotesPdf(path, document, notes, QStringLiteral("plan.pongo")));
    QFile pdf{path};
    REQUIRE(pdf.open(QIODevice::ReadOnly));
    const auto content = pdf.readAll();
    CHECK(content.startsWith("%PDF"));
    CHECK(content.size() > 5000);
}
