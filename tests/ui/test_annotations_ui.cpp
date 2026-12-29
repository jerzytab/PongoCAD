#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/Annotations.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DimensionStyleDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ObjectScaleDialog.hpp>
#include <pongocad/ui/Plot.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QImage>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QToolButton>

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace commands = pongocad::core::commands;
using namespace pongocad::ui;

namespace {

/// Size in pixels of what is drawn in the view, at 4 pixels per mm.
QSize drawn(const model::Document& doc) {
    const auto& layout = doc.layouts().front();
    QImage paper{qRound(layout.width * 4.0), qRound(layout.height * 4.0), QImage::Format_RGB32};
    paper.fill(Qt::white);
    QPainter painter{&paper};
    paintPage(painter, doc, {layout, std::nullopt}, 4.0);
    painter.end();
    QRect found;
    for (int y = 0; y < paper.height(); ++y) {
        for (int x = 0; x < paper.width(); ++x) {
            if (const auto c = paper.pixelColor(x, y); c.red() > 150 && c.blue() < 100) {
                found = found.united(QRect{x, y, 1, 1});
            }
        }
    }
    return found.size();
}

} // namespace

TEST_CASE("An annotative block has the same size in viewports of two scales", "[ui][annotation][layout]") {
    model::Document doc;
    commands::UndoStack undo;
    doc.setAnnotation({.scale = 0.02});
    model::Entity circle;
    circle.geometry = geo::Circle{{0.0, 0.0}, 5.0};
    circle.color = model::ColorRgb{255, 0, 0};
    model::Insert insert{model::makeBlock("Znak", {}, {circle}, {.description = {}, .annotative = true}), {0.0, 0.0}, 50.0, 50.0, {}};
    insert.annotation.setScales({0.02, 0.01});
    insert.annotation.shown = 0.02;
    doc.addEntity(insert);
    undo.executeAndPush(commands::addLayout(doc, doc.makeLayout()), doc);
    const auto sizeAt = [&](double scale) {
        auto frame = doc.entities().back();
        auto& view = std::get<model::SheetView>(frame.geometry);
        view.scale = scale;
        view.viewCenter = {0.0, 0.0};
        doc.updateEntity(frame);
        return drawn(doc);
    };
    const auto first = sizeAt(0.02);
    CHECK(std::abs(first.width() - 40) <= 2);
    CHECK(std::abs(sizeAt(0.01).width() - first.width()) <= 1);
    CHECK(sizeAt(0.05).isEmpty()); // not one of its scales
}

TEST_CASE("The status bar shows and changes the annotation scale", "[ui][annotation]") {
    MainWindow window;
    const auto submit = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QString::fromUtf8(command)));
    };
    submit("NOWY");
    auto* scale = window.findChild<QToolButton*>(QStringLiteral("annoScale"));
    auto* visible = window.findChild<QToolButton*>(QStringLiteral("annoAllVisible"));
    auto* automatic = window.findChild<QToolButton*>(QStringLiteral("annoAutoScale"));
    REQUIRE(scale != nullptr);
    REQUIRE(visible != nullptr);
    REQUIRE(automatic != nullptr);
    CHECK(scale->text().contains(QStringLiteral("1:1 ")));
    CHECK_FALSE(scale->parentWidget()->isHidden());
    CHECK(visible->isChecked());
    CHECK_FALSE(automatic->isChecked());

    visible->click();
    CHECK_FALSE(visible->isChecked());
    submit("OPISYWIDOCZNE");
    CHECK(visible->isChecked());
    submit("OPISYAUTOSKALA");
    CHECK(automatic->isChecked());
    submit("COFNIJ");
    CHECK_FALSE(automatic->isChecked());

    submit("NOWYUKŁAD"); // a sheet is always 1:1
    auto* sheet = window.findChild<QToolButton*>(QStringLiteral("layoutTab1"));
    REQUIRE(sheet != nullptr);
    sheet->click();
    CHECK(scale->parentWidget()->isHidden());
}

TEST_CASE("The window of scales needs at least one", "[ui][annotation]") {
    ObjectScaleDialog dialog{model::Document{}.scales(), {0.02, 1.0 / 75.0}, 0.02};
    CHECK(dialog.scales().size() == 2);
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("objectScales"));
    REQUIRE(list != nullptr);
    CHECK(list->findItems(QStringLiteral("1:75"), Qt::MatchExactly).size() == 1);
    for (int i = 0; i < list->count(); ++i) {
        list->item(i)->setCheckState(Qt::Unchecked);
    }
    CHECK(dialog.scales().empty());
}

TEST_CASE("An annotative dimension style has no overall scale", "[ui][annotation][dimension]") {
    model::Document doc;
    DimensionStyleDialog dialog{doc};
    auto* annotative = dialog.findChild<QCheckBox*>(QStringLiteral("annotative"));
    auto* scale = dialog.findChild<QDoubleSpinBox*>(QStringLiteral("scale"));
    REQUIRE(annotative != nullptr);
    REQUIRE(scale != nullptr);
    CHECK(scale->isEnabled());
    annotative->setChecked(true);
    CHECK_FALSE(scale->isEnabled());
    CHECK(dialog.styles().styles.front().annotative);
}
