// DWGPROPS: colours of the canvas and the description of the project.

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasColors.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ProjectDialog.hpp>
#include <pongocad/ui/Theme.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QImage>
#include <QLineEdit>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdint>
#include <cstdlib>
#include <memory>
#include <optional>

namespace {

namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;
namespace ui = pongocad::ui;

/// Whatever a test leaves in the settings.
struct CleanDefaults {
    CleanDefaults() { ui::DefaultCanvasColors{}.save(); }
    ~CleanDefaults() { ui::DefaultCanvasColors{}.save(); }
};

int pixelsLike(const QImage& image, const QColor& color) {
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            const QColor c = image.pixelColor(x, y);
            count += std::abs(c.red() - color.red()) < 40 && std::abs(c.green() - color.green()) < 40
                && std::abs(c.blue() - color.blue()) < 40;
        }
    }
    return count;
}

} // namespace

TEST_CASE("Project settings are kept in the file", "[ui][project]") {
    model::Document document;
    CHECK(native::serialize(document).find("\"project\"") == std::string::npos);
    const model::ProjectSettings project{"Osiedle \"Północ\"", "Jan", "pierwsza\ndruga", geo::Rgb{251, 246, 230}, geo::Rgb{1, 2, 3}};
    document.setProject(project);
    const auto text = native::serialize(document);
    const auto back = native::deserialize(text);
    REQUIRE(back);
    CHECK(back->project() == project);

    document.setProject({.title = "sam tytuł"});
    CHECK(native::deserialize(native::serialize(document))->project() == document.project());

    auto broken = QString::fromStdString(text);
    broken.replace(QStringLiteral("251"), QStringLiteral("2510"));
    CHECK_FALSE(native::deserialize(broken.toStdString()));
}

TEST_CASE("Colours of the canvas come from the project, then from the program", "[ui][project]") {
    const geo::Rgb white{255, 255, 255};
    const geo::Rgb red{255, 0, 0};
    const auto plain = ui::CanvasColors::of({}, {});
    CHECK(plain.background == ui::CadPalette::kCanvasBg);
    CHECK(plain.gridMajor == ui::CadPalette::kGridMajor);
    const auto program = ui::CanvasColors::of({}, {white, red});
    CHECK(program.background == QColor{Qt::white});
    CHECK(program.gridMajor == QColor{Qt::red});
    // The grid of the program goes with its background only.
    const auto own = ui::CanvasColors::of({.background = geo::Rgb{0, 0, 0}}, {white, red});
    CHECK(own.background == QColor{Qt::black});
    CHECK(own.gridMajor != QColor{Qt::red});
    CHECK(ui::isLight(Qt::white));
    CHECK_FALSE(ui::isLight(ui::CadPalette::kCanvasBg));
}

TEST_CASE("The block editor has a background of its own", "[ui][project][block]") {
    for (const int gray : {0, 0x1e, 90, 130, 139, 140, 200, 255}) {
        CAPTURE(gray);
        const auto level = static_cast<std::uint8_t>(gray);
        const model::ProjectSettings project{.background = geo::Rgb{level, level, level}};
        const auto editor = ui::CanvasColors::ofBlockEditor(project, {}).background;
        CHECK(std::abs(qGray(editor.rgb()) - gray) >= 25);
        CHECK(ui::isLight(editor) == (gray >= 140)); // lines keep their colours
    }
    const ui::DefaultCanvasColors chosen{.blockEditor = geo::Rgb{255, 0, 0}};
    CHECK(ui::CanvasColors::ofBlockEditor({}, chosen).background == QColor{Qt::red});
    CHECK(ui::CanvasColors::of({}, chosen).background == ui::CadPalette::kCanvasBg);

    model::Document document;
    ui::CanvasWidget canvas;
    pongocad::core::commands::UndoStack undo;
    canvas.setDocumentAndUndoStack(&document, &undo);
    const auto usual = canvas.colors().background;
    document.setBlockBehavior(model::BlockBehavior{});
    CHECK(canvas.colors().background != usual);
    document.setBlockBehavior(std::nullopt);
    CHECK(canvas.colors().background == usual);
}

TEST_CASE("Choosing colours in the project window", "[ui][project]") {
    ui::ProjectDialog dialog{{.title = "A"}, {}, {}};
    auto* background = dialog.findChild<QComboBox*>(QStringLiteral("projectBackground"));
    auto* grid = dialog.findChild<QComboBox*>(QStringLiteral("projectGrid"));
    auto* remember = dialog.findChild<QCheckBox*>(QStringLiteral("projectRemember"));
    REQUIRE((background && grid && remember));
    CHECK(dialog.project() == model::ProjectSettings{.title = "A"});
    CHECK_FALSE(remember->isEnabled());

    background->setCurrentText(QStringLiteral("Biały"));
    CHECK(dialog.project().background == geo::Rgb{255, 255, 255});
    CHECK_FALSE(dialog.newDefaults());

    int asked = 0;
    dialog.askColor = [&](const QColor&) { ++asked; return QColor{10, 20, 30}; };
    background->setCurrentIndex(background->count() - 1);
    CHECK(asked == 1);
    CHECK(dialog.project().background == geo::Rgb{10, 20, 30});
    dialog.askColor = [&](const QColor& now) { ++asked; CHECK(now == QColor{10, 20, 30}); return QColor{}; }; // cancelled
    background->setCurrentIndex(background->count() - 1);
    CHECK(asked == 2);
    CHECK(dialog.project().background == geo::Rgb{10, 20, 30});

    dialog.askColor = [](const QColor&) { return QColor{70, 80, 90}; };
    grid->setCurrentIndex(grid->count() - 1);
    CHECK(dialog.project().grid == geo::Rgb{70, 80, 90});
    remember->setChecked(true);
    REQUIRE(dialog.newDefaults());
    CHECK(dialog.newDefaults()->background == geo::Rgb{10, 20, 30});
    background->setCurrentIndex(0);
    CHECK_FALSE(dialog.newDefaults());

    // Colours not in the list are there when the window opens again.
    const model::ProjectSettings own{{}, {}, {}, geo::Rgb{9, 8, 7}, geo::Rgb{6, 5, 4}};
    CHECK(ui::ProjectDialog{own, {}, {}}.project() == own);
}

TEST_CASE("The window changes the background as one step", "[ui][project]") {
    const CleanDefaults clean;
    QTemporaryDir folder;
    const auto path = ui::toPath(folder.filePath(QStringLiteral("a.pongo")));
    {
        model::Document drawing;
        auto layers = drawing.layers();
        layers.front().lineweight = model::Lineweight{100}; // thin lines are grey at the edges
        drawing.setLayers(layers, drawing.activeLayerId());
        drawing.addEntity(geo::LineSegment{{-50.0, 13.0}, {50.0, 13.0}});
        REQUIRE(ui::saveDrawing(drawing, path));
    }
    ui::MainWindow window;
    window.resize(1200, 800);
    REQUIRE(window.openDrawingFile(ui::toQString(path)));
    window.show();
    auto* canvas = window.findChild<ui::CanvasWidget*>();
    REQUIRE(canvas != nullptr);
    canvas->zoomExtents();
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    };
    const auto choose = [&](const char* color, bool remember) {
        bool shown = false;
        QTimer::singleShot(0, &window, [&] {
            auto* dialog = qobject_cast<ui::ProjectDialog*>(QApplication::activeModalWidget());
            if (dialog != nullptr) {
                shown = true;
                dialog->findChild<QComboBox*>(QStringLiteral("projectBackground"))->setCurrentText(QString::fromUtf8(color));
                dialog->findChild<QCheckBox*>(QStringLiteral("projectRemember"))->setChecked(remember);
                dialog->accept();
            }
        });
        run("WŁAŚCIWOŚCIRYS");
        CHECK(shown);
    };
    const auto corner = [&] { return canvas->grab().toImage().pixelColor(3, 60); };
    const auto dark = canvas->colors().background;
    CHECK(dark == ui::CadPalette::kCanvasBg);

    choose("Biały", false);
    CHECK(canvas->colors().background == QColor{Qt::white});
    CHECK(window.isWindowModified());
    const auto image = canvas->grab().toImage();
    CHECK(pixelsLike(image, Qt::white) > image.width() * image.height() / 2);
    CHECK(pixelsLike(image, Qt::black) > 1000); // the white line

    run("ZAPISZ");
    CHECK(ui::loadDrawing(path)->document.project().background == geo::Rgb{255, 255, 255});
    run("COFNIJ");
    CHECK(canvas->colors().background == dark);
    CHECK(pixelsLike(canvas->grab().toImage(), Qt::white) < 5000);
    CHECK(corner().lightness() < 60);

    // Other drawings take the colours only when asked to.
    run("NOWY");
    CHECK(canvas->colors().background == dark);
    choose("Kremowy", true);
    run("NOWY");
    CHECK(canvas->colors().background == QColor{0xfb, 0xf6, 0xe6});
    CHECK(ui::DefaultCanvasColors::load().background == geo::Rgb{0xfb, 0xf6, 0xe6});
}
