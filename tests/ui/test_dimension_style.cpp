#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/ui/DimensionStyleDialog.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QString>

using microcad::core::geometry::isClose;
using microcad::core::model::Document;
using microcad::ui::DimensionStyleDialog;

TEST_CASE("Dimension commands are available", "[ui][dimension]") {
    const microcad::ui::MainWindow window;
    for (const char* name : {"WYMIAR", "WYMLIN", "WYMNORM", "DIMRADIUS", "DDI", "WYMKĄT", "WYMBAZA", "WYMSZEREG", "STYLWYM"}) {
        INFO(name);
        CHECK(window.isCommandAvailable(QString::fromUtf8(name)));
    }
}

TEST_CASE("Style dialog edits only what the user touched", "[ui][dimension]") {
    Document doc;
    auto table = doc.dimensionStyles();
    table.styles[0].textGap = 0.123456789; // finer than the box shows
    doc.setDimensionStyles(table);

    DimensionStyleDialog dialog{doc};
    CHECK(dialog.styles() == doc.dimensionStyles());
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("scale"))->setValue(50.0);
    CHECK(isClose(dialog.styles().styles[0].scale, 50.0));
    CHECK(isClose(dialog.styles().styles[0].textGap, 0.123456789));
}

TEST_CASE("Style dialog adds a copy and makes it current", "[ui][dimension]") {
    const Document doc;
    DimensionStyleDialog dialog{doc};
    CHECK_FALSE(dialog.addStyle(QStringLiteral("  ")));
    CHECK_FALSE(dialog.addStyle(QStringLiteral("iso-25")));
    REQUIRE(dialog.addStyle(QStringLiteral("Budowlany")));
    dialog.findChild<QComboBox*>(QStringLiteral("arrow"))->setCurrentIndex(1);
    const auto table = dialog.styles();
    REQUIRE(table.styles.size() == 2);
    CHECK(table.current == 1);
    CHECK(table.styles[1].arrow == microcad::core::geometry::DimensionArrow::Oblique);
    CHECK(table.styles[0].arrow == microcad::core::geometry::DimensionArrow::ClosedFilled);
}
