// ETRANSMIT and AUDIT.

#include <microcad/core/commands/Images.hpp>
#include <microcad/core/commands/References.hpp>
#include <microcad/core/model/References.hpp>
#include <microcad/io/native/NativeSerializer.hpp>
#include <microcad/ui/DocumentFile.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/Transmit.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAbstractButton>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QMessageBox>
#include <QTemporaryDir>
#include <QTimer>

#include <algorithm>
#include <memory>

namespace commands = microcad::core::commands;
namespace geo = microcad::core::geometry;
namespace model = microcad::core::model;
namespace native = microcad::io::native;
namespace ui = microcad::ui;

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
        REQUIRE(native::saveFile(map, pathOf(path("maps/mapa ż.mcad"))));

        attach(plan, "photo.png");
        commands::AttachReferenceCommand{"mapa", path("maps/mapa ż.mcad").toStdString(), std::make_shared<model::Document>(map), {}}.execute(plan);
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
    const auto files = ui::filesToTransmit(project.plan, QStringLiteral("Plan"));
    REQUIRE(files.size() == 3);
    CHECK(files[0].name == QString::fromUtf8("mapa ż.mcad"));
    CHECK(files[0].drawing.has_value());
    CHECK(files[1].name == QStringLiteral("photo.png"));
    CHECK(files[2].name == QStringLiteral("photo (2).png"));

    const auto zip = project.path("plan.zip");
    REQUIRE(ui::writeTransmitPackage(zip, project.plan, QStringLiteral("Plan"), files, {.dxf = true}));
    CHECK(namesIn(zip) == QStringList{
        QStringLiteral("Plan.mcad"), QString::fromUtf8("mapa ż.mcad"), QStringLiteral("photo.png"), QStringLiteral("photo (2).png"),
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
    REQUIRE(native::saveFile(moved, pathOf(project.path("maps/moved.mcad"))));
    const auto loaded = ui::loadDrawing(pathOf(project.path("maps/moved.mcad")));
    REQUIRE(loaded);
    CHECK(loaded->missingReferences.isEmpty());
    CHECK(commands::imageFiles(loaded->document).front().file == project.path("maps/photo.png").toStdString());
}

TEST_CASE("Missing files are named and left out of the package", "[ui][transmit]") {
    const Project project;
    REQUIRE(QFile::remove(project.path("photo.png")));
    const auto files = ui::filesToTransmit(project.plan, QStringLiteral("Plan"));
    CHECK(std::ranges::count(files, true, &ui::TransmitFile::missing) == 1);
    const auto zip = project.path("plan.zip");
    REQUIRE(ui::writeTransmitPackage(zip, project.plan, QStringLiteral("Plan"), files, {}));
    CHECK(namesIn(zip).size() == 3);
}

TEST_CASE("AUDIT asks before it deletes", "[ui][audit]") {
    QTemporaryDir folder;
    model::Document document;
    document.addEntity(geo::Circle{{0, 0}, 5});
    document.addEntity(geo::Circle{{0, 0}, 5});
    document.addEntity(geo::LineSegment{{1, 1}, {1, 1}});
    const auto path = folder.filePath(QStringLiteral("faults.mcad"));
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
