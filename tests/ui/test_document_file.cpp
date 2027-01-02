#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <pongocad/core/geometry/Primitives.hpp>

#include "../../src/ui/src/DwgCopy.hpp"
#include "../../src/ui/src/LongWork.hpp"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QProgressDialog>
#include <QSettings>
#include <QTemporaryDir>
#include <QThread>
#include <QTimer>

#include <algorithm>
#include <atomic>
#include <filesystem>
#include <fstream>
#include <memory>

namespace {

using pongocad::core::geometry::Circle;
using pongocad::core::geometry::LineSegment;
using pongocad::core::geometry::Vec2;
using pongocad::core::model::Document;
using pongocad::io::dxf::ImportReport;
using pongocad::ui::describeSkipped;
using pongocad::ui::FileFormat;
using pongocad::ui::formatForPath;
using pongocad::ui::formatToSave;
using pongocad::ui::loadDrawing;
using pongocad::ui::RecentFiles;
using pongocad::ui::saveDrawing;

std::filesystem::path tempPath(const std::u8string& name) {
    return std::filesystem::temp_directory_path() / (u8"pongocad_ui_test_" + name);
}

Document twoEntities() {
    Document doc;
    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{10.0, 5.0}});
    doc.addEntity(Circle{Vec2{3.0, 3.0}, 2.0});
    return doc;
}

} // namespace

TEST_CASE("File format follows the extension", "[ui][file]") {
    CHECK(formatForPath("a.pongo") == FileFormat::Native);
    CHECK(formatForPath("C:/x/Rysunek.PONGO") == FileFormat::Native);
    CHECK(formatForPath("C:/x/stary.mcad") == FileFormat::Native);
    CHECK(formatForPath("plan.dxf") == FileFormat::Dxf);
    CHECK(formatForPath("plan.DXF") == FileFormat::Dxf);
    CHECK(formatForPath("plan.DWG") == FileFormat::Dwg);
    CHECK_FALSE(formatToSave("plan.dwg").has_value());
    CHECK(formatToSave("plan.dxf") == FileFormat::Dxf);
    CHECK_FALSE(formatForPath("bez_rozszerzenia").has_value());
}

TEST_CASE("Drawings are saved and opened in both formats", "[ui][file]") {
    const auto original = twoEntities();
    for (const auto* name : {u8"zapis.pongo", u8"zapis żółć.dxf"}) {
        const auto path = tempPath(name);
        INFO(std::filesystem::path{path}.string());

        REQUIRE(saveDrawing(original, path).has_value());
        const auto loaded = loadDrawing(path);

        REQUIRE(loaded.has_value());
        CHECK(loaded->document.entityCount() == 2);
        CHECK(loaded->importReport.has_value() == (formatForPath(path) == FileFormat::Dxf));
        std::filesystem::remove(path);
    }
}

TEST_CASE("DWG files are opened through LibreDWG and written only by the window", "[ui][file][dwg]") {
    namespace model = pongocad::core::model;
    const QTemporaryDir folder;
    // Made in AutoCAD in the format of 2000, with Polish letters in the encoding of Windows.
    const auto path = pongocad::ui::toPath(folder.filePath(QStringLiteral("żółty dom.dwg")));
    std::filesystem::copy_file(std::filesystem::path{PONGOCAD_TEST_DRAWINGS} / "plan_2000.dwg", path);
    const auto size = std::filesystem::file_size(path);

    const auto loaded = loadDrawing(path);
    REQUIRE(loaded.has_value());
    const auto& document = loaded->document;
    CHECK(document.name() == "żółty dom");
    CHECK(loaded->importReport->skippedEntities == 0);
    REQUIRE(document.findLayerByName("Ściany") != nullptr);
    const auto block = document.findBlock("NOWY");
    REQUIRE(block != nullptr);
    REQUIRE(block->entities.size() == 1);
    CHECK(std::get<pongocad::core::geometry::Text>(block->entities[0].geometry).content == "Łąka i źródło");
    const auto lines = std::ranges::count_if(document.entities(), [](const model::Entity& entity) {
        return std::holds_alternative<LineSegment>(entity.geometry);
    });
    CHECK(lines == 2); // in the model and on a sheet
    CHECK(std::ranges::contains(document.layouts(), "Rzut", &model::Layout::name));

    CHECK_FALSE(saveDrawing(document, path).has_value());
    pongocad::ui::MainWindow window;
    const QString warningOff = QStringLiteral("files/dwgWarningOff"); // it would wait for an answer
    QSettings{}.setValue(warningOff, true);
    CHECK(window.openDrawingFile(pongocad::ui::toQString(path)));
    QSettings{}.remove(warningOff);
    CHECK(std::filesystem::file_size(path) == size);

    // Damaged ones end with a message.
    std::filesystem::resize_file(path, size / 3);
    const auto cut = loadDrawing(path);
    CHECK((cut.has_value() || !cut.error().isEmpty()));
    { std::ofstream{path} << "AC1032 and nothing more"; }
    const auto broken = loadDrawing(path);
    REQUIRE_FALSE(broken.has_value());
    CHECK(broken.error().contains(QStringLiteral("DWG")));
}

TEST_CASE("Long work can be cancelled until it writes", "[ui][file][dwg]") {
    using pongocad::ui::inBackground;
    using pongocad::ui::LongWork;
    CHECK(inBackground<int>(nullptr, QStringLiteral("a.dwg"), [](LongWork&) { return 7; }) == 7);

    QTimer press; // once the window is there
    QObject::connect(&press, &QTimer::timeout, [] {
        if (auto* dialog = qobject_cast<QProgressDialog*>(QApplication::activeModalWidget())) {
            dialog->cancel();
        }
    });
    press.start(20);
    const auto stopped = std::make_shared<std::atomic<int>>(0);
    QElapsedTimer clock;
    clock.start();
    const auto none = inBackground<int>(nullptr, QStringLiteral("a.dwg"), [stopped](LongWork& work) {
        while (!work.isCancelled()) {
            QThread::msleep(5);
        }
        *stopped = work.mayWrite() ? 1 : 2;
        return 7;
    });
    CHECK_FALSE(none.has_value());
    CHECK(clock.elapsed() < 5000);
    while (*stopped == 0 && clock.elapsed() < 10000) {
        QThread::msleep(5);
    }
    CHECK(*stopped == 2);

    // Too late: the file is being written.
    const auto written = inBackground<int>(nullptr, QStringLiteral("a.dwg"), [](LongWork& work) {
        const bool may = work.mayWrite();
        QThread::msleep(800);
        return may ? 8 : 0;
    });
    CHECK(written == 8);
}

TEST_CASE("A cancelled DWG leaves the files as they are", "[ui][file][dwg]") {
    const QTemporaryDir folder;
    const auto path = pongocad::ui::toPath(folder.filePath(QStringLiteral("plan.dwg")));
    std::filesystem::copy_file(std::filesystem::path{PONGOCAD_TEST_DRAWINGS} / "plan_2000.dwg", path);
    const auto size = std::filesystem::file_size(path);
    pongocad::ui::LongWork work;
    CHECK(loadDrawing(path, {}, &work).has_value());
    REQUIRE(work.cancel());
    CHECK_FALSE(pongocad::ui::saveDwg(twoEntities(), path, &work).has_value());
    CHECK(std::filesystem::file_size(path) == size);
    CHECK(QDir{folder.path()}.entryList(QDir::Files).size() == 1); // no “ - original” either
}

TEST_CASE("Unsupported or broken files give a message", "[ui][file]") {
    CHECK_FALSE(saveDrawing(twoEntities(), tempPath(u8"x.dwg")).has_value());
    CHECK_FALSE(loadDrawing(tempPath(u8"brak.pongo")).has_value());

    const auto path = tempPath(u8"zepsuty.pongo");
    { std::ofstream{path} << "{}"; }
    const auto broken = loadDrawing(path);
    REQUIRE_FALSE(broken.has_value());
    CHECK_FALSE(broken.error().isEmpty());
    std::filesystem::remove(path);
}

TEST_CASE("Skipped DXF entities are described for the user", "[ui][file]") {
    CHECK(describeSkipped(ImportReport{}).isEmpty());

    ImportReport report;
    report.skippedEntities = 3;
    report.skippedByType = {{"TEXT", 2}, {"INSERT", 1}};
    const QString text = describeSkipped(report);
    CHECK(text.contains(QStringLiteral("3")));
    CHECK(text.contains(QStringLiteral("TEXT 2")));
    CHECK(text.contains(QStringLiteral("INSERT 1")));
}

TEST_CASE("Recent files: newest first, no duplicates, limited", "[ui][file]") {
    RecentFiles recent;
    recent.add(QStringLiteral("C:/a.pongo"));
    recent.add(QStringLiteral("C:/b.dxf"));
    recent.add(QStringLiteral("C:/a.pongo"));
    CHECK(recent.paths() == QStringList{QStringLiteral("C:/a.pongo"), QStringLiteral("C:/b.dxf")});

    for (int i = 0; i < 20; ++i) {
        recent.add(QStringLiteral("C:/plik%1.pongo").arg(i));
    }
    CHECK(recent.paths().size() == RecentFiles::kMaxEntries);
    CHECK(recent.paths().front() == QStringLiteral("C:/plik19.pongo"));

    recent.remove(QStringLiteral("C:/plik19.pongo"));
    CHECK(recent.paths().front() == QStringLiteral("C:/plik18.pongo"));
}

TEST_CASE("Pinned recent files stay in front and are not pushed out", "[ui][file]") {
    RecentFiles recent{{QStringLiteral("C:/a.pongo"), QStringLiteral("C:/b.pongo")}, {QStringLiteral("C:/b.pongo")}};
    CHECK(recent.paths() == QStringList{QStringLiteral("C:/b.pongo"), QStringLiteral("C:/a.pongo")});
    for (int i = 0; i < 20; ++i) {
        recent.add(QStringLiteral("C:/plik%1.pongo").arg(i));
    }
    CHECK(recent.paths().size() == RecentFiles::kMaxEntries + 1);
    CHECK(recent.paths().front() == QStringLiteral("C:/b.pongo"));
    recent.add(QStringLiteral("C:/b.pongo"));
    CHECK(recent.isPinned(QStringLiteral("C:/b.pongo")));
    recent.clear();
    CHECK(recent.paths() == QStringList{QStringLiteral("C:/b.pongo")});
    recent.setPinned(QStringLiteral("C:/b.pongo"), false);
    CHECK(recent.pinned().isEmpty());
    recent.remove(QStringLiteral("C:/b.pongo"));
    CHECK(recent.paths().isEmpty());
}

#ifdef _WIN32
TEST_CASE("Recent files ignore letter case on Windows", "[ui][file]") {
    RecentFiles recent{QStringList{QStringLiteral("C:/Rysunki/A.pongo")}};
    recent.add(QStringLiteral("c:/rysunki/a.pongo"));
    CHECK(recent.paths().size() == 1);
}
#endif
