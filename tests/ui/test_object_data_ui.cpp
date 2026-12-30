// Sets of data in their window, and filling them in for objects in Properties.

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DataSetsDialog.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/PropertiesPanel.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <functional>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;
using model::DataKind;

namespace {

std::vector<model::DataSet> plot() {
    return {{"Plot", {{"Number", DataKind::Text, {}}, {"Area", DataKind::Number, {}}, {"Bought", DataKind::Date, {}},
                      {"Use", DataKind::Choice, {"field", "house"}}, {"Fenced", DataKind::Flag, {}}}}};
}

void press(QWidget& in, const char* name) {
    auto* button = in.findChild<QPushButton*>(QLatin1String{name});
    REQUIRE(button != nullptr);
    REQUIRE(button->isEnabled());
    button->click();
}

struct Opened {
    QTemporaryDir folder;
    MainWindow window;
    CanvasWidget* canvas{nullptr};
    std::vector<model::EntityId> ids{};

    Opened() {
        model::Document doc;
        doc.setDataSets(plot());
        for (int i = 0; i < 3; ++i) {
            ids.push_back(doc.addEntity(geo::Circle{{i * 50.0, 0}, 10.0}));
        }
        const auto path = folder.filePath(QStringLiteral("data.pongo"));
        REQUIRE(io::native::saveFile(doc, toPath(path)));
        REQUIRE(window.openDrawingFile(path));
        window.resize(1300, 850);
        window.show();
        canvas = window.findChild<CanvasWidget*>();
        REQUIRE(canvas != nullptr);
        run("_PROPERTIES");
        QApplication::processEvents();
        if (!panel().isVisible()) {
            run("_PROPERTIES");
        }
        select({ids[0], ids[1]});
    }

    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QCoreApplication::processEvents();
    }
    PropertiesPanel& panel() { return *window.findChild<PropertiesPanel*>(); }
    /// As it is saved.
    model::Document document() {
        run("_QSAVE");
        auto read = io::native::loadFile(toPath(folder.filePath(QStringLiteral("data.pongo"))));
        REQUIRE(read);
        return *std::move(read);
    }
    void select(const std::vector<model::EntityId>& chosen) {
        canvas->setSelection(chosen);
        static_cast<void>(canvas->grab()); // painting tells about the selection
        QApplication::processEvents();
    }
    template <typename T>
    T* editor(const char* field) {
        auto* found = qobject_cast<T*>(panel().editorFor(std::string{"data:Plot\x1f"} + field));
        REQUIRE(found != nullptr);
        return found;
    }
    void pick(const char* key, const QString& text) {
        auto* combo = qobject_cast<QComboBox*>(panel().editorFor(key));
        REQUIRE(combo != nullptr);
        const int at = combo->findText(text);
        REQUIRE(at >= 0);
        emit combo->activated(at);
        QApplication::processEvents();
    }
    void type(const char* field, const QString& text) {
        auto* edit = editor<QLineEdit>(field);
        edit->setText(text);
        edit->setModified(true);
        emit edit->editingFinished();
        QApplication::processEvents();
    }
    std::string value(std::size_t at, const char* field) {
        const auto data = document().findEntity(ids[at])->data;
        return data ? std::string{data->value("Plot", field)} : std::string{};
    }
};

} // namespace

TEST_CASE("Data are filled in for selected objects in Properties", "[ui][data]") {
    Opened o;
    CHECK(o.panel().editorFor(std::string{"data:Plot\x1f"} + "Number") == nullptr);
    CHECK(o.panel().editorFor("data_remove") == nullptr);
    o.pick("data_add", QStringLiteral("Plot"));

    o.type("Number", QStringLiteral("12/3"));
    o.type("Area", QStringLiteral("450,5"));
    o.type("Bought", QStringLiteral("30.12.2026"));
    CHECK(o.editor<QLineEdit>("Bought")->text() == QStringLiteral("2026-12-30"));
    o.editor<QCheckBox>("Fenced")->click();
    QApplication::processEvents();
    auto* use = o.editor<QComboBox>("Use");
    CHECK(use->count() == 3); // nothing, field, house
    emit use->textActivated(QStringLiteral("house"));
    QApplication::processEvents();
    for (const std::size_t i : {0U, 1U}) {
        CHECK(o.value(i, "Number") == "12/3");
        CHECK(o.value(i, "Area") == "450.5");
        CHECK(o.value(i, "Bought") == "2026-12-30");
        CHECK(o.value(i, "Fenced") == "1");
        CHECK(o.value(i, "Use") == "house");
    }
    CHECK(o.document().findEntity(o.ids[2])->data == nullptr);

    o.type("Area", QStringLiteral("large")); // the old value stays and is shown again
    CHECK(o.editor<QLineEdit>("Area")->text() == QStringLiteral("450.5"));

    o.select({o.ids[0]});
    o.type("Number", QStringLiteral("13"));
    o.select({o.ids[0], o.ids[1]});
    CHECK(o.editor<QLineEdit>("Number")->text().isEmpty());
    CHECK_FALSE(o.editor<QLineEdit>("Number")->placeholderText().isEmpty()); // they differ

    o.pick("data_remove", QStringLiteral("Plot"));
    CHECK(o.document().findEntity(o.ids[0])->data == nullptr);
    o.run("_U");
    CHECK(o.value(0, "Number") == "13");
}

TEST_CASE("Sets of data are made and changed in their window", "[ui][data]") {
    DataSetsDialog dialog{plot()};
    auto* list = dialog.findChild<QListWidget*>(QStringLiteral("dataSets"));
    auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("dataFields"));
    auto* message = dialog.findChild<QLabel*>(QStringLiteral("dataMessage"));
    REQUIRE(table->rowCount() == 5);
    list->item(0)->setText(QStringLiteral("Parcel"));
    table->item(0, 0)->setText(QStringLiteral(" No  1 "));
    table->selectRow(1);
    press(dialog, "dataFieldUp");
    CHECK(table->currentRow() == 0);
    table->selectRow(2);
    press(dialog, "dataFieldRemove");
    press(dialog, "dataFieldAdd");
    CHECK(table->rowCount() == 5);
    table->item(4, 0)->setText(QStringLiteral("Soil"));
    auto* kinds = qobject_cast<QComboBox*>(table->cellWidget(4, 1));
    kinds->setCurrentIndex(static_cast<int>(DataKind::Choice));
    emit kinds->activated(static_cast<int>(DataKind::Choice));
    QApplication::processEvents();

    dialog.accept(); // the list has no items yet
    CHECK(dialog.result() != QDialog::Accepted);
    CHECK(message->text().contains(QStringLiteral("Soil")));
    table->item(4, 2)->setText(QStringLiteral("sand; clay ;; sand"));

    press(dialog, "dataSetAdd");
    REQUIRE(list->count() == 2);
    list->item(1)->setText(QStringLiteral("Parcel"));
    dialog.accept(); // the same name twice
    CHECK(dialog.result() != QDialog::Accepted);
    list->item(1)->setText(QStringLiteral("Pipe"));
    dialog.accept();
    CHECK(dialog.result() == QDialog::Accepted);

    const auto& sets = dialog.sets();
    REQUIRE(sets.size() == 2);
    CHECK(sets[0].was == "Plot");
    CHECK(sets[0].now.name == "Parcel");
    REQUIRE(sets[0].now.fields.size() == 5);
    CHECK(sets[0].now.fields[0].name == "Area");
    CHECK(sets[0].fieldsWere[0] == "Area");
    CHECK(sets[0].now.fields[1].name == "No 1");
    CHECK(sets[0].fieldsWere[1] == "Number");
    CHECK(sets[0].now.fields[4].options == std::vector<std::string>{"sand", "clay"});
    CHECK_FALSE(sets[0].fieldsWere[4]);
    CHECK_FALSE(sets[1].was);
}

TEST_CASE("DATASETS changes the sets of the drawing", "[ui][data]") {
    Opened o;
    o.pick("data_add", QStringLiteral("Plot"));
    o.type("Number", QStringLiteral("7"));
    QTimer::singleShot(0, [] {
        auto* dialog = qobject_cast<DataSetsDialog*>(QApplication::activeModalWidget());
        REQUIRE(dialog != nullptr);
        dialog->findChild<QListWidget*>(QStringLiteral("dataSets"))->item(0)->setText(QStringLiteral("Parcel"));
        dialog->accept();
    });
    o.run("_DATASETS");
    CHECK(o.document().dataSets().front().name == "Parcel");
    CHECK(o.document().findEntity(o.ids[0])->data->value("Parcel", "Number") == "7");
    o.run("_U");
    CHECK(o.value(0, "Number") == "7");
}
