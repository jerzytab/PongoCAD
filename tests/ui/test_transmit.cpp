// ETRANSMIT and AUDIT.

#include <pongocad/core/commands/Images.hpp>
#include <pongocad/core/commands/References.hpp>
#include <pongocad/core/model/References.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/Transmit.hpp>
#include <pongocad/ui/TransmitDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QMessageBox>
#include <QProcess>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>

#include <algorithm>
#include <memory>
#include <span>

namespace commands = pongocad::core::commands;
namespace geo = pongocad::core::geometry;
namespace model = pongocad::core::model;
namespace native = pongocad::io::native;
namespace ui = pongocad::ui;

namespace {

quint32 number(const QByteArray& bytes, qsizetype at, int size) {
    quint32 out = 0;
    for (int i = size - 1; i >= 0; --i) {
        out = out * 256 + static_cast<unsigned char>(bytes[at + i]);
    }
    return out;
}

/// The names in the package.
QStringList namesIn(const QString& zip) {
    QFile file{zip};
    REQUIRE(file.open(QIODevice::ReadOnly));
    const auto bytes = file.readAll();
    QStringList names;
    qsizetype at = 0;
    while (number(bytes, at, 4) == 0x04034B50U) {
        const auto length = static_cast<qsizetype>(number(bytes, at + 26, 2));
        names << QString::fromUtf8(bytes.mid(at + 30, length));
        at += 30 + length + static_cast<qsizetype>(number(bytes, at + 18, 4));
    }
    CHECK(number(bytes, at, 4) == 0x02014B50U);
    CHECK(number(bytes, bytes.size() - 22, 4) == 0x06054B50U);
    CHECK(number(bytes, bytes.size() - 12, 2) == static_cast<quint32>(names.size()));
    return names;
}

#ifdef Q_OS_WIN
/// The addresses in a drawing of the package, unpacked by Windows.
QStringList addressesIn(const QString& zip, const QString& name) {
    QTemporaryDir folder;
    const auto tar = qEnvironmentVariable("SystemRoot") + QStringLiteral("/System32/tar.exe");
    REQUIRE(QProcess::execute(tar, {QStringLiteral("-xf"), zip, QStringLiteral("-C"), folder.path()}) == 0);
    const auto loaded = native::loadFile(ui::toPath(folder.filePath(name)));
    REQUIRE(loaded);
    QStringList addresses;
    for (const auto& entity : loaded->entities()) {
        if (entity.hyperlink) {
            addresses << QString::fromStdString(entity.hyperlink->address);
        }
    }
    return addresses;
}
#endif

std::filesystem::path pathOf(const QString& path) { return ui::toPath(path); }

/// A plan over a map, which has a photo of its own, and with a photo of the same name.
struct Project {
    QTemporaryDir folder;
    model::Document plan;

    [[nodiscard]] QString path(const char* name) const { return folder.filePath(QString::fromUtf8(name)); }

    Project() {
        REQUIRE(QDir{folder.path()}.mkpath(QStringLiteral("maps")));
        QImage picture{20, 10, QImage::Format_RGB32};
        picture.fill(Qt::red);
        REQUIRE(picture.save(path("photo.png")));
        picture.fill(Qt::blue);
        REQUIRE(picture.save(path("maps/photo.png")));

        model::Document map;
        map.addEntity(geo::LineSegment{{0, 0}, {100, 50}});
        attach(map, "maps/photo.png");
        REQUIRE(native::saveFile(map, pathOf(path("maps/mapa ż.pongo"))));

        attach(plan, "photo.png");
        commands::AttachReferenceCommand{"mapa", path("maps/mapa ż.pongo").toStdString(), std::make_shared<model::Document>(map), {}}.execute(plan);
    }
    [[nodiscard]] ui::TransmitDrawing drawing() const { return {plan, QStringLiteral("Plan"), path("Plan.pongo")}; }
    void write(const char* name) const {
        QFile file{path(name)};
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write("text");
    }
    static void link(model::Document& to, const QString& address) {
        const auto id = to.addEntity(geo::Circle{{0, 0}, 5});
        commands::setHyperlink(to, std::span{&id, 1}, std::make_shared<model::Hyperlink>(model::Hyperlink{address.toStdString(), {}, {}}))->execute(to);
    }
    void attach(model::Document& to, const char* name) const {
        model::RasterImage image;
        image.file = path(name).toStdString();
        image.pixelsWide = 20;
        image.pixelsHigh = 10;
        image.u = {40, 0};
        image.v = {0, 30}; // not in its proportions
        commands::attachImage(to, image, false)->execute(to);
    }
};

} // namespace

TEST_CASE("A package has the files of attached drawings too", "[ui][transmit]") {
    const Project project;
    const auto files = ui::filesToTransmit(project.drawing());
    REQUIRE(files.size() == 3);
    CHECK(files[0].name == QString::fromUtf8("mapa ż.pongo"));
    CHECK(files[0].drawing.has_value());
    CHECK(files[1].name == QStringLiteral("photo.png"));
    CHECK(files[2].name == QStringLiteral("photo (2).png"));

    const auto zip = project.path("plan.zip");
    REQUIRE(ui::writeTransmitPackage(zip, project.drawing(), files, {.dxf = true}));
    CHECK(namesIn(zip) == QStringList{
        QStringLiteral("Plan.pongo"), QString::fromUtf8("mapa ż.pongo"), QStringLiteral("photo.png"), QStringLiteral("photo (2).png"),
        QStringLiteral("Plan.dxf")
    });
}

TEST_CASE("A drawing with bare names finds its files in any folder", "[ui][transmit]") {
    const Project project;
    model::Document moved;
    model::RasterImage image;
    image.file = "photo.png";
    image.pixelsWide = 20;
    image.pixelsHigh = 10;
    commands::attachImage(moved, image, false)->execute(moved);
    REQUIRE(native::saveFile(moved, pathOf(project.path("maps/moved.pongo"))));
    const auto loaded = ui::loadDrawing(pathOf(project.path("maps/moved.pongo")));
    REQUIRE(loaded);
    CHECK(loaded->missingReferences.isEmpty());
    CHECK(commands::imageFiles(loaded->document).front().file == project.path("maps/photo.png").toStdString());
}

TEST_CASE("Missing files are named and left out of the package", "[ui][transmit]") {
    const Project project;
    REQUIRE(QFile::remove(project.path("photo.png")));
    const auto files = ui::filesToTransmit(project.drawing());
    CHECK(std::ranges::count(files, true, &ui::TransmitFile::missing) == 1);
    const auto zip = project.path("plan.zip");
    REQUIRE(ui::writeTransmitPackage(zip, project.drawing(), files, {}));
    CHECK(namesIn(zip).size() == 3);
}

TEST_CASE("AUDIT asks before it deletes", "[ui][audit]") {
    QTemporaryDir folder;
    model::Document document;
    document.addEntity(geo::Circle{{0, 0}, 5});
    document.addEntity(geo::Circle{{0, 0}, 5});
    document.addEntity(geo::LineSegment{{1, 1}, {1, 1}});
    const auto path = folder.filePath(QStringLiteral("faults.pongo"));
    REQUIRE(native::saveFile(document, pathOf(path)));
    ui::MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    const auto run = [&](const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
    };
    const auto answer = [&](bool removing) {
        bool asked = false;
        QTimer::singleShot(0, [&] {
            auto* question = window.findChild<QMessageBox*>();
            REQUIRE(question != nullptr);
            asked = true;
            for (auto* button : question->buttons()) {
                if (button->property("audit").toBool() == removing) {
                    button->click();
                    return;
                }
            }
        });
        run("SPRAWDŹ");
        CHECK(asked);
    };
    const auto count = [&] {
        REQUIRE(window.exportDxf(folder.filePath(QStringLiteral("now.dxf"))));
        return ui::loadDrawing(pathOf(folder.filePath(QStringLiteral("now.dxf"))))->document.entityCount();
    };
    answer(false);
    CHECK(count() == 3);
    answer(true);
    CHECK(count() == 1);
    run("SPRAWDŹ"); // nothing left to ask about
    run("COFNIJ");
    CHECK(count() == 3);
}

TEST_CASE("A package has the files that hyperlinks lead to", "[ui][transmit][hyperlink]") {
    Project project;
    REQUIRE(QDir{project.folder.path()}.mkpath(QStringLiteral("docs")));
    for (const auto* name : {"docs/karta.pdf", "tool.exe"}) {
        project.write(name);
    }
    QTemporaryDir away;
    const auto outside = away.filePath(QStringLiteral("secret.pdf"));
    REQUIRE(QFile::copy(project.path("tool.exe"), outside));
    model::Document detail; // linked, with a picture of its own
    project.attach(detail, "docs/detail.png");
    REQUIRE(QFile::copy(project.path("photo.png"), project.path("docs/detail.png")));
    Project::link(detail, project.path("Plan.pongo"));
    REQUIRE(native::saveFile(detail, pathOf(project.path("docs/detail.pongo"))));

    for (const auto& address : {QStringLiteral("docs/karta.pdf"), project.path("docs/karta.pdf"), QStringLiteral("https://example.com/a"),
                                QStringLiteral("docs/detail.pongo"), QStringLiteral("tool.exe"), outside, QStringLiteral("gone.pdf"),
                                QStringLiteral("//server.invalid/a/b.pdf"), QStringLiteral("docs"), project.path("photo.png")}) {
        Project::link(project.plan, address);
    }
    auto files = ui::filesToTransmit(project.drawing());
    const auto named = [&](const char* name) -> ui::TransmitFile& {
        const auto file = std::ranges::find(files, QString::fromUtf8(name), &ui::TransmitFile::name);
        REQUIRE(file != files.end());
        return *file;
    };
    CHECK(files.size() == 10); // the three attached, six linked and the picture of one
    CHECK(named("photo.png").kind == ui::TransmitFile::Kind::Image);
    CHECK(named("karta.pdf").chosen);
    CHECK(named("detail.pongo").chosen);
    CHECK_FALSE(named("tool.exe").chosen);
    CHECK_FALSE(named("secret.pdf").chosen);
    CHECK_FALSE(named("b.pdf").chosen);
    CHECK(named("b.pdf").network);
    CHECK_FALSE(named("b.pdf").missing); // not looked at
    CHECK(named("gone.pdf").missing);
    CHECK(ui::goesIntoPackage(files, named("detail.png")));

    const auto zip = project.path("plan.zip");
    REQUIRE(ui::writeTransmitPackage(zip, project.drawing(), files, {}));
    const auto names = namesIn(zip);
    CHECK(names.size() == 7);
    CHECK(names.contains(QStringLiteral("karta.pdf")));
    CHECK_FALSE(names.contains(QStringLiteral("secret.pdf")));
#ifdef Q_OS_WIN
    // Nothing tells where the files were; those left out may still be found.
    CHECK(addressesIn(zip, QStringLiteral("Plan.pongo")) == QStringList{
        QStringLiteral("karta.pdf"), QStringLiteral("karta.pdf"), QStringLiteral("https://example.com/a"), QStringLiteral("detail.pongo"),
        QStringLiteral("tool.exe"), QStringLiteral("secret.pdf"), QStringLiteral("gone.pdf"), QStringLiteral("//server.invalid/a/b.pdf"),
        QStringLiteral("docs"), QStringLiteral("photo (2).png")
    });
    CHECK(addressesIn(zip, QStringLiteral("detail.pongo")) == QStringList{QStringLiteral("Plan.pongo")});
#endif

    named("detail.pongo").chosen = false;
    CHECK_FALSE(ui::goesIntoPackage(files, named("detail.png")));
}

TEST_CASE("The window of a package lets one choose the linked files", "[ui][transmit]") {
    Project project;
    project.write("karta.pdf");
    Project::link(project.plan, QStringLiteral("karta.pdf"));
    geo::Text text;
    text.content = "abc";
    text.style.font = "No Such Font";
    project.plan.setTextStyles({.styles = {text.style}});
    project.plan.addEntity(text);
    ui::TransmitDialog dialog{project.drawing(), ui::filesToTransmit(project.drawing())};
    auto* list = dialog.findChild<QTreeWidget*>(QStringLiteral("transmitFiles"));
    REQUIRE(list != nullptr);
    REQUIRE(list->topLevelItemCount() == 5);
    CHECK_FALSE((list->topLevelItem(1)->data(0, Qt::CheckStateRole).isValid())); // attached ones always go
    auto* row = list->topLevelItem(4);
    CHECK(row->checkState(0) == Qt::Checked);
    row->setCheckState(0, Qt::Unchecked);
    CHECK_FALSE(dialog.files().back().chosen);
    const auto* missing = dialog.findChild<QLabel*>(QStringLiteral("transmitFontsMissing"));
    REQUIRE(missing != nullptr);
    CHECK(missing->text().contains(QStringLiteral("No Such Font")));
}

#ifdef Q_OS_WIN
TEST_CASE("A package has the fonts of texts", "[ui][transmit]") {
    Project project;
    geo::Text text;
    text.content = "abc";
    text.style.font = "Arial";
    project.plan.addEntity(text);
    const auto zip = project.path("plan.zip");
    REQUIRE(ui::writeTransmitPackage(zip, project.drawing(), {}, {.fonts = true}));
    CHECK(namesIn(zip) == QStringList{QStringLiteral("Plan.pongo"), QStringLiteral("Fonts/Arial.ttf")});
}
#endif
