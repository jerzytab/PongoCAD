#include <microcad/ui/DocumentFile.hpp>

#include <microcad/core/geometry/Primitives.hpp>

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>

namespace {

using microcad::core::geometry::Circle;
using microcad::core::geometry::LineSegment;
using microcad::core::geometry::Vec2;
using microcad::core::model::Document;
using microcad::io::dxf::ImportReport;
using microcad::ui::describeSkipped;
using microcad::ui::FileFormat;
using microcad::ui::formatForPath;
using microcad::ui::loadDrawing;
using microcad::ui::RecentFiles;
using microcad::ui::saveDrawing;

std::filesystem::path tempPath(const std::u8string& name) {
    return std::filesystem::temp_directory_path() / (u8"microcad_ui_test_" + name);
}

Document twoEntities() {
    Document doc;
    doc.addEntity(LineSegment{Vec2{0.0, 0.0}, Vec2{10.0, 5.0}});
    doc.addEntity(Circle{Vec2{3.0, 3.0}, 2.0});
    return doc;
}

} // namespace

TEST_CASE("File format follows the extension", "[ui][file]") {
    CHECK(formatForPath("a.mcad") == FileFormat::Native);
    CHECK(formatForPath("C:/x/Rysunek.MCAD") == FileFormat::Native);
    CHECK(formatForPath("plan.dxf") == FileFormat::Dxf);
    CHECK(formatForPath("plan.DXF") == FileFormat::Dxf);
    CHECK_FALSE(formatForPath("plan.dwg").has_value());
    CHECK_FALSE(formatForPath("bez_rozszerzenia").has_value());
}

TEST_CASE("Drawings are saved and opened in both formats", "[ui][file]") {
    const auto original = twoEntities();
    for (const auto* name : {u8"zapis.mcad", u8"zapis żółć.dxf"}) {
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

TEST_CASE("Unsupported or broken files give a message", "[ui][file]") {
    CHECK_FALSE(saveDrawing(twoEntities(), tempPath(u8"x.dwg")).has_value());
    CHECK_FALSE(loadDrawing(tempPath(u8"brak.mcad")).has_value());

    const auto path = tempPath(u8"zepsuty.mcad");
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
    recent.add(QStringLiteral("C:/a.mcad"));
    recent.add(QStringLiteral("C:/b.dxf"));
    recent.add(QStringLiteral("C:/a.mcad"));
    CHECK(recent.paths() == QStringList{QStringLiteral("C:/a.mcad"), QStringLiteral("C:/b.dxf")});

    for (int i = 0; i < 20; ++i) {
        recent.add(QStringLiteral("C:/plik%1.mcad").arg(i));
    }
    CHECK(recent.paths().size() == RecentFiles::kMaxEntries);
    CHECK(recent.paths().front() == QStringLiteral("C:/plik19.mcad"));

    recent.remove(QStringLiteral("C:/plik19.mcad"));
    CHECK(recent.paths().front() == QStringLiteral("C:/plik18.mcad"));
}

TEST_CASE("Pinned recent files stay in front and are not pushed out", "[ui][file]") {
    RecentFiles recent{{QStringLiteral("C:/a.mcad"), QStringLiteral("C:/b.mcad")}, {QStringLiteral("C:/b.mcad")}};
    CHECK(recent.paths() == QStringList{QStringLiteral("C:/b.mcad"), QStringLiteral("C:/a.mcad")});
    for (int i = 0; i < 20; ++i) {
        recent.add(QStringLiteral("C:/plik%1.mcad").arg(i));
    }
    CHECK(recent.paths().size() == RecentFiles::kMaxEntries + 1);
    CHECK(recent.paths().front() == QStringLiteral("C:/b.mcad"));
    recent.add(QStringLiteral("C:/b.mcad"));
    CHECK(recent.isPinned(QStringLiteral("C:/b.mcad")));
    recent.clear();
    CHECK(recent.paths() == QStringList{QStringLiteral("C:/b.mcad")});
    recent.setPinned(QStringLiteral("C:/b.mcad"), false);
    CHECK(recent.pinned().isEmpty());
    recent.remove(QStringLiteral("C:/b.mcad"));
    CHECK(recent.paths().isEmpty());
}

#ifdef _WIN32
TEST_CASE("Recent files ignore letter case on Windows", "[ui][file]") {
    RecentFiles recent{QStringList{QStringLiteral("C:/Rysunki/A.mcad")}};
    recent.add(QStringLiteral("c:/rysunki/a.mcad"));
    CHECK(recent.paths().size() == 1);
}
#endif
