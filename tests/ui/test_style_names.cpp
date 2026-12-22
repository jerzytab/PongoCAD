// The buttons of the style dialogs that rename and remove styles.

#include <microcad/core/commands/Command.hpp>
#include <microcad/ui/DimensionStyleDialog.hpp>
#include <microcad/ui/TableStyleDialog.hpp>
#include <microcad/ui/TextStyleDialog.hpp>

#include <QComboBox>
#include <QPushButton>

#include <catch2/catch_test_macros.hpp>

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
using namespace microcad::ui;

namespace {

QPushButton* button(const QDialog& dialog, const char* name) {
    return dialog.findChild<QPushButton*>(QLatin1String{name});
}

model::Document drawing() {
    model::Document doc;
    auto styles = doc.dimensionStyles();
    for (const char* name : {"Uzywany", "Zbedny"}) {
        styles.styles.push_back(styles.styles[0]);
        styles.styles.back().name = name;
    }
    doc.setDimensionStyles(styles);
    geo::Dimension d;
    d.second = {10, 0};
    d.style = styles.styles[1];
    doc.addEntity(d);
    return doc;
}

} // namespace

TEST_CASE("Style dialog removes only unused styles", "[ui][styles]") {
    const auto doc = drawing();
    DimensionStyleDialog dialog{doc};
    auto* list = dialog.findChild<QComboBox*>(QStringLiteral("dimensionStyle"));
    CHECK(button(dialog, "removeStyle")->isEnabled()); // ISO-25 is not used here

    list->setCurrentIndex(1);
    CHECK_FALSE(button(dialog, "removeStyle")->isEnabled());
    CHECK_FALSE(button(dialog, "removeStyle")->toolTip().isEmpty());
    CHECK_FALSE(dialog.removeStyle());

    list->setCurrentIndex(2);
    button(dialog, "removeStyle")->click();
    CHECK(list->count() == 2);
    CHECK(dialog.styles().styles.size() == 2);
    CHECK(dialog.styles().current == 0); // back to the one that was current
    CHECK(dialog.removeStyle());
    CHECK_FALSE(dialog.removeStyle()); // used, and the last one
    CHECK(dialog.renames().empty());
}

TEST_CASE("Style dialog renames styles of the drawing", "[ui][styles]") {
    auto doc = drawing();
    DimensionStyleDialog dialog{doc};
    dialog.findChild<QComboBox*>(QStringLiteral("dimensionStyle"))->setCurrentIndex(1);
    CHECK_FALSE(dialog.renameStyle(QStringLiteral(" ")));
    CHECK_FALSE(dialog.renameStyle(QStringLiteral("iso-25")));
    CHECK(dialog.renameStyle(QStringLiteral("UZYWANY"))); // only the case
    CHECK(dialog.renameStyle(QStringLiteral("Żelbet")));
    REQUIRE(dialog.addStyle(QStringLiteral("Uzywany"))); // the old name is free
    REQUIRE(dialog.renameStyle(QStringLiteral("Nowy"))); // new to the drawing: nothing to follow
    CHECK(dialog.renames() == model::StyleRenames{{"Uzywany", "Żelbet"}});

    microcad::core::commands::SetDimensionStylesCommand command{dialog.styles(), "STYLWYM", dialog.renames()};
    command.execute(doc);
    CHECK(std::get<geo::Dimension>(doc.entities()[0].geometry).style.name == "Żelbet");
    CHECK(doc.dimensionStyles().styles.size() == 4);
}

TEST_CASE("The style every drawing has keeps its name", "[ui][styles]") {
    const model::Document doc;
    TextStyleDialog texts{doc};
    TableStyleDialog tables{doc};
    for (const QDialog* dialog : {static_cast<const QDialog*>(&texts), static_cast<const QDialog*>(&tables)}) {
        CHECK_FALSE(button(*dialog, "renameStyle")->isEnabled());
        CHECK_FALSE(button(*dialog, "removeStyle")->isEnabled());
    }
    CHECK_FALSE(texts.renameStyle(QStringLiteral("Inny")));
    REQUIRE(texts.addStyle(QStringLiteral("Opis")));
    CHECK(texts.renameStyle(QStringLiteral("Notatki")));
    CHECK(texts.removeStyle());
    CHECK(texts.styles() == doc.textStyles());
}

TEST_CASE("Names of styles are locked while a block is edited", "[ui][styles]") {
    const auto doc = drawing();
    DimensionStyleDialog dialog{doc, nullptr, StyleNames::Locked};
    dialog.findChild<QComboBox*>(QStringLiteral("dimensionStyle"))->setCurrentIndex(2);
    CHECK_FALSE(dialog.renameStyle(QStringLiteral("Inny")));
    CHECK_FALSE(dialog.removeStyle());
    REQUIRE(dialog.addStyle(QStringLiteral("Nowy")));
    CHECK(dialog.renameStyle(QStringLiteral("Nowszy")));
}
