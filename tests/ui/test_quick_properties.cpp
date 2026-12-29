#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/QuickPropertiesPanel.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMouseEvent>
#include <QTemporaryDir>
#include <QToolButton>

using namespace pongocad;
using namespace pongocad::ui;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

struct Opened {
    QTemporaryDir folder;
    MainWindow window;
    CanvasWidget* canvas{nullptr};
    QuickPropertiesPanel* panel{nullptr};

    explicit Opened(const model::Document& doc) {
        const auto path = folder.filePath(QStringLiteral("quick.pongo"));
        REQUIRE(io::native::saveFile(doc, toPath(path)));
        REQUIRE(window.openDrawingFile(path));
        canvas = window.findChild<CanvasWidget*>();
        panel = window.findChild<QuickPropertiesPanel*>();
        REQUIRE(panel != nullptr);
        canvas->resize(900, 700);
        settle();
        canvas->zoomExtents();
        canvas->setQuickPropertiesShown(true);
        settle();
    }
    ~Opened() { canvas->setQuickPropertiesShown(false); }
    void settle() {
        for (int i = 0; i < 2; ++i) {
            static_cast<void>(canvas->grab()); // a window that is not shown is not painted otherwise
            QCoreApplication::processEvents();
        }
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        settle();
    }
    void select(const std::vector<model::EntityId>& ids) {
        canvas->setSelection(ids);
        settle();
    }
};

} // namespace

TEST_CASE("Quick properties show and change what is selected", "[ui][quickproperties]") {
    model::Document doc;
    const auto circle = doc.addEntity(geo::Circle{{0, 0}, 10});
    const auto line = doc.addEntity(geo::LineSegment{{100, 0}, {150, 0}});
    Opened own{doc};
    CHECK(own.panel->isHidden());

    own.select({circle});
    REQUIRE_FALSE(own.panel->isHidden());
    CHECK(own.panel->findChild<QLabel*>("quickPropertiesTitle")->text() == QStringLiteral("Okrąg"));
    CHECK(own.panel->findChild<QWidget*>("prop:layer") != nullptr);
    CHECK(own.panel->findChild<QWidget*>("prop:center.x") == nullptr); // only in the palette
    CHECK(own.canvas->rect().contains(own.panel->geometry()));
    CHECK_FALSE(own.panel->geometry().intersects(own.canvas->selectedArea()));

    auto* radius = own.panel->findChild<QLineEdit*>("prop:radius");
    REQUIRE(radius != nullptr);
    radius->setText(QStringLiteral("12,5"));
    radius->setModified(true);
    emit radius->editingFinished();
    own.settle();
    CHECK(own.panel->findChild<QLineEdit*>("prop:radius")->text() == QStringLiteral("12.5000"));

    own.select({line});
    CHECK(own.panel->findChild<QWidget*>("prop:radius") == nullptr);
    CHECK(own.panel->findChild<QWidget*>("prop:length") != nullptr);

    // A command has the canvas for itself.
    own.canvas->startDrawTool(ActiveDrawTool::Line);
    own.settle();
    CHECK(own.panel->isHidden());
    own.canvas->cancelActiveTool();

    own.select({circle, line});
    CHECK_FALSE(own.panel->isHidden());
    own.select({});
    CHECK(own.panel->isHidden());
}

TEST_CASE("Quick properties are closed, moved and switched off", "[ui][quickproperties]") {
    model::Document doc;
    const auto circle = doc.addEntity(geo::Circle{{0, 0}, 10});
    const auto line = doc.addEntity(geo::LineSegment{{100, 0}, {150, 0}});
    Opened own{doc};
    own.select({circle});
    own.panel->findChild<QToolButton*>("quickPropertiesClose")->click();
    own.settle();
    CHECK(own.panel->isHidden());
    own.select({line});
    REQUIRE_FALSE(own.panel->isHidden());

    QKeyEvent escape{QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier};
    QCoreApplication::sendEvent(own.panel, &escape);
    own.settle();
    CHECK(own.panel->isHidden());
    CHECK(own.canvas->selectedEntityIds().size() == 1); // the key was for the window

    own.select({circle});
    QMouseEvent press{QEvent::MouseButtonPress, {20, 10}, own.panel->mapToGlobal(QPointF{20, 10}), Qt::LeftButton, Qt::LeftButton, {}};
    QCoreApplication::sendEvent(own.panel, &press);
    const QPointF to = QPointF{50, 60} - QPointF{own.panel->pos()} + QPointF{20, 10};
    QMouseEvent drag{QEvent::MouseMove, to, own.panel->mapToGlobal(to), Qt::NoButton, Qt::LeftButton, {}};
    QCoreApplication::sendEvent(own.panel, &drag);
    CHECK(own.panel->pos() == QPoint{50, 60});
    own.select({line});
    CHECK(own.panel->pos() == QPoint{50, 60});

    own.run("SZYBKIEWŁAŚCIWOŚCI");
    CHECK(own.panel->isHidden());
    own.run("_QUICKPROPERTIES");
    CHECK_FALSE(own.panel->isHidden());
}
