// COMPARE: the window with the differences between two drawings.

#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CompareDialog.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QImage>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTreeWidget>

#include <utility>
#include <variant>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

model::Document plan() {
    model::Document document;
    document.addEntity(geo::LineSegment{{0, 0}, {100, 0}});
    document.addEntity(geo::LineSegment{{100, 0}, {100, 50}});
    document.addEntity(geo::Circle{{50, 25}, 10});
    geo::Text text;
    text.content = "Salon";
    text.position = {10, 40};
    document.addEntity(text);
    return document;
}

model::Document newerPlan() {
    auto document = plan();
    document.addEntity(geo::LineSegment{{0, 0}, {0, 50}});
    document.removeEntity(document.entities()[1].id);
    auto circle = document.entities()[1];
    circle.geometry = geo::Circle{{70, 25}, 10};
    document.updateEntity(circle);
    auto text = document.entities()[2];
    std::get<geo::Text>(text.geometry).content = "Kuchnia";
    document.updateEntity(text);
    return document;
}

struct Compared {
    QTemporaryDir folder;
    ui::MainWindow window;
    ui::CanvasWidget* canvas{window.findChild<ui::CanvasWidget*>()};
    ui::CompareDialog* dialog{nullptr};

    explicit Compared(const model::Document& here, const model::Document& there) {
        REQUIRE(window.openDrawingFile(saved(here, "here.pongo")));
        window.resize(1300, 800);
        window.show();
        REQUIRE(window.compareWith(saved(there, "there.pongo")));
        dialog = window.findChild<ui::CompareDialog*>();
        REQUIRE(dialog != nullptr);
        age()->setCurrentIndex(0);
    }
    QString saved(const model::Document& document, const char* name) const {
        const auto path = folder.filePath(QString::fromLatin1(name));
        REQUIRE(io::native::saveFile(document, ui::toPath(path)));
        return path;
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    }
    [[nodiscard]] QTreeWidget* list() const { return dialog->findChild<QTreeWidget*>(); }
    [[nodiscard]] QComboBox* age() const { return dialog->findChild<QComboBox*>(QStringLiteral("comparedAge")); }
    [[nodiscard]] QPushButton* button(const char* name) const { return dialog->findChild<QPushButton*>(QString::fromLatin1(name)); }
    [[nodiscard]] std::size_t objects() const {
        canvas->selectAll();
        const auto count = canvas->selectedEntityIds().size();
        canvas->clearSelection();
        return count;
    }
};

QElapsedTimer started() {
    QElapsedTimer time;
    time.start();
    return time;
}

/// How many pixels are mostly green or mostly red.
std::pair<int, int> greenAndRed(const QImage& picture) {
    std::pair<int, int> out{0, 0};
    for (int y = 0; y < picture.height(); ++y) {
        for (int x = 0; x < picture.width(); ++x) {
            const QColor c = picture.pixelColor(x, y);
            out.first += c.green() > c.red() + 60 && c.green() > c.blue() + 60 ? 1 : 0;
            out.second += c.red() > c.green() + 90 && c.red() > c.blue() + 90 ? 1 : 0;
        }
    }
    return out;
}

} // namespace

TEST_CASE("COMPARE lists the differences and takes them over", "[ui][compare]") {
    Compared drawing{plan(), newerPlan()};
    auto* list = drawing.list();
    REQUIRE(list->topLevelItemCount() == 3);
    CHECK(list->topLevelItem(0)->text(0) == QStringLiteral("Dodane (1)"));
    CHECK(list->topLevelItem(1)->text(0) == QStringLiteral("Zmienione (2)"));
    CHECK(list->topLevelItem(2)->text(0) == QStringLiteral("Usunięte (1)"));
    CHECK(list->topLevelItem(1)->child(0)->text(1) == QStringLiteral("Przesunięte o 20"));
    CHECK(list->topLevelItem(1)->child(1)->text(0) == QStringLiteral("Tekst: Kuchnia"));
    CHECK(list->topLevelItem(1)->child(1)->text(1) == QStringLiteral("Było: Salon"));
    CHECK(drawing.canvas->showsComparison());
    CHECK(drawing.objects() == 4); // nothing changes by itself

    list->setCurrentItem(list->topLevelItem(0)->child(0));
    drawing.button("takeSelected")->click();
    CHECK(drawing.objects() == 5);
    CHECK(list->topLevelItemCount() == 2);
    drawing.button("takeAll")->click();
    CHECK(drawing.objects() == 4);
    CHECK(list->topLevelItemCount() == 0);
    CHECK_FALSE(drawing.button("takeAll")->isEnabled());

    drawing.run("COFNIJ");
    drawing.run("COFNIJ");
    CHECK(drawing.objects() == 4);
    constexpr int kLongest = 5000;
    for (QElapsedTimer time = started(); time.elapsed() < kLongest && list->topLevelItemCount() != 3;) { // it looks again by itself
        QCoreApplication::processEvents(QEventLoop::WaitForMoreEvents, 20);
    }
    CHECK(list->topLevelItemCount() == 3);
}

TEST_CASE("In an older file what is new here is green", "[ui][compare]") {
    auto grown = plan();
    grown.addEntity(geo::LineSegment{{0, 0}, {0, 50}});
    Compared drawing{grown, plan()};
    drawing.canvas->zoomExtents();
    REQUIRE(drawing.list()->topLevelItemCount() == 1);
    CHECK(drawing.list()->topLevelItem(0)->text(0) == QStringLiteral("Usunięte (1)")); // from a newer one
    const auto newer = greenAndRed(drawing.canvas->grab().toImage());
    drawing.age()->setCurrentIndex(1);
    CHECK(drawing.list()->topLevelItem(0)->text(0) == QStringLiteral("Dodane (1)"));
    CHECK(drawing.button("takeAll")->text() == QStringLiteral("Przywróć wszystko"));
    const auto older = greenAndRed(drawing.canvas->grab().toImage());
    CHECK(newer.second > older.second + 100);
    CHECK(older.first > newer.first + 100);
}

TEST_CASE("The comparison ends with its window or its drawing", "[ui][compare]") {
    Compared drawing{plan(), newerPlan()};
    drawing.dialog->close();
    CHECK_FALSE(drawing.canvas->showsComparison());

    REQUIRE(drawing.window.compareWith(drawing.folder.filePath(QStringLiteral("there.pongo"))));
    CHECK(drawing.canvas->showsComparison());
    REQUIRE(drawing.window.openDrawingFile(drawing.saved(plan(), "third.pongo")));
    CHECK_FALSE(drawing.dialog->isVisible());
    CHECK_FALSE(drawing.canvas->showsComparison());
}
