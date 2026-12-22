// Stage 6: the WŁAŚCIWOŚCI palette and SZYBKIWYBÓR.

#include <microcad/core/geometry/Primitives.hpp>
#include <microcad/core/model/Document.hpp>
#include <microcad/tools/EntityProperties.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/PropertiesPanel.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QComboBox>
#include <QCoreApplication>
#include <QLabel>
#include <QLineEdit>
#include <QSettings>

#include <string>
#include <variant>
#include <vector>

namespace {

namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
using microcad::tools::PropertyValue;
using microcad::ui::PropertiesPanel;

/// Types a command as on the command line (the slot is private).
void submit(microcad::ui::MainWindow& window, const QString& command) {
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, command));
}

struct Edit {
    std::string key;
    PropertyValue value;
};

} // namespace

TEST_CASE("The palette shows a circle and reports a typed radius", "[ui][properties]") {
    model::Document doc;
    const std::vector ids{doc.addEntity(geo::Circle{{1.0, 2.0}, 3.0})};
    PropertiesPanel panel;
    std::vector<Edit> edits;
    panel.setEditCallback([&](const std::string& key, const PropertyValue& value) { edits.push_back({key, value}); });

    panel.showSheet(doc, microcad::tools::describeSelection(doc, ids));
    CHECK(panel.title() == QStringLiteral("Okrąg"));
    auto* radius = qobject_cast<QLineEdit*>(panel.editorFor("radius"));
    REQUIRE(radius != nullptr);
    CHECK(radius->text() == QStringLiteral("3.0000"));
    CHECK(qobject_cast<QLabel*>(panel.editorFor("circumference")) == nullptr); // editable
    CHECK(qobject_cast<QComboBox*>(panel.editorFor("layer")) != nullptr);

    radius->setText(QStringLiteral("4,5")); // a Polish decimal comma is fine
    radius->setModified(true);
    emit radius->editingFinished();
    REQUIRE(edits.size() == 1);
    CHECK(edits[0].key == "radius");
    CHECK(std::get<double>(edits[0].value) == 4.5);

    // Rebuilding from inside the callback must not delete the editor in use.
    panel.showSheet(doc, microcad::tools::describeSelection(doc, {}));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK(panel.title() == QStringLiteral("Brak wyboru"));
    CHECK(panel.editorFor("radius") == nullptr);
}

TEST_CASE("PROPERTIES and QSELECT are working commands", "[ui][properties]") {
    QSettings{}.remove(QStringLiteral("files/recent"));
    microcad::ui::MainWindow window;
    CHECK(window.isCommandAvailable(QStringLiteral("WŁAŚCIWOŚCI")));
    CHECK(window.isCommandAvailable(QStringLiteral("PROPERTIES")));
    CHECK(window.isCommandAvailable(QStringLiteral("SZYBKIWYBÓR")));
    CHECK(window.isCommandAvailable(QStringLiteral("QSELECT")));

    auto* panel = window.findChild<PropertiesPanel*>();
    REQUIRE(panel != nullptr);
    window.show();
    submit(window, QStringLiteral("NOWY"));
    CHECK_FALSE(panel->isVisible());
    submit(window, QStringLiteral("PR"));
    CHECK(panel->isVisible());
    submit(window, QStringLiteral("WŁAŚCIWOŚCI"));
    CHECK_FALSE(panel->isVisible());
}
