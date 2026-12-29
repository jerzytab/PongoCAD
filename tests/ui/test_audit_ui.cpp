// AUDIT: the window with the problems of the drawing.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/AuditDialog.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTreeWidget>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

struct Checked {
    QTemporaryDir folder;
    ui::MainWindow window;
    ui::CanvasWidget* canvas{window.findChild<ui::CanvasWidget*>()};
    ui::AuditDialog* dialog{nullptr};

    explicit Checked(const model::Document& document) {
        const auto path = folder.filePath(QStringLiteral("faults.pongo"));
        REQUIRE(io::native::saveFile(document, ui::toPath(path)));
        REQUIRE(window.openDrawingFile(path));
        window.resize(1300, 800);
        window.show();
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    void open() {
        run("TESTUJ");
        dialog = window.findChild<ui::AuditDialog*>();
        REQUIRE(dialog != nullptr);
    }
    [[nodiscard]] QTreeWidget* list() const { return dialog->findChild<QTreeWidget*>(); }
    void press(const char* button) const { dialog->findChild<QPushButton*>(QString::fromLatin1(button))->click(); }
    [[nodiscard]] std::size_t objects() const {
        canvas->selectAll();
        const auto count = canvas->selectedEntityIds().size();
        canvas->clearSelection();
        return count;
    }
};

model::Document faulty() {
    model::Document document;
    document.addEntity(geo::Circle{{500, 500}, 5});
    document.addEntity(geo::Circle{{500, 500}, 5});
    document.addEntity(geo::LineSegment{{1, 1}, {1, 1}});
    document.addEntity(geo::LineSegment{{0, 0}, {99.7, 0}});
    document.addEntity(geo::LineSegment{{100, 0.2}, {100, 50}});
    return document;
}

} // namespace

TEST_CASE("The window of AUDIT shows problems and repairs them", "[ui][audit]") {
    Checked drawing{faulty()};
    drawing.open();
    REQUIRE(drawing.list()->topLevelItemCount() == 3); // without size, a double, a gap
    CHECK(drawing.objects() == 5);                    // nothing changes by itself

    auto* gap = drawing.list()->topLevelItem(2)->child(0);
    drawing.list()->setCurrentItem(gap);
    CHECK(drawing.canvas->selectedEntityIds().size() == 2);
    drawing.press("repairSelected");
    CHECK(drawing.list()->topLevelItemCount() == 2);
    CHECK(drawing.objects() == 5);

    drawing.list()->setCurrentItem(drawing.list()->topLevelItem(1)); // the heading of doubles
    drawing.press("repairSelected");
    CHECK(drawing.objects() == 4);
    drawing.press("repairAll");
    CHECK(drawing.objects() == 3);
    CHECK(drawing.list()->topLevelItemCount() == 0);
    CHECK_FALSE(drawing.dialog->findChild<QPushButton*>(QStringLiteral("repairAll"))->isEnabled());

    drawing.run("COFNIJ");
    drawing.run("COFNIJ");
    drawing.run("COFNIJ");
    CHECK(drawing.objects() == 5);
    drawing.open(); // the same window looks again
    CHECK(drawing.list()->topLevelItemCount() == 3);
}

TEST_CASE("AUDIT finds only gaps up to the given one", "[ui][audit]") {
    Checked drawing{faulty()};
    drawing.open();
    auto* gap = drawing.dialog->findChild<QDoubleSpinBox*>(QStringLiteral("auditGap"));
    CHECK(gap->value() == 1.0); // a millimetre
    gap->setValue(0.1);
    CHECK(drawing.list()->topLevelItemCount() == 2);
    gap->setValue(0.5);
    CHECK(drawing.list()->topLevelItemCount() == 3);
}
