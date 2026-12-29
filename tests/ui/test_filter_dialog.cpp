#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/ui/FilterDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QComboBox>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QTimer>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;
using Ids = std::vector<model::EntityId>;

namespace {

struct Opened {
    FilterDialog dialog;

    template <typename Widget>
    Widget* find(const char* name) {
        auto* widget = dialog.findChild<Widget*>(QString::fromLatin1(name));
        REQUIRE(widget != nullptr);
        return widget;
    }
    void click(const char* name) { find<QPushButton>(name)->click(); }
    void choose(const QString& property, int comparison, const QString& value) {
        auto* box = find<QComboBox>("filterProperty");
        REQUIRE(box->findText(property) >= 0);
        box->setCurrentIndex(box->findText(property));
        find<QComboBox>("filterComparison")->setCurrentIndex(comparison);
        find<QComboBox>("filterValue")->setCurrentText(value);
    }
};

} // namespace

TEST_CASE("Filters are kept as text", "[ui][filter]") {
    const std::vector<tools::ObjectFilter> filters{
        {.name = "Osie",
         .anyIsEnough = true,
         .conditions = {{.key = "layer", .label = "Layer", .value = std::string{"O*"}},
                        {.key = "radius", .label = "Radius", .comparison = tools::FilterComparison::GreaterOrEqual, .value = 50.5}}},
    };
    CHECK(filtersFromJson(filtersToJson(filters)) == filters);
    CHECK(filtersFromJson("broken").empty());
    CHECK(filtersFromJson(R"([{"name":"a","conditions":[{"key":"x","is":"~","value":1}]}])").empty());
}

TEST_CASE("A filter is put together, saved and used again", "[ui][filter]") {
    QSettings{}.remove(QStringLiteral("filters"));
    model::Document doc;
    const auto small = doc.addEntity(geo::Circle{{0, 0}, 20});
    const auto large = doc.addEntity(geo::Circle{{0, 0}, 80});
    doc.addEntity(geo::LineSegment{{0, 0}, {50, 0}});
    {
        Opened own{{doc, {small}}};
        CHECK_FALSE(own.find<QPushButton>("filterSave")->isEnabled());
        own.choose(QStringLiteral("Typ obiektu"), 0, QStringLiteral("Okrąg"));
        own.click("filterAdd");
        CHECK(own.dialog.found() == Ids{small, large});
        own.click("filterAdd"); // the same one is not added twice
        CHECK(own.find<QListWidget>("filterConditions")->count() == 1);
        own.choose(QStringLiteral("Promień"), 2, QStringLiteral("50,5"));
        own.click("filterAdd");
        CHECK(own.dialog.found() == Ids{large});
        CHECK(own.find<QLabel>("filterResult")->text().endsWith(QStringLiteral("1")));

        auto* scope = own.find<QComboBox>("filterScope");
        scope->setCurrentIndex(1);
        CHECK(own.dialog.found().empty());
        scope->setCurrentIndex(2);
        CHECK(own.dialog.found() == Ids{small, large});

        QTimer::singleShot(0, &own.dialog, [] {
            auto* asked = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            REQUIRE(asked != nullptr);
            asked->setTextValue(QStringLiteral("Duże"));
            asked->accept();
        });
        own.click("filterSave");
    }
    Opened again{{doc, {}}};
    auto* saved = again.find<QComboBox>("filterSaved");
    REQUIRE(saved->count() == 2);
    saved->setCurrentIndex(1);
    emit saved->activated(1);
    CHECK(again.dialog.found() == Ids{large});

    // A condition is changed and removed.
    auto* list = again.find<QListWidget>("filterConditions");
    list->setCurrentRow(1);
    CHECK(again.find<QComboBox>("filterProperty")->currentText() == QStringLiteral("Promień"));
    again.find<QComboBox>("filterComparison")->setCurrentIndex(4);
    again.click("filterChange");
    CHECK(again.dialog.found() == Ids{small});
    list->setCurrentRow(1);
    again.click("filterRemove");
    list->setCurrentRow(0);
    again.click("filterRemove");
    CHECK(again.dialog.found().empty());
    QSettings{}.remove(QStringLiteral("filters"));
}
