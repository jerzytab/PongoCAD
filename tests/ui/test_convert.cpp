// Converting and printing from a terminal.

#include <pongocad/ui/Convert.hpp>
#include <pongocad/ui/DocumentFile.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTextStream>

using namespace pongocad;
namespace geo = core::geometry;

namespace {

struct Terminal {
    QTemporaryDir disk{};
    QString out{};
    QString errors{};

    QString at(const char* name) const { return disk.filePath(QString::fromUtf8(name)); }
    void save(const char* name) const {
        core::model::Document document;
        document.addEntity(geo::LineSegment{{0, 0}, {100, 50}});
        document.addEntity(geo::Circle{{50, 25}, 10});
        REQUIRE(ui::saveDrawing(document, ui::toPath(at(name))));
    }
    int run(const QStringList& arguments) {
        out.clear();
        errors.clear();
        QTextStream toOut{&out};
        QTextStream toErrors{&errors};
        const auto all = QStringList{QStringLiteral("PongoCAD")} + arguments;
        REQUIRE(ui::isForTerminal(all));
        return ui::runInTerminal(all, toOut, toErrors);
    }
};

} // namespace

TEST_CASE("Drawings are converted without a window", "[ui][convert]") {
    Terminal terminal;
    terminal.save("plan żółty.dxf");
    terminal.save("second.pongo");

    CHECK(terminal.run({"--convert", "pongo", terminal.at("*.dxf")}) == 0);
    const auto loaded = ui::loadDrawing(ui::toPath(terminal.at("plan żółty.pongo")));
    REQUIRE(loaded);
    CHECK(loaded->document.entityCount() == 2);

    const auto sheets = terminal.at("sheets");
    CHECK(terminal.run({"--convert", "pdf", "--to", sheets, "--paper", "a3", "--scale", "1:2", terminal.at("plan żółty.dxf"), terminal.at("second.pongo")}) == 0);
    for (const auto* name : {"/plan żółty.pdf", "/second.pdf"}) {
        QFile file{sheets + QString::fromUtf8(name)};
        REQUIRE(file.open(QIODevice::ReadOnly));
        CHECK(file.read(5) == "%PDF-");
    }
    CHECK(terminal.out.count(QStringLiteral(" -> ")) == 2);
    CHECK(terminal.errors.isEmpty());

    // Nothing is replaced unasked, and one trouble does not stop the others.
    CHECK(terminal.run({"--convert", "pdf", "--to", sheets, terminal.at("second.pongo"), terminal.at("none.dxf")}) == 1);
    CHECK(terminal.errors.contains(QStringLiteral("--overwrite")));
    CHECK(terminal.errors.contains(QStringLiteral("none.dxf")));
    CHECK(terminal.run({"--convert", "pdf", "--to", sheets, "--overwrite", terminal.at("second.pongo")}) == 0);
    // Two sources of one file.
    CHECK(terminal.run({"--convert", "pdf", terminal.at("plan żółty.dxf"), terminal.at("plan żółty.pongo")}) == 1);
    CHECK(terminal.run({"--convert", "dxf", "--overwrite", terminal.at("plan żółty.dxf")}) == 1); // onto itself
}

TEST_CASE("Arguments that make no sense are refused", "[ui][convert]") {
    Terminal terminal;
    terminal.save("plan.pongo");
    const auto plan = terminal.at("plan.pongo");
    CHECK(terminal.run({"--convert", "doc", plan}) == 2);
    CHECK(terminal.run({"--convert", "pdf"}) == 2);
    CHECK(terminal.run({"--convert", "pdf", "--scale", "big", plan}) == 2);
    CHECK(terminal.run({"--convert", "pdf", "--paper", "Z9", plan}) == 2);
    CHECK(terminal.run({"--convert", "pdf", "--model", "--layout", "A", plan}) == 2);
    CHECK(terminal.run({"--convert", "pdf", "--colour", plan}) == 2);
    CHECK(terminal.run({"--convert", "pdf", "--layout", "none", plan}) == 1);
    CHECK(terminal.run({"--help"}) == 0);
    CHECK(terminal.out.contains(QStringLiteral("--overwrite")));
    CHECK_FALSE(ui::isForTerminal({"PongoCAD", "plan.dxf"}));
}
