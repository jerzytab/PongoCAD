// Older versions of a drawing from a git repository.

#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CompareDialog.hpp>
#include <pongocad/ui/GitVersions.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/VersionsDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QDir>
#include <QFile>
#include <QLabel>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTreeWidget>

#include <algorithm>
#include <variant>
#include <vector>

using namespace pongocad;
namespace geo = core::geometry;
namespace model = core::model;

namespace {

model::Document lines(int count) {
    model::Document document;
    for (int i = 0; i < count; ++i) {
        document.addEntity(geo::LineSegment{{0, i * 10.0}, {100, i * 10.0}});
    }
    return document;
}

struct Repository {
    QTemporaryDir folder;

    Repository() {
        if (QStandardPaths::findExecutable(QStringLiteral("git")).isEmpty()) {
            SKIP("git is not installed");
        }
        git({"init", "-q"});
        REQUIRE(QDir{folder.path()}.mkpath(QStringLiteral("rzuty domu")));
    }
    QByteArray git(const QStringList& arguments) const {
        QProcess process;
        process.setWorkingDirectory(folder.path());
        process.start(
            QStandardPaths::findExecutable(QStringLiteral("git")),
            QStringList{"-c", "user.name=Łucja", "-c", "user.email=somebody@example.com", "-c", "commit.gpgsign=false", "-c", "core.autocrlf=false"} + arguments
        );
        REQUIRE(process.waitForFinished());
        INFO(process.readAllStandardError().toStdString());
        REQUIRE(process.exitCode() == 0);
        return process.readAllStandardOutput();
    }
    QString path(const QString& name) const { return folder.filePath(name); }
    void save(const model::Document& document, const QString& name) const { REQUIRE(io::native::saveFile(document, ui::toPath(path(name)))); }
    void commit(const QString& description) const {
        git({"add", "-A"});
        git({"commit", "-q", "-m", description});
    }
};

} // namespace

TEST_CASE("Versions of a drawing are read from git", "[ui][compare][git]") {
    const Repository repository;
    const QString old = QStringLiteral("rzuty domu/żółty.pongo");
    const QString now = QStringLiteral("rzuty domu/plan 2.pongo");
    repository.save(lines(1), old);
    repository.commit(QStringLiteral("Pierwszy rzut: ściany"));
    repository.git({"mv", old, now});
    repository.commit(QStringLiteral("Nowa nazwa"));
    repository.save(lines(1), QStringLiteral("other.pongo"));
    repository.commit(QStringLiteral("Something else"));
    repository.save(lines(3), now);
    repository.commit(QStringLiteral("Okna"));

    REQUIRE(ui::canHaveVersions(repository.path(now)));
    const auto versions = ui::drawingVersions(repository.path(now));
    REQUIRE(versions);
    REQUIRE(versions->size() == 3);
    CHECK((*versions)[0].description == QStringLiteral("Okna"));
    CHECK((*versions)[0].author == QStringLiteral("Łucja"));
    CHECK((*versions)[0].file == now);
    CHECK((*versions)[0].date.isValid());
    CHECK((*versions)[2].description == QStringLiteral("Pierwszy rzut: ściany"));
    CHECK((*versions)[2].file == old);

    const auto first = ui::loadVersion(repository.path(now), (*versions)[2]);
    REQUIRE(first);
    CHECK(first->document.entities().size() == 1);
    const auto last = ui::loadVersion(repository.path(now), (*versions)[0]);
    REQUIRE(last);
    CHECK(last->document.entities().size() == 3);
    CHECK(repository.git({"status", "--porcelain"}).isEmpty()); // only read
}

TEST_CASE("Drawings that git does not follow have no versions", "[ui][compare][git]") {
    const Repository repository;
    repository.save(lines(1), QStringLiteral("followed.pongo"));
    repository.commit(QStringLiteral("One"));
    repository.save(lines(1), QStringLiteral("new.pongo"));
    const auto versions = ui::drawingVersions(repository.path(QStringLiteral("new.pongo")));
    REQUIRE(versions);
    CHECK(versions->empty());
}

TEST_CASE("Settings of a repository run nothing", "[ui][compare][git]") {
    const Repository repository;
    const QString name = QStringLiteral("plan.pongo");
    repository.save(lines(1), name);
    repository.commit(QStringLiteral("One"));
    const QString trap = QStringLiteral("echo ran >> \"%1\"; cat").arg(repository.path(QStringLiteral("ran")));
    for (const auto* setting : {"core.pager", "core.fsmonitor", "gpg.program", "diff.external", "diff.trap.textconv", "filter.trap.smudge"}) {
        repository.git({"config", QString::fromLatin1(setting), trap});
    }
    repository.git({"config", "log.showSignature", "true"});
    QFile attributes{repository.path(QStringLiteral(".gitattributes"))};
    REQUIRE(attributes.open(QIODevice::WriteOnly));
    attributes.write("*.pongo diff=trap filter=trap\n");
    attributes.close();

    const auto versions = ui::drawingVersions(repository.path(name));
    REQUIRE(versions);
    REQUIRE(versions->size() == 1);
    CHECK(ui::loadVersion(repository.path(name), versions->front()));
    CHECK_FALSE(QFile::exists(repository.path(QStringLiteral("ran"))));
}

TEST_CASE("Git LFS and broken files are told apart", "[ui][compare][git]") {
    const Repository repository;
    const QString name = QStringLiteral("plan.pongo");
    QFile file{repository.path(name)};
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write("version https://git-lfs.github.com/spec/v1\noid sha256:0\nsize 1\n");
    file.close();
    repository.commit(QStringLiteral("One"));
    const auto versions = ui::drawingVersions(repository.path(name));
    REQUIRE(versions);
    const auto loaded = ui::loadVersion(repository.path(name), versions->front());
    REQUIRE_FALSE(loaded);
    CHECK(loaded.error().contains(QStringLiteral("LFS")));
}

TEST_CASE("What an old version points at is looked for beside the drawing", "[ui][compare][git]") {
    const Repository repository;
    const QString name = QStringLiteral("plan.dxf");
    auto drawing = lines(1);
    model::RasterImage image;
    image.file = ui::toQString(ui::toPath(repository.path(QStringLiteral("map.png")))).toStdString();
    image.pixelsWide = 10;
    image.pixelsHigh = 10;
    image.u = {10, 0};
    image.v = {0, 10};
    drawing.addEntity(image);
    REQUIRE(io::dxf::makeDxfWriter()->writeFile(drawing, ui::toPath(repository.path(name))));
    repository.commit(QStringLiteral("One"));
    const auto versions = ui::drawingVersions(repository.path(name));
    REQUIRE(versions);
    const auto loaded = ui::loadVersion(repository.path(name), versions->front());
    REQUIRE(loaded);
    const auto& entities = loaded->document.entities();
    const auto read = std::ranges::find_if(entities, [](const auto& entity) { return std::holds_alternative<model::RasterImage>(entity.geometry); });
    REQUIRE(read != entities.end());
    CHECK(QDir::cleanPath(QString::fromStdString(std::get<model::RasterImage>(read->geometry).file)) == QDir::cleanPath(repository.path(QStringLiteral("map.png"))));
}

TEST_CASE("The window gives a version or asks for a file", "[ui][compare][git]") {
    const auto now = QDateTime::currentDateTime();
    ui::VersionsDialog::Versions two{{"a", now, "Ala", "Okna", "plan.pongo"}, {"b", now, "Jan", "Drzwi", "plan.pongo"}, {"", now, "", "Dach", "", "mark"}};
    ui::VersionsDialog dialog{two, {}, [](const ui::DrawingVersion& version) { return version.saved == QStringLiteral("mark"); }};
    auto* list = dialog.findChild<QTreeWidget*>();
    REQUIRE(list->topLevelItemCount() == 3);
    auto* remove = dialog.findChild<QPushButton*>(QStringLiteral("versionsRemove"));
    CHECK_FALSE(remove->isEnabled()); // git is only read
    list->setCurrentItem(list->topLevelItem(2));
    CHECK(remove->isEnabled());
    remove->click();
    CHECK(list->topLevelItemCount() == 2);
    CHECK_FALSE(remove->isEnabled());
    list->setCurrentItem(list->topLevelItem(1));
    CHECK(dialog.chosen()->commit == QStringLiteral("b"));
    dialog.findChild<QPushButton*>(QStringLiteral("versionsFile"))->click();
    CHECK(dialog.result() == QDialog::Accepted);
    CHECK_FALSE(dialog.chosen());

    const ui::VersionsDialog failed{{}, QStringLiteral("trouble"), {}};
    CHECK(failed.findChild<QLabel*>(QStringLiteral("versionsAbout"))->text() == QStringLiteral("trouble"));
    CHECK_FALSE(failed.findChild<QPushButton*>(QStringLiteral("versionsCompare"))->isEnabled());
}

TEST_CASE("COMPARE shows what has changed since a commit", "[ui][compare][git]") {
    const Repository repository;
    const QString name = QStringLiteral("plan.pongo");
    repository.save(lines(1), name);
    repository.commit(QStringLiteral("One"));
    repository.save(lines(3), name);
    ui::MainWindow window;
    REQUIRE(window.openDrawingFile(repository.path(name)));
    window.show();
    const auto versions = ui::drawingVersions(repository.path(name));
    REQUIRE(versions);
    REQUIRE(window.compareWithVersion(versions->front()));
    const auto* dialog = window.findChild<ui::CompareDialog*>();
    REQUIRE(dialog != nullptr);
    const auto* list = dialog->findChild<QTreeWidget*>();
    REQUIRE(list->topLevelItemCount() == 1);
    CHECK(list->topLevelItem(0)->text(0) == QStringLiteral("Dodane (2)")); // the commit is the older one
}
