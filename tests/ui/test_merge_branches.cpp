// Merging a branch into another one: in git, and what the user sees.

#include "../../src/ui/src/GitMerge.hpp"
#include "../../src/ui/src/MergeSides.hpp"
#include "git_repository.hpp"

#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QComboBox>
#include <QDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSettings>
#include <QTabBar>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <functional>
#include <iostream>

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
        tell(button);
        auto* timer = new QTimer{&window};
        QObject::connect(timer, &QTimer::timeout, timer, [=, polls = 0]() mutable {
            auto* shown = QApplication::activeModalWidget();
            constexpr int kTooMany = 1500; // half a minute
            if (shown != nullptr && ++polls > kTooMany) { // else the test would never end
                QString text = shown->objectName();
                for (const auto* label : shown->findChildren<QLabel*>()) {
                    text += QLatin1Char{'|'} + label->text();
                }
                tell(text.toUtf8().constData());
                FAIL_CHECK(text.toStdString());
                timer->deleteLater();
                qobject_cast<QDialog*>(shown)->reject();
                return;
            }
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
    /// The last words, should the test hang on a computer that we cannot see.
    static void tell(const char* step) { std::cerr << "step: " << step << std::endl; }
    void press(const char* name) const {
        tell(name);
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

namespace {

/// The repository, a server and somebody else with a copy.
struct Shared : Branches {
    QTemporaryDir server{};
    QTemporaryDir other{};

    Shared() {
        git({"init", "-q", "--bare", "-b", "main", server.path()});
        git({"remote", "add", "origin", server.path()});
        git({"push", "-q", "-u", "origin", "main"});
        git({"clone", "-q", server.path(), other.path()});
    }
    void theirs(const char* name, const QByteArray& contents) const {
        QFile file{other.filePath(QLatin1String{name})};
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(contents);
        file.close();
        git({"-C", other.path(), "add", "-A"});
        git({"-C", other.path(), "-c", "user.name=B", "-c", "user.email=b@example.com", "commit", "-q", "-m", "Theirs"});
        git({"-C", other.path(), "push", "-q"});
    }
    void mine(const char* name, const QByteArray& contents) const {
        write(QLatin1String{name}, contents);
        commit("Mine");
    }
    QString onServer() const { return git({"--git-dir", server.path(), "rev-parse", "main"}); }
};

} // namespace

TEST_CASE("Commits of others are got and merged", "[ui][merge][server]") {
    const Shared shared;
    shared.theirs("their.txt", "theirs");
    shared.theirs("plan.lsp", "(a)\n(b)\n(c)\n(theirs)\n");
    shared.mine("plan.lsp", "(mine)\n(b)\n(c)\n(d)\n");
    auto state = shared.state();
    CHECK(state.upstream == QStringLiteral("origin/main"));
    CHECK(state.waiting == 0); // not known yet
    const auto variant = shared.git({"rev-parse", "variant"});
    // Settings of a repository that would write over a branch here.
    shared.git({"config", "--add", "remote.origin.fetch", "+refs/heads/main:refs/heads/variant"});
    REQUIRE(ui::getCommits(state));
    CHECK(shared.git({"rev-parse", "variant"}) == variant);
    state = shared.state();
    CHECK(state.waiting == 2);
    CHECK(state.unsent == 1);
    CHECK(shared.git({"status", "--porcelain"}).isEmpty());

    shared.git({"branch", "origin/main"}); // not to be taken for the one of the server
    auto merge = ui::planMerge(shared.state(), state.upstream, false);
    REQUIRE(merge);
    CHECK(merge->isFromServer());
    CHECK(merge->commits == 2);
    CHECK(merge->questions() == 0);
    shared.finish(*merge);
    CHECK(shared.read("plan.lsp") == "(mine)\n(b)\n(c)\n(theirs)\n");
    state = shared.state();
    CHECK(state.waiting == 0);
    CHECK(state.unsent == 2);
    CHECK_FALSE(state.beforeMerge.isEmpty());
    REQUIRE(ui::sendCommits(state));
    CHECK(shared.onServer() == shared.git({"rev-parse", "HEAD"}));
}

TEST_CASE("Getting commits needs consent for what it would run", "[ui][merge][server]") {
    const Repository repository;
    repository.git({"remote", "add", "origin", "https://example.com/drawings.git"});
    repository.git({"remote", "set-url", "--push", "origin", "https://example.com/other.git"});
    CHECK(repository.state().serverRuns.isEmpty());
    repository.git({"config", "remote.origin.uploadpack", "ran"});
    repository.git({"config", "core.alternateRefsCommand", "ran"});
    CHECK(repository.state().serverRuns.size() == 2);
    repository.git({"config", "remote.origin.url", "ext::sh -c 'echo ran >> ran.txt'"});
    CHECK(repository.state().serverRuns.size() == 3);
    CHECK_FALSE(ui::getCommits(repository.state()));
    CHECK_FALSE(repository.ran());
}

TEST_CASE("A refused push leads to merging and pushing again", "[ui][merge][server]") {
    const Shared shared;
    shared.theirs("plan.lsp", "(a)\n(theirs)\n(c)\n(d)\n");
    shared.mine("plan.lsp", "(a)\n(mine)\n(c)\n(d)\n");
    MergeShown shown{shared};
    auto* push = shown.find<QToolButton>("commitSend");
    REQUIRE(waitFor([&] { return push->isEnabled(); }));
    CHECK_FALSE(shown.find<QLabel>("commitNews")->isVisible());
    shown.pressNext("allowServer", "Uruchamiaj zawsze");
    shown.pressNext("mayGetCommits", "Pobierz i połącz");
    shown.pressNext("mergeBranches", "mergeStart");
    push->click();
    REQUIRE(waitFor([&] { const auto* one = shown.find<QPushButton>("mergeTheirs"); return one != nullptr && one->isVisible(); }));
    CHECK(shown.find<QLabel>("commitNews")->text() == QStringLiteral("Nowe commity na serwerze: 1"));
    CHECK(shown.find<QLabel>("commitNews")->isVisible());
    shown.press("mergeTheirs");
    shown.press("mergeFinish");
    REQUIRE(waitFor([&] { return shown.result->text() == QStringLiteral("Zmiany z origin/main są w main. Teraz możesz wypchnąć swoje."); }));
    CHECK(shown.find<QPushButton>("mergeWithdraw")->isVisible());
    REQUIRE(waitFor([&] { return push->isEnabled() && !shown.find<QLabel>("commitNews")->isVisible(); }));
    push->click();
    REQUIRE(waitFor([&] { return shown.result->text() == QStringLiteral("Commity są na serwerze."); }));
    CHECK(shared.onServer() == shared.git({"rev-parse", "HEAD"}));
}

TEST_CASE("The panel gets what is new on the server", "[ui][merge][server]") {
    const Shared shared;
    MergeShown shown{shared};
    auto* get = shown.find<QToolButton>("commitGet");
    REQUIRE(waitFor([&] { return get->isEnabled(); }));
    shown.pressNext("allowServer", "Uruchamiaj zawsze");
    get->click();
    REQUIRE(waitFor([&] { return shown.result->text() == QStringLiteral("Na serwerze nie ma nowych commitów."); }));

    shared.theirs("their.txt", "theirs");
    REQUIRE(waitFor([&] { return get->isEnabled(); }));
    shown.pressNext("mergeBranches", "mergeStart");
    get->click();
    REQUIRE(waitFor([&] { return shown.result->text() == QStringLiteral("Zmiany z origin/main są w main."); }));
    CHECK(shared.read("their.txt") == "theirs");
    CHECK(shown.find<QTreeWidget>("mergeCame")->isVisible());
    CHECK_FALSE(shown.find<QPushButton>("mergeWithdraw")->isVisible()); // it is on the server already
}

TEST_CASE("A repository with a first commit of its own is merged", "[ui][merge][server]") {
    const Branches repository;
    const QTemporaryDir server;
    const QTemporaryDir other;
    repository.git({"init", "-q", "--bare", "-b", "main", server.path()});
    repository.git({"clone", "-q", server.path(), other.path()});
    QFile readme{other.filePath(QStringLiteral("notes.txt"))};
    REQUIRE(readme.open(QIODevice::WriteOnly));
    readme.write("drawings");
    readme.close();
    repository.git({"-C", other.path(), "add", "-A"});
    repository.git({"-C", other.path(), "-c", "user.name=B", "-c", "user.email=b@example.com", "commit", "-q", "-m", "Initial commit"});
    repository.git({"-C", other.path(), "push", "-q", "origin", "HEAD:main"});
    repository.git({"remote", "add", "origin", server.path()});

    const auto refused = ui::sendCommits(repository.state());
    REQUIRE_FALSE(refused);
    CHECK(refused.error().behind);
    REQUIRE(ui::getCommits(repository.state()));
    const auto state = repository.state();
    CHECK(state.waiting == 1);
    const auto merge = ui::planMerge(state, state.upstream, false);
    REQUIRE(merge);
    CHECK(merge->unrelated);
    CHECK_FALSE(merge->forward);
    REQUIRE(merge->questions() == 1); // the same file in both
    repository.finish(*merge, {{Keep::Theirs}});
    CHECK(repository.read("notes.txt") == "drawings");
    CHECK(repository.plan1().entityCount() == 2);
    CHECK(repository.git({"status", "--porcelain"}).isEmpty());
    REQUIRE(ui::sendCommits(repository.state()));
}

TEST_CASE("A project is cloned into a new folder", "[ui][clone][server]") {
    const Shared shared;
    const QTemporaryDir disk;
    const auto target = disk.filePath(QStringLiteral("drawings"));
    const auto address = QStringLiteral("https://example.com/drawings.git");
    shared.git({"config", "--global", QStringLiteral("url.%1.insteadOf").arg(QDir::fromNativeSeparators(shared.server.path())), address});

    SECTION("by clicking") {
        ui::MainWindow window;
        window.show();
        QTimer::singleShot(100, &window, [&] {
            auto* dialog = QApplication::activeModalWidget();
            auto* go = dialog->findChild<QPushButton*>(QStringLiteral("cloneGo"));
            CHECK_FALSE(go->isEnabled());
            dialog->findChild<QLineEdit*>(QStringLiteral("cloneFolder"))->setText(disk.path());
            dialog->findChild<QLineEdit*>(QStringLiteral("cloneAddress"))->setText(address);
            CHECK(dialog->findChild<QLineEdit*>(QStringLiteral("cloneName"))->text() == QStringLiteral("drawings"));
            go->click();
            const auto* files = dialog->findChild<QListWidget*>(QStringLiteral("cloneFiles"));
            CHECK(waitFor([&] { return files->isVisible(); }));
            CHECK(files->count() == 2);
            go->click(); // the first one: a drawing
        });
        window.findChild<QPushButton*>(QStringLiteral("startClone"))->click();
        CHECK(QFile::exists(target + QStringLiteral("/plan.pongo")));
        const auto* canvas = window.findChild<ui::CanvasWidget*>();
        CHECK(canvas->isVisible());
        CHECK(window.findChild<ui::CommitPanel*>()->isVisible());
        CHECK(window.findChild<QTabBar*>(QStringLiteral("drawingTabs"))->count() == 2);
    }
    SECTION("not over another folder") {
        REQUIRE(QDir{disk.path()}.mkdir(QStringLiteral("drawings")));
        CHECK_FALSE(ui::cloneRepository(address, target));
        CHECK(QDir{target}.exists());
    }
    SECTION("nothing stays of what failed") {
        const auto nowhere = QDir::fromNativeSeparators(disk.filePath(QStringLiteral("nowhere")));
        shared.git({"config", "--global", QStringLiteral("url.%1.insteadOf").arg(nowhere), "https://example.com/none.git"});
        const auto failed = ui::cloneRepository(QStringLiteral("https://example.com/none.git"), target);
        REQUIRE_FALSE(failed);
        CHECK(failed.error().startsWith(QStringLiteral("Serwer nie zna tego repozytorium")));
        CHECK_FALSE(QDir{target}.exists());
        CHECK_FALSE(ui::cloneRepository(QDir::fromNativeSeparators(shared.server.path()), target)); // not a network
        CHECK_FALSE(QDir{target}.exists());
        const std::atomic<bool> stop{true};
        const auto stopped = ui::cloneRepository(address, target, &stop);
        CHECK(QDir{target}.exists() == stopped.has_value()); // git may have been quick
    }
    CHECK(ui::folderForAddress(QStringLiteral("git@example.com:name/my plan.git/")) == QStringLiteral("my-plan"));
    CHECK(ui::folderForAddress(QStringLiteral("https://github.com/name/drawings")) == QStringLiteral("drawings"));
    CHECK(ui::folderForAddress(QStringLiteral("https://example.com/..")) == QStringLiteral("-"));
}

TEST_CASE("Versions with lines of different lengths scroll together", "[ui][merge]") {
    const QString longLine(300, QLatin1Char{'x'});
    const std::vector<ui::TextPiece> pieces{{.clash = true, .mine = {QStringLiteral("mine")}, .theirs = {longLine + longLine}}, {.mine = {longLine}}};
    ui::MergeLines lines;
    lines.resize(600, 200);
    lines.show();
    lines.fill(pieces, {}, std::nullopt);
    std::array<QScrollBar*, 3> bars{};
    std::ranges::transform(std::array{"mergeLinesMine", "mergeLinesResult", "mergeLinesTheirs"}, bars.begin(), [&](const char* name) {
        return lines.findChild<QPlainTextEdit*>(QLatin1String{name})->horizontalScrollBar();
    });
    REQUIRE(bars[0]->maximum() > 0);
    REQUIRE(bars[2]->maximum() > bars[0]->maximum());
    for (auto* moved : bars) {
        for (const int to : {moved->maximum(), 10, moved->maximum(), 0}) { // ends, however long the others are
            moved->setValue(to);
            CHECK(moved->value() == to);
            CHECK(std::ranges::all_of(bars, [to](const auto* bar) { return bar->value() == std::min(to, bar->maximum()); }));
        }
    }
}
