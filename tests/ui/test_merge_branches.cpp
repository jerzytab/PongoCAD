// Merging a branch into another one: in git, and what the user sees.

#include "../../src/ui/src/GitMerge.hpp"
#include "git_repository.hpp"

#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

#include <cstdint>
#include <functional>

using namespace pongocad;
using namespace pongocad::test;
using ui::Keep;
using FileKind = ui::FileMerge::Kind;

namespace {

/// Two branches from one commit: a plan of two lines, a script and a picture.
struct Branches : Repository {
    Branches() {
        save(lines(2), QStringLiteral("plan.pongo"));
        write(QStringLiteral("plan.lsp"), "(a)\n(b)\n(c)\n(d)\n");
        write(QStringLiteral("photo.png"), "0");
        commit("Begin");
        git({"branch", "variant"});
    }
    void commit(const char* text) const {
        git({"add", "-A"});
        git({"commit", "-q", "-m", QString::fromLatin1(text)});
    }
    void onVariant(const std::function<void()>& change) const {
        git({"switch", "-q", "variant"});
        change();
        commit("Variant");
        git({"switch", "-q", "main"});
    }
    void movedLine(std::uint64_t id, double by) const {
        auto document = plan1();
        auto entity = *document.findEntity({id});
        entity.geometry = model::translateGeometry(entity.geometry, {0, by});
        REQUIRE(document.updateEntity(entity));
        save(document, QStringLiteral("plan.pongo"));
    }
    model::Document plan1() const {
        auto loaded = ui::loadDrawing(ui::toPath(plan));
        REQUIRE(loaded);
        return std::move(loaded->document);
    }
    double heightOf(std::uint64_t id) const {
        const auto document = plan1();
        REQUIRE(document.findEntity({id}) != nullptr);
        return document.findEntity({id})->boundingBox().min.y;
    }
    QByteArray read(const char* name) const {
        QFile file{folder.filePath(QLatin1String{name})};
        REQUIRE(file.open(QIODevice::ReadOnly));
        return file.readAll().replace("\r\n", "\n");
    }
    ui::BranchMerge merge() const {
        auto planned = ui::planMerge(state(), QStringLiteral("variant"), false);
        INFO((planned ? QString{} : planned.error()).toStdString());
        REQUIRE(planned);
        return std::move(*planned);
    }
    void finish(const ui::BranchMerge& merge, const ui::MergeAnswers& answers = {}) const {
        const auto done = ui::finishMerge(merge, answers);
        INFO((done ? QString{} : done.error()).toStdString());
        REQUIRE(done);
    }
};

} // namespace

TEST_CASE("Branches that do not clash are merged without questions", "[ui][merge]") {
    const Branches repository;
    repository.onVariant([&] {
        repository.movedLine(1, 3);
        repository.write(QStringLiteral("plan.lsp"), "(a)\n(b)\n(c)\n(z)\n");
        repository.write(QStringLiteral("new file.txt"), "new");
        QFile::remove(repository.folder.filePath(QStringLiteral("notes.txt")));
    });
    repository.movedLine(2, 5);
    repository.write(QStringLiteral("plan.lsp"), "(y)\n(b)\n(c)\n(d)\n");
    repository.commit("Main");
    const auto before = repository.git({"rev-parse", "HEAD"});

    const auto merge = repository.merge();
    CHECK(merge.commits == 1);
    CHECK_FALSE(merge.forward);
    CHECK(merge.taken.size() == 2);
    CHECK(merge.both.size() == 2);
    CHECK(merge.questions() == 0);
    CHECK(repository.git({"status", "--porcelain"}).isEmpty()); // nothing has happened yet
    repository.finish(merge);
    CHECK(repository.heightOf(1) == 3);
    CHECK(repository.heightOf(2) == 15);
    CHECK(repository.read("plan.lsp") == "(y)\n(b)\n(c)\n(z)\n");
    CHECK(repository.read("new file.txt") == "new");
    CHECK_FALSE(QFile::exists(repository.folder.filePath(QStringLiteral("notes.txt"))));
    CHECK(repository.git({"status", "--porcelain"}).isEmpty());
    CHECK(repository.git({"log", "-1", "--format=%s"}) == QStringLiteral("Dołączono zmiany z variant do main"));
    CHECK(repository.git({"rev-list", "--count", "--merges", "HEAD"}) == QStringLiteral("1"));
    CHECK(repository.merge().commits == 0);

    // And back.
    const auto state = repository.state();
    CHECK(state.beforeMerge == before);
    REQUIRE(ui::withdrawMerge(state, false));
    CHECK(repository.git({"rev-parse", "HEAD"}) == before);
    CHECK(repository.heightOf(1) == 0);
    CHECK(QFile::exists(repository.folder.filePath(QStringLiteral("notes.txt"))));
    CHECK(repository.git({"status", "--porcelain"}).isEmpty());
    CHECK(repository.state().beforeMerge.isEmpty());
}

TEST_CASE("Each clash of two branches gets its answer", "[ui][merge]") {
    const Branches repository;
    repository.onVariant([&] {
        repository.movedLine(1, 3);
        repository.write(QStringLiteral("plan.lsp"), "(a)\n(theirs)\n(c)\n(d)\n");
        repository.write(QStringLiteral("photo.png"), "theirs");
        QFile::remove(repository.folder.filePath(QStringLiteral("notes.txt")));
    });
    repository.movedLine(1, 7);
    repository.write(QStringLiteral("plan.lsp"), "(a)\n(mine)\n(c)\n(d)\n");
    repository.write(QStringLiteral("photo.png"), "mine");
    repository.write(QStringLiteral("notes.txt"), "two");
    repository.commit("Main");

    const auto merge = repository.merge();
    REQUIRE(merge.both.size() == 4); // by their names
    CHECK(merge.questions() == 4);
    CHECK(merge.both[0].kind == FileKind::Whole); // notes.txt
    CHECK_FALSE(merge.both[0].canKeepBoth(0));
    CHECK(merge.both[1].kind == FileKind::Whole);
    CHECK(merge.both[1].theirs.date.isValid());
    CHECK(merge.both[1].theirs.author == QStringLiteral("Łucja"));
    CHECK(merge.both[2].kind == FileKind::Lines);
    CHECK(merge.both[3].kind == FileKind::Drawing);

    SECTION("theirs") {
        repository.finish(merge, {{Keep::Theirs}, {Keep::Theirs}, {Keep::Theirs}, {Keep::Theirs}});
        CHECK_FALSE(QFile::exists(repository.folder.filePath(QStringLiteral("notes.txt"))));
        CHECK(repository.read("photo.png") == "theirs");
        CHECK(repository.read("plan.lsp") == "(a)\n(theirs)\n(c)\n(d)\n");
        CHECK(repository.heightOf(1) == 3);
    }
    SECTION("mine and both") {
        repository.finish(merge, {{Keep::Mine}, {Keep::Mine}, {Keep::Both}, {Keep::Both}});
        CHECK(repository.read("notes.txt") == "two");
        CHECK(repository.read("photo.png") == "mine");
        CHECK(repository.read("plan.lsp") == "(a)\n(mine)\n(theirs)\n(c)\n(d)\n");
        CHECK(repository.heightOf(1) == 7);
        CHECK(repository.plan1().entityCount() == 3);
    }
    CHECK(repository.git({"status", "--porcelain"}).isEmpty());
}

TEST_CASE("A branch without commits of its own only moves on", "[ui][merge]") {
    const Branches repository;
    repository.onVariant([&] { repository.movedLine(1, 3); });
    const auto merge = repository.merge();
    CHECK(merge.forward);
    repository.finish(merge);
    CHECK(repository.git({"rev-parse", "HEAD"}) == repository.git({"rev-parse", "variant"}));
    REQUIRE(ui::withdrawMerge(repository.state(), false));
    CHECK(repository.heightOf(1) == 0);
}

TEST_CASE("Merging loses no change that is not committed", "[ui][merge]") {
    const Branches repository;
    repository.onVariant([&] {
        repository.movedLine(1, 3);
        repository.write(QStringLiteral("more.txt"), "theirs");
    });
    repository.write(QStringLiteral("notes.txt"), "not committed");
    repository.write(QStringLiteral("more.txt"), "mine"); // git does not know it
    CHECK(repository.merge().inTheWay == QStringList{QStringLiteral("more.txt")});
    QFile::remove(repository.folder.filePath(QStringLiteral("more.txt")));
    const auto merge = repository.merge();
    CHECK(merge.inTheWay.isEmpty());

    repository.movedLine(2, 1); // after the plan was made
    CHECK_FALSE(ui::finishMerge(merge, {}));
    CHECK(repository.heightOf(2) == 11);
    CHECK_FALSE(QFile::exists(repository.folder.filePath(QStringLiteral("more.txt"))));
    repository.git({"checkout", "-q", "plan.pongo"});
    repository.finish(merge);
    CHECK(repository.read("notes.txt") == "not committed");

    repository.movedLine(2, 1);
    const auto refused = ui::withdrawMerge(repository.state(), false);
    REQUIRE_FALSE(refused);
    CHECK(refused.error().endsWith(QStringLiteral("plan.pongo")));
    repository.commit("After");
    CHECK(repository.state().beforeMerge.isEmpty()); // no longer the last thing
}

TEST_CASE("A merge is not made on a branch that has changed", "[ui][merge]") {
    const Branches repository;
    repository.onVariant([&] { repository.movedLine(1, 3); });
    const auto merge = repository.merge();
    repository.git({"commit", "-q", "--allow-empty", "-m", "Later"});
    CHECK_FALSE(ui::finishMerge(merge, {}));
    CHECK(repository.heightOf(1) == 0);
}

TEST_CASE("A merge that was pushed cannot be withdrawn", "[ui][merge]") {
    const Branches repository;
    const QTemporaryDir server;
    repository.git({"init", "-q", "--bare", server.path()});
    repository.git({"remote", "add", "origin", server.path()});
    repository.git({"push", "-q", "-u", "origin", "main"});
    repository.onVariant([&] { repository.movedLine(1, 3); });
    repository.finish(repository.merge());
    CHECK_FALSE(repository.state().beforeMerge.isEmpty());
    repository.git({"push", "-q"});
    CHECK(repository.state().beforeMerge.isEmpty());
}

TEST_CASE("Merging runs programs only with consent", "[ui][merge]") {
    const Branches repository;
    repository.onVariant([&] { repository.movedLine(1, 3); });
    repository.hook("post-merge");
    repository.hook("reference-transaction");
    CHECK(repository.state().runs.size() == 2);
    const auto merge = repository.merge();
    repository.finish(merge);
    REQUIRE(ui::withdrawMerge(repository.state(), false));
    CHECK_FALSE(repository.ran());
}

namespace {

struct MergeShown {
    const Branches& repository;
    ui::MainWindow window{};
    ui::CommitPanel* panel{window.findChild<ui::CommitPanel*>()};
    QToolButton* merge{panel->findChild<QToolButton*>(QStringLiteral("commitMerge"))};
    QLabel* result{panel->findChild<QLabel*>(QStringLiteral("commitResult"))};
    QTabBar* tabs{window.findChild<QTabBar*>(QStringLiteral("drawingTabs"))};

    explicit MergeShown(const Branches& in) : repository{in} {
        window.resize(1400, 900);
        window.show();
        REQUIRE(window.openDrawingFile(repository.plan));
        panel->show();
        REQUIRE(waitFor([&] { return merge->isVisible() && merge->isEnabled(); }));
    }
    /// Presses a button of the next window, once it can be pressed.
    void pressNext(const char* dialog, const char* button) {
        auto* timer = new QTimer{&window};
        QObject::connect(timer, &QTimer::timeout, timer, [=] {
            auto* shown = QApplication::activeModalWidget();
            if (shown == nullptr || shown->objectName() != QLatin1String{dialog}) {
                return;
            }
            for (auto* one : shown->findChildren<QPushButton*>()) {
                if ((one->objectName() == QLatin1String{button} || one->text() == QString::fromUtf8(button)) && one->isEnabled()) {
                    timer->deleteLater();
                    one->click();
                    return;
                }
            }
        });
        timer->start(20);
    }
    template <typename Widget> Widget* find(const char* name) const { return window.findChild<Widget*>(QLatin1String{name}); }
    void press(const char* name) const {
        auto* button = find<QPushButton>(name);
        REQUIRE(button != nullptr);
        REQUIRE(button->isEnabled());
        button->click();
    }
};

} // namespace

TEST_CASE("A branch is merged by clicking", "[ui][merge]") {
    const Branches repository;
    repository.onVariant([&] {
        repository.movedLine(1, 3);
        repository.write(QStringLiteral("plan.lsp"), "(a)\n(theirs)\n(c)\n(d)\n");
    });
    repository.movedLine(1, 7);
    repository.write(QStringLiteral("plan.lsp"), "(a)\n(mine)\n(c)\n(d)\n");
    repository.commit("Main");
    const auto before = repository.git({"rev-parse", "HEAD"});
    MergeShown shown{repository};
    const int tabs = shown.tabs->count();

    shown.pressNext("mergeBranches", "mergeStart");
    shown.merge->click();
    REQUIRE(shown.tabs->count() == tabs + 1);
    CHECK(shown.tabs->tabText(shown.tabs->currentIndex()) == QStringLiteral("Połączenie: variant"));
    auto* finish = shown.find<QPushButton>("mergeFinish");
    CHECK_FALSE(finish->isEnabled());
    const auto* list = shown.find<QTreeWidget>("mergeQuestions");
    REQUIRE(list->topLevelItemCount() == 2);
    CHECK(list->topLevelItem(1)->child(0)->text(0) == QStringLiteral("Linia – zmiana w obu wersjach (kształt lub położenie)"));

    // The lines first.
    CHECK(shown.find<QPlainTextEdit>("mergeLinesMine")->toPlainText().contains(QStringLiteral("(mine)")));
    shown.press("mergeTheirs");
    CHECK(shown.find<QPlainTextEdit>("mergeLinesResult")->toPlainText() == QStringLiteral("(a)\n(theirs)\n(c)\n(d)"));
    shown.press("mergeNext");
    auto* drawn = shown.find<QWidget>("mergeDrawingResult");
    REQUIRE(drawn->isVisible());
    const auto isMarked = [&] {
        const auto picture = drawn->grab().toImage();
        const auto color = ui::ComparedLook::colors(true).changed;
        for (int y = 0; y < picture.height(); ++y) {
            if (picture.pixelColor(picture.width() / 2, y) == color) {
                return true;
            }
        }
        return false;
    };
    CHECK(waitFor(isMarked));
    shown.press("mergeBoth");
    CHECK(list->topLevelItem(1)->child(0)->text(1) == QStringLiteral("obie"));
    CHECK(finish->isEnabled());
    CHECK(repository.git({"rev-parse", "HEAD"}) == before);

    // Closing the tab asks first.
    shown.pressNext("giveUpMerge", "Łącz dalej");
    shown.press("mergeGiveUp");
    CHECK(shown.tabs->count() == tabs + 1);

    shown.press("mergeFinish");
    REQUIRE(waitFor([&] { return shown.find<QTreeWidget>("mergeCame")->isVisible(); }));
    CHECK(shown.result->text() == QStringLiteral("Zmiany z variant są w main."));
    CHECK(repository.plan1().entityCount() == 3);
    CHECK(repository.read("plan.lsp") == "(a)\n(theirs)\n(c)\n(d)\n");
    const auto* changes = shown.find<QTreeWidget>("differenceChanges");
    CHECK(waitFor([&] { return changes->topLevelItemCount() == 1; })); // the line that has come

    shown.pressNext("withdrawMerge", "Cofnij");
    shown.press("mergeWithdraw");
    REQUIRE(waitFor([&] { return repository.git({"rev-parse", "HEAD"}) == before && shown.tabs->count() == tabs; }));
    CHECK(repository.heightOf(1) == 7);
    auto* canvas = shown.window.findChild<ui::CanvasWidget*>();
    CHECK(canvas->isVisible());
    canvas->selectAll();
    CHECK(canvas->selectedEntityIds().size() == 2);
}

TEST_CASE("Merging without questions shows what has come", "[ui][merge]") {
    const Branches repository;
    repository.onVariant([&] { repository.movedLine(1, 3); });
    MergeShown shown{repository};
    shown.pressNext("mergeBranches", "mergeStart");
    shown.merge->click();
    REQUIRE(waitFor([&] { const auto* came = shown.find<QTreeWidget>("mergeCame"); return came != nullptr && came->isVisible(); }));
    CHECK(repository.heightOf(1) == 3);
    CHECK_FALSE(shown.window.isWindowModified());

    // Nothing more to merge: the button stays off.
    QTimer::singleShot(0, &shown.window, [&] {
        auto* dialog = QApplication::activeModalWidget();
        const auto* about = dialog->findChild<QLabel*>(QStringLiteral("mergeAbout"));
        CHECK(waitFor([&] { return about->text().startsWith(QStringLiteral("Nie ma czego")); }));
        CHECK_FALSE(dialog->findChild<QPushButton*>(QStringLiteral("mergeStart"))->isEnabled());
        qobject_cast<QDialog*>(dialog)->reject();
    });
    REQUIRE(waitFor([&] { return shown.merge->isEnabled(); }));
    shown.merge->click();
}
