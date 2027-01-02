// COMMIT: changes in the repository of the drawing and commits of them.

#include "git_repository.hpp"

#include "../../src/ui/src/CodeEdit.hpp"

#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/CommitPanel.hpp>
#include <pongocad/ui/CompareDialog.hpp>
#include <pongocad/ui/DifferencePage.hpp>
#include <pongocad/ui/GitBranches.hpp>
#include <pongocad/ui/GitChanges.hpp>
#include <pongocad/ui/GitVersions.hpp>
#include <pongocad/ui/HistoryPanel.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/ScriptEditorPage.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QKeyEvent>
#include <QCheckBox>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTabBar>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>

#include <algorithm>

using namespace pongocad;
using namespace pongocad::test;
namespace geo = core::geometry;
namespace model = core::model;
using Kind = ui::ChangedFile::Kind;

namespace {

struct Shown {
    const Repository& repository;
    ui::MainWindow window{};
    ui::CommitPanel* panel{window.findChild<ui::CommitPanel*>()};
    QTreeWidget* files{panel->findChild<QTreeWidget*>(QStringLiteral("commitFiles"))};
    QTreeWidget* changes{panel->findChild<QTreeWidget*>(QStringLiteral("commitChanges"))};
    QPlainTextEdit* message{panel->findChild<QPlainTextEdit*>(QStringLiteral("commitMessage"))};
    QPushButton* button{panel->findChild<QPushButton*>(QStringLiteral("commitButton"))};
    QLabel* about{panel->findChild<QLabel*>(QStringLiteral("commitAbout"))};
    QLabel* result{panel->findChild<QLabel*>(QStringLiteral("commitResult"))};

    explicit Shown(const Repository& from) : repository{from} {
        window.resize(1400, 900);
        window.show();
        REQUIRE(window.openDrawingFile(repository.plan));
        run("COMMIT");
    }
    void run(const char* command) {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromUtf8(command)));
        QApplication::processEvents();
    }
    QTreeWidgetItem* row(const char* name) const {
        const auto found = files->findItems(QString::fromUtf8(name), Qt::MatchExactly | Qt::MatchRecursive);
        return found.isEmpty() ? nullptr : found.front();
    }
    void eraseAll() {
        window.findChild<ui::CanvasWidget*>()->selectAll();
        run("_ERASE");
    }
};

} // namespace

TEST_CASE("Changes since the last commit are found", "[ui][commit]") {
    const Repository repository;
    CHECK(repository.state().files.empty());
    CHECK(repository.state().branch == QStringLiteral("main"));
    CHECK(repository.state({repository.plan}).files == std::vector<ui::ChangedFile>{{QStringLiteral("plan.pongo"), Kind::Unsaved}});

    repository.save(lines(2), QStringLiteral("plan.pongo"));
    repository.save(lines(2), QStringLiteral("rzut żółty 2.pongo"));
    QFile::remove(repository.folder.filePath(QStringLiteral("notes.txt")));
    const auto state = repository.state({repository.plan});
    REQUIRE(state.files.size() == 3);
    CHECK(state.files[0] == ui::ChangedFile{QStringLiteral("notes.txt"), Kind::Deleted});
    CHECK(state.files[1] == ui::ChangedFile{QStringLiteral("plan.pongo"), Kind::Changed});
    CHECK(state.files[2] == ui::ChangedFile{QStringLiteral("rzut żółty 2.pongo"), Kind::New});
}

TEST_CASE("The repository of a drawing in a folder of it is found", "[ui][commit]") {
    const Repository repository;
    REQUIRE(QDir{repository.folder.path()}.mkpath(QStringLiteral("piętro 1/rzuty")));
    repository.save(lines(1), QStringLiteral("piętro 1/rzuty/a.pongo"));
    const auto state = ui::readRepository(repository.folder.filePath(QStringLiteral("piętro 1/rzuty/a.pongo")), {}, false);
    REQUIRE(state);
    CHECK(state->root == QDir{repository.folder.path()}.canonicalPath());
    CHECK(state->files == std::vector<ui::ChangedFile>{{QStringLiteral("piętro 1/rzuty/a.pongo"), Kind::New}});

    // Never the repository that happens to be where the program was started.
    CHECK_FALSE(ui::readRepository(repository.folder.filePath(QStringLiteral("none/a.pongo")), {}, false));
}

TEST_CASE("Only the chosen files are committed", "[ui][commit]") {
    const Repository repository;
    repository.save(lines(2), QStringLiteral("plan.pongo"));
    repository.save(lines(2), QStringLiteral("żółty 2.pongo"));
    repository.write(QStringLiteral("notes.txt"), "two");
    repository.write(QStringLiteral("other.txt"), "other");
    repository.git({"add", "notes.txt"}); // chosen in another program for later
    const auto state = repository.state();
    const auto done = ui::commitFiles(
        state, {{QStringLiteral("plan.pongo"), Kind::Changed}, {QStringLiteral("żółty 2.pongo"), Kind::New}}, QStringLiteral("Okna\n\n# 20 cm wyżej"), false
    );
    INFO((done ? QString{} : done.error()).toStdString());
    REQUIRE(done);
    CHECK(repository.git({"log", "-1", "--format=%an|%B"}) == QStringLiteral("Łucja|Okna\n\n# 20 cm wyżej"));
    CHECK(repository.git({"-c", "core.quotePath=false", "show", "--name-only", "--format="}) == QStringLiteral("plan.pongo\nżółty 2.pongo"));
    CHECK(repository.git({"diff", "--cached", "--name-only"}) == QStringLiteral("notes.txt"));
    CHECK(repository.state().files.size() == 2);

    QFile::remove(repository.plan);
    REQUIRE(ui::commitFiles(state, {{QStringLiteral("plan.pongo"), Kind::Deleted}}, QStringLiteral("Bez planu"), false));
    CHECK(repository.git({"ls-files", "plan.pongo"}).isEmpty());
}

TEST_CASE("A folder becomes a repository with a first commit", "[ui][commit]") {
    const Repository outside; // for the settings of git
    const QTemporaryDir folder;
    const auto plan = folder.filePath(QStringLiteral("plan.pongo"));
    REQUIRE(io::native::saveFile(lines(1), ui::toPath(plan)));
    REQUIRE(ui::createRepository(folder.path()));
    const auto state = ui::readRepository(plan, {}, false);
    REQUIRE(state);
    CHECK_FALSE(state->hasCommits);
    CHECK(state->branch == QStringLiteral("main"));
    CHECK_FALSE(ui::knowsAuthor(state->root));
    const auto versions = ui::drawingVersions(plan);
    REQUIRE(versions);
    CHECK(versions->empty());
    REQUIRE(ui::setAuthor(state->root, QStringLiteral("Jan"), QStringLiteral("jan@example.com")));
    CHECK(ui::knowsAuthor(state->root));
    REQUIRE(ui::commitFiles(*state, state->files, QStringLiteral("One"), false));
    CHECK(ui::drawingVersions(plan)->size() == 1);
}

TEST_CASE("Programs of a repository run only with consent", "[ui][commit]") {
    const Repository repository;
    repository.write(QStringLiteral(".gitattributes"), "*.pongo filter=trap\n*.txt filter=second\n");
    for (const auto* setting : {"filter.trap.clean", "filter.trap.smudge", "filter.second.process", "core.fsmonitor"}) {
        repository.git({"config", QString::fromLatin1(setting), "echo ran >> ran.txt; cat"});
    }
    repository.git({"config", "filter.trap.required", "true"});
    for (const auto* name : {"pre-commit", "post-commit", "commit-msg", "post-index-change", "reference-transaction"}) {
        repository.hook(name);
    }
    repository.save(lines(2), QStringLiteral("plan.pongo"));
    repository.write(QStringLiteral("notes.txt"), "two");
    const auto state = repository.state();
    CHECK_FALSE(repository.ran());
    CHECK(state.runs.contains(QStringLiteral("pre-commit")));
    CHECK(state.runs.contains(QStringLiteral("filter.trap.clean")));
    const auto done = ui::commitFiles(state, {{QStringLiteral("plan.pongo"), Kind::Changed}}, QStringLiteral("Two"), false);
    INFO((done ? QString{} : done.error()).toStdString());
    REQUIRE(done);
    CHECK_FALSE(repository.ran());

    // A name that would get around it.
    repository.git({"config", "filter.a=b.clean", "echo ran >> ran.txt; cat"});
    CHECK_FALSE(ui::readRepository(repository.plan, {}, false));
    CHECK_FALSE(repository.ran());
}

TEST_CASE("Hooks run in a trusted repository and may refuse", "[ui][commit]") {
    const Repository repository;
    repository.hook("post-commit");
    repository.save(lines(2), QStringLiteral("plan.pongo"));
    REQUIRE(ui::commitFiles(repository.state(), {{QStringLiteral("plan.pongo"), Kind::Changed}}, QStringLiteral("Two"), true));
    CHECK(repository.ran());
    repository.write(QStringLiteral(".git/hooks/pre-commit"), "#!/bin/sh\necho too early >&2\nexit 1\n");
    QFile::setPermissions(repository.folder.filePath(QStringLiteral(".git/hooks/pre-commit")), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    repository.save(lines(3), QStringLiteral("plan.pongo"));
    const auto refused = ui::commitFiles(repository.state(), {{QStringLiteral("plan.pongo"), Kind::Changed}}, QStringLiteral("Three"), true);
    REQUIRE_FALSE(refused);
    CHECK(refused.error().contains(QStringLiteral("too early")));
}

TEST_CASE("COMMIT saves the drawing and commits it", "[ui][commit]") {
    const Repository repository;
    repository.write(QStringLiteral("notes.txt"), "two");
    Shown shown{repository};
    REQUIRE(waitFor([&] { return shown.row("notes.txt") != nullptr; }));
    CHECK(shown.row("notes.txt")->checkState(0) == Qt::Unchecked);
    CHECK(shown.row("plan.pongo") == nullptr);
    shown.eraseAll();
    REQUIRE(waitFor([&] { return shown.row("plan.pongo") != nullptr; }));
    CHECK(shown.row("plan.pongo")->checkState(0) == Qt::Checked);
    CHECK(shown.row("plan.pongo")->text(1) == QStringLiteral("jeszcze niezapisany"));

    shown.files->setCurrentItem(shown.row("plan.pongo"));
    REQUIRE(waitFor([&] { return shown.changes->topLevelItemCount() == 1; }));
    CHECK(shown.changes->topLevelItem(0)->text(0) == QStringLiteral("Usunięte (1)"));

    CHECK_FALSE(shown.button->isEnabled()); // no description
    shown.message->setPlainText(QStringLiteral("Bez ściany"));
    REQUIRE(shown.button->isEnabled());
    shown.button->click();
    REQUIRE(waitFor([&] { return shown.message->toPlainText().isEmpty(); }));
    CHECK(shown.result->text().contains(QStringLiteral("Bez ściany")));
    CHECK(repository.git({"show", "--name-only", "--format=%s"}) == QStringLiteral("Bez ściany\n\nplan.pongo"));
    CHECK_FALSE(shown.window.isWindowModified());
    CHECK(waitFor([&] { return shown.row("plan.pongo") == nullptr; }));
    CHECK(shown.row("notes.txt") != nullptr);
}

TEST_CASE("A drawing is compared with the last commit", "[ui][commit]") {
    const Repository repository;
    repository.save(lines(3), QStringLiteral("plan.pongo"));
    Shown shown{repository};
    REQUIRE(waitFor([&] { return shown.row("plan.pongo") != nullptr; }));
    shown.row("plan.pongo")->setCheckState(0, Qt::Unchecked);
    emit shown.files->itemDoubleClicked(shown.row("plan.pongo"), 0); // ticking quickly must not open anything
    CHECK(shown.window.findChild<ui::DifferencePage*>() == nullptr);
    for (auto* action : shown.window.findChildren<QAction*>()) {
        if (action->text() == QStringLiteral("Porównaj z &ostatnim commitem")) {
            action->trigger();
        }
    }
    const auto* dialog = shown.window.findChild<ui::CompareDialog*>();
    REQUIRE(dialog != nullptr);
    CHECK(dialog->findChild<QTreeWidget*>()->topLevelItem(0)->text(0) == QStringLiteral("Dodane (2)"));
}

TEST_CASE("A chosen change is seen over the drawing", "[ui][commit]") {
    const Repository repository;
    repository.save(lines(3), QStringLiteral("plan.pongo"));
    Shown shown{repository};
    auto* canvas = shown.window.findChild<ui::CanvasWidget*>();
    shown.eraseAll(); // the line of the commit too
    REQUIRE(waitFor([&] { return shown.row("plan.pongo") != nullptr; }));
    shown.files->setCurrentItem(shown.row("plan.pongo"));
    REQUIRE(waitFor([&] { return shown.changes->topLevelItemCount() == 1; }));
    CHECK_FALSE(canvas->showsComparison());

    auto* removed = shown.changes->topLevelItem(0)->child(0);
    const auto view = canvas->shownArea();
    shown.changes->setCurrentItem(removed);
    REQUIRE(canvas->showsPastChange());
    CHECK(canvas->comparedLook()->onlyHere.size() == 1);
    CHECK(canvas->comparedLook()->onlyThere.empty());
    CHECK(canvas->shownArea().width != view.width);
    const auto picture = canvas->grab().toImage();
    const auto red = ui::ComparedLook::colors(true).here;
    CHECK(picture.pixelColor(picture.width() / 2, picture.height() / 2) == red); // it is not in the drawing any more

    // The list is read again when the user comes back to the program.
    shown.panel->refresh();
    waitFor([&] { return shown.changes->topLevelItem(0)->child(0) != removed; });
    CHECK(shown.changes->selectedItems().size() == 1);
    CHECK(canvas->showsPastChange());

    QKeyEvent escape{QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier};
    canvas->handleDynamicKeyPress(&escape);
    CHECK_FALSE(canvas->showsComparison());
    CHECK(shown.changes->selectedItems().isEmpty());

    shown.changes->topLevelItem(0)->setSelected(true); // all of the kind
    CHECK(canvas->showsPastChange());
    shown.run("_UNDO");
    CHECK_FALSE(canvas->showsComparison());

    REQUIRE(waitFor([&] { return shown.changes->topLevelItemCount() == 1 && shown.changes->topLevelItem(0)->text(0).startsWith(QStringLiteral("Dodane")); }));
    shown.changes->setCurrentItem(shown.changes->topLevelItem(0)->child(0));
    CHECK(canvas->comparedLook()->onlyThere.size() == 1);
    shown.run("COMMIT");
    CHECK(shown.panel->isHidden());
    CHECK_FALSE(canvas->showsComparison());
}

TEST_CASE("The menu of git tells why something cannot be done", "[ui][commit][menu]") {
    const Repository repository;
    Shown shown{repository};
    REQUIRE(waitFor([&] { return shown.panel->findChild<QToolButton*>(QStringLiteral("commitBranch"))->text() == QStringLiteral("main"); }));
    repository.git({"remote", "add", "origin", "https://example.com/drawings.git"});
    repository.git({"update-ref", "refs/remotes/origin/main", "main"});
    shown.panel->refresh();
    const auto* push = shown.panel->findChild<QToolButton*>(QStringLiteral("commitSend"));
    REQUIRE(waitFor([&] { return !push->isEnabled(); }));
    shown.panel->sendWaiting();
    CHECK(shown.result->text() == QStringLiteral("Nie ma commitów do wypchnięcia."));
    shown.panel->askForServer();
    CHECK(shown.result->text().endsWith(QStringLiteral("origin")));
}

TEST_CASE("Commits are sent to the server", "[ui][commit][send]") {
    const Repository repository;
    CHECK(repository.state().server.isEmpty());
    const QTemporaryDir server;
    repository.git({"init", "-q", "--bare", "-b", "main", server.path()});
    repository.git({"remote", "add", "origin", server.path()});
    auto state = repository.state();
    CHECK(state.server == QStringLiteral("origin"));
    CHECK(state.serverBranch.isEmpty());
    CHECK(state.unsent == 1);
    CHECK(state.serverRuns == QStringList{server.path()}); // a place on this computer has hooks of its own

    const auto send = [&] {
        const auto done = ui::sendCommits(repository.state());
        INFO((done ? QString{} : done.error().text).toStdString());
        REQUIRE(done);
    };
    send();
    state = repository.state();
    CHECK(state.serverBranch == QStringLiteral("refs/heads/main"));
    CHECK(state.unsent == 0);
    repository.save(lines(2), QStringLiteral("plan.pongo"));
    repository.git({"commit", "-q", "-a", "-m", "Second"});
    CHECK(repository.state().unsent == 1);
    send();
    CHECK(repository.git({"--git-dir", server.path(), "log", "-1", "--format=%s", "main"}) == QStringLiteral("Second"));

    // Somebody else was first: their commit stays.
    const QTemporaryDir other;
    repository.git({"clone", "-q", server.path(), other.path()});
    repository.git({"-C", other.path(), "-c", "user.name=B", "-c", "user.email=b@example.com", "commit", "-q", "--allow-empty", "-m", "Theirs"});
    repository.git({"-C", other.path(), "push", "-q"});
    repository.save(lines(3), QStringLiteral("plan.pongo"));
    repository.git({"commit", "-q", "-a", "-m", "Mine"});
    const auto refused = ui::sendCommits(repository.state());
    REQUIRE_FALSE(refused);
    CHECK(refused.error().text.contains(QStringLiteral("Na serwerze są commity")));
    CHECK(refused.error().behind);
    CHECK(repository.git({"--git-dir", server.path(), "log", "-1", "--format=%s", "main"}) == QStringLiteral("Theirs"));
}

TEST_CASE("What sending would run is told", "[ui][commit][send]") {
    const Repository repository;
    repository.git({"remote", "add", "origin", "https://example.com/drawings.git"});
    CHECK(repository.state().serverRuns.isEmpty());
    for (const auto* address : {"git@example.com:drawings.git", "ssh://git@example.com/drawings.git"}) {
        repository.git({"remote", "set-url", "origin", QString::fromLatin1(address)});
        CHECK(repository.state().serverRuns.isEmpty());
    }
    for (const auto* address : {"ext::sh -c ran", "../evil", "C:/evil", "file:///evil", "-x@y:z"}) {
        CAPTURE(address);
        repository.git({"config", "remote.origin.url", QString::fromLatin1(address)});
        CHECK(repository.state().serverRuns == QStringList{QString::fromLatin1(address)});
    }
    // An address that turns into another one.
    repository.git({"remote", "set-url", "origin", "https://example.com/drawings.git"});
    repository.git({"config", "url.../evil.pushInsteadOf", "https://example.com/"});
    CHECK(repository.state().serverRuns.size() == 1);
    repository.git({"config", "--unset", "url.../evil.pushInsteadOf"});
    repository.git({"config", "core.sshCommand", "ran"});
    repository.git({"config", "credential.https://example.com.helper", "ran"});
    repository.hook("pre-push");
    CHECK(repository.state().serverRuns.size() == 3);

    // Even with consent "ext" is not a way to a server.
    repository.git({"config", "--unset", "core.sshCommand"});
    QFile::remove(repository.folder.filePath(QStringLiteral(".git/hooks/pre-push")));
    repository.git({"config", "remote.origin.url", "ext::sh -c 'echo ran >> ran.txt'"});
    CHECK_FALSE(ui::sendCommits(repository.state()));
    CHECK_FALSE(repository.ran());
}

TEST_CASE("Addresses of servers are checked", "[ui][commit][send]") {
    for (const auto* good : {"https://github.com/name/drawings.git", "https://name@example.com/a.git", "ssh://git@example.com:22/a.git", "git@example.com:a.git"}) {
        CAPTURE(good);
        CHECK(ui::troubleWithAddress(QString::fromLatin1(good)).isEmpty());
    }
    for (const auto* bad : {"", "drawings", "https://name:secret@example.com/a.git", "ext::sh", "C:/a", "https://"}) {
        CAPTURE(bad);
        CHECK_FALSE(ui::troubleWithAddress(QString::fromLatin1(bad)).isEmpty());
    }
    const Repository repository;
    REQUIRE(ui::addServer(repository.state().root, QStringLiteral("https://example.com/a.git")));
    CHECK(repository.state().server == QStringLiteral("origin"));
}

TEST_CASE("The panel commits and sends after consent", "[ui][commit][send]") {
    const Repository repository;
    repository.save(lines(2), QStringLiteral("plan.pongo"));
    Shown shown{repository};
    const auto* push = shown.panel->findChild<QToolButton*>(QStringLiteral("commitSend"));
    auto* both = shown.panel->findChild<QPushButton*>(QStringLiteral("commitAndSend"));
    REQUIRE(waitFor([&] { return shown.row("plan.pongo") != nullptr; }));
    CHECK(both->isVisible());
    shown.message->setPlainText(QStringLiteral("Dwa"));
    QTimer::singleShot(100, [] { qobject_cast<QInputDialog*>(QApplication::activeModalWidget())->reject(); });
    both->click(); // there is no server, so its address is asked for
    CHECK(shown.message->toPlainText() == QStringLiteral("Dwa"));
    CHECK(both->isEnabled());

    const QTemporaryDir server;
    repository.git({"init", "-q", "--bare", "-b", "main", server.path()});
    repository.git({"remote", "add", "origin", server.path()});
    shown.panel->refresh();
    REQUIRE(waitFor([&] { return push->text() == QStringLiteral("1"); }));

    const auto answer = [](bool yes) {
        QTimer::singleShot(100, [yes] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            for (auto* button : box->buttons()) {
                if ((box->buttonRole(button) == QMessageBox::YesRole) == yes) {
                    button->click();
                    return;
                }
            }
        });
    };
    answer(false);
    both->click();
    CHECK(shown.message->toPlainText() == QStringLiteral("Dwa")); // neither sent nor committed
    CHECK(both->isEnabled());
    answer(true);
    both->click();
    REQUIRE(waitFor([&] { return shown.result->text() == QStringLiteral("Commity są na serwerze."); }));
    CHECK(repository.git({"--git-dir", server.path(), "log", "-1", "--format=%s", "main"}) == QStringLiteral("Dwa"));
    CHECK(waitFor([&] { return push->text().isEmpty() && !push->isEnabled(); }));
}

TEST_CASE("The user is asked about programs and about the author", "[ui][commit]") {
    const Repository repository{false};
    repository.hook("pre-commit");
    repository.save(lines(2), QStringLiteral("plan.pongo"));
    Shown shown{repository};
    REQUIRE(waitFor([&] { return shown.row("plan.pongo") != nullptr; }));
    shown.message->setPlainText(QStringLiteral("Dwa"));
    bool asked = false;
    QTimer answers;
    QObject::connect(&answers, &QTimer::timeout, [&] {
        auto* modal = QApplication::activeModalWidget();
        if (auto* box = qobject_cast<QMessageBox*>(modal)) {
            asked = box->informativeText().contains(QStringLiteral("pre-commit"));
            box->defaultButton()->click();
        } else if (auto* dialog = qobject_cast<QDialog*>(modal)) {
            dialog->findChild<QLineEdit*>(QStringLiteral("authorName"))->setText(QStringLiteral("Ewa"));
            dialog->findChild<QLineEdit*>(QStringLiteral("authorAddress"))->setText(QStringLiteral("ewa@example.com"));
            dialog->accept();
        }
    });
    answers.start(50);
    shown.button->click();
    REQUIRE(waitFor([&] { return shown.message->toPlainText().isEmpty(); }));
    CHECK(asked);
    CHECK_FALSE(repository.ran());
    CHECK(repository.git({"log", "-1", "--format=%an %s"}) == QStringLiteral("Ewa Dwa"));
}

TEST_CASE("A drawing outside a repository can get one", "[ui][commit]") {
    const Repository settings;
    const QTemporaryDir folder;
    const auto plan = folder.filePath(QStringLiteral("plan.pongo"));
    REQUIRE(io::native::saveFile(lines(1), ui::toPath(plan)));
    Shown shown{settings};
    REQUIRE(shown.window.openDrawingFile(plan));
    auto* create = shown.panel->findChild<QPushButton*>(QStringLiteral("commitCreate"));
    CHECK(create->isVisible());
    QTimer::singleShot(100, [] { qobject_cast<QMessageBox*>(QApplication::activeModalWidget())->button(QMessageBox::Yes)->click(); });
    create->click();
    REQUIRE(waitFor([&] { return shown.row("plan.pongo") != nullptr; }));
    CHECK(shown.row("plan.pongo")->checkState(0) == Qt::Checked); // new, but it is the one on the screen
    CHECK_FALSE(create->isVisible());
    shown.run("NOWY");
    CHECK(shown.row("plan.pongo") == nullptr);
    CHECK(shown.panel->findChild<QPushButton*>(QStringLiteral("commitSaveFile"))->isVisible());
    CHECK_FALSE(create->isVisible());
}

TEST_CASE("Changes of scripts are shown line by line and committed", "[ui][commit][scripteditor]") {
    const Repository repository;
    repository.write(QStringLiteral("plan.lsp"), "(a)\r\n(b)\r\n(c)\r\n");
    repository.git({"add", "plan.lsp"});
    repository.git({"commit", "-q", "-m", "Script"});
    QSettings{}.remove(QStringLiteral("scriptEditor"));
    Shown shown{repository};
    auto* page = shown.window.findChild<ui::ScriptEditorPage*>();
    shown.run("_SCRIPTEDITOR");
    page->openFile(repository.folder.filePath(QStringLiteral("plan.lsp")));
    REQUIRE(shown.panel->isVisible()); // beside the script as beside the drawing
    shown.window.findChild<QToolButton*>(QStringLiteral("scriptCommit"))->click();
    CHECK_FALSE(shown.panel->isVisible());
    shown.window.findChild<QToolButton*>(QStringLiteral("scriptCommit"))->click();
    REQUIRE(waitFor([&] { return shown.about->text().contains(QStringLiteral("Od ostatniego commita nic")); }));

    auto* edit = page->findChildren<ui::CodeEdit*>().constLast();
    edit->moveCursor(QTextCursor::End);
    edit->insertPlainText(QStringLiteral("(d)\n"));
    REQUIRE(waitFor([&] { return edit->changes() == std::vector<ui::LineChange>{{3, 0, 3, 1}}; }));
    REQUIRE(waitFor([&] { return shown.row("plan.lsp") != nullptr; })); // before it is saved
    auto* row = shown.row("plan.lsp");
    CHECK(row->checkState(0) == Qt::Checked);
    shown.files->setCurrentItem(row);
    auto* summary = shown.panel->findChild<QLabel*>(QStringLiteral("commitSummary"));
    REQUIRE(waitFor([&] { return summary->text() == QStringLiteral("Wiersze dodane: 1, usunięte: 0"); }));
    const auto* lines = shown.panel->findChild<QPlainTextEdit*>(QStringLiteral("commitLines"));
    CHECK(lines->toPlainText() == QStringLiteral("Wiersz 2\n  (b)\n  (c)\n+ (d)"));

    shown.message->setPlainText(QStringLiteral("Longer"));
    shown.button->click();
    REQUIRE(waitFor([&] { return shown.result->text().contains(QStringLiteral("Longer")); }));
    CHECK(repository.git({"show", "HEAD:plan.lsp"}).endsWith(QStringLiteral("(d)")));
    CHECK(waitFor([&] { return edit->changes().empty(); }));

    shown.window.findChild<QTabBar*>(QStringLiteral("drawingTabs"))->setCurrentIndex(0);
    CHECK_FALSE(shown.panel->isVisible()); // the start page has no panels
    shown.run("_SCRIPTEDITOR");
    CHECK(shown.panel->isVisible()); // as it was left
    QSettings{}.remove(QStringLiteral("scriptEditor"));
}

TEST_CASE("HISTORY offers a repository where there is none", "[ui][commit][history]") {
    const Repository settings; // where git looks for the author
    const QTemporaryDir folder;
    const auto plan = folder.filePath(QStringLiteral("plan.pongo"));
    REQUIRE(io::native::saveFile(lines(1), ui::toPath(plan)));
    Shown shown{settings};
    REQUIRE(shown.window.openDrawingFile(plan));
    shown.run("COMMIT"); // closes it
    shown.run("_HISTORY");
    const auto* history = shown.window.findChild<ui::HistoryPanel*>();
    const auto link = [&](const char* name) { return history->findChild<QPushButton*>(QLatin1String{name}); };
    REQUIRE(waitFor([&] { return link("historyCreate")->isVisible(); }));
    CHECK(link("historyShare")->isVisible());
    CHECK(link("historySaveVersion")->isVisible());
    CHECK_FALSE(link("historySaveFile")->isVisible());
    CHECK_FALSE(history->findChild<QTreeWidget*>(QStringLiteral("versions"))->isVisible());
    link("historyAboutGit")->click();
    CHECK(shown.window.findChild<QDockWidget*>(QStringLiteral("HelpPanel"))->isVisible());

    QTimer::singleShot(100, [] {
        QTimer::singleShot(100, [] {
            auto* address = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
            address->setTextValue(QStringLiteral("https://example.com/plan.git"));
            address->accept();
        });
        qobject_cast<QMessageBox*>(QApplication::activeModalWidget())->button(QMessageBox::Yes)->click();
    });
    link("historyShare")->click();
    CHECK(shown.panel->isVisible()); // for the first commit
    CHECK(waitFor([&] { return shown.row("plan.pongo") != nullptr; }));
    CHECK(waitFor([&] { return !link("historyCreate")->isVisible(); }));
    QFile config{folder.filePath(QStringLiteral(".git/config"))};
    REQUIRE(config.open(QIODevice::ReadOnly));
    CHECK(config.readAll().contains("https://example.com/plan.git"));
}

TEST_CASE("HISTORY shows the commits of a script", "[ui][commit][history][scripteditor]") {
    const Repository repository;
    const auto file = repository.folder.filePath(QStringLiteral("plan.lsp"));
    repository.write(QStringLiteral("plan.lsp"), "(a)\n(b)\n");
    repository.git({"add", "plan.lsp"});
    repository.git({"commit", "-q", "-m", "First"});
    repository.write(QStringLiteral("plan.lsp"), "(a)\n(x)\n");
    repository.git({"commit", "-q", "-a", "-m", "Second"});
    QSettings{}.remove(QStringLiteral("scriptEditor"));
    Shown shown{repository};
    auto* page = shown.window.findChild<ui::ScriptEditorPage*>();
    shown.run("_SCRIPTEDITOR");
    page->openFile(file);
    shown.window.findChild<QToolButton*>(QStringLiteral("scriptHistory"))->click();
    auto* history = shown.window.findChild<ui::HistoryPanel*>();
    REQUIRE(history->isVisible());
    auto* versions = history->findChild<QTreeWidget*>(QStringLiteral("versions"));
    history->findChild<QCheckBox*>(QStringLiteral("historyOnlyFile"))->click();
    REQUIRE(waitFor([&] { return versions->topLevelItemCount() == 2; }));
    CHECK_FALSE(history->findChild<QAction*>(QStringLiteral("historySave"))->isVisible());

    const auto* changed = history->findChild<QPlainTextEdit*>(QStringLiteral("historyLines"));
    const auto shows = [&](const QString& text) { return waitFor([&] { return changed->toPlainText() == text; }); };
    versions->topLevelItem(0)->setSelected(true);
    CHECK(shows(QStringLiteral("Wiersz 1\n  (a)\n- (b)\n+ (x)")));
    versions->clearSelection();
    versions->topLevelItem(1)->setSelected(true);
    CHECK(shows(QStringLiteral("Wiersz 1\n+ (a)\n+ (b)")));
    page->findChildren<ui::CodeEdit*>().constLast()->setPlainText(QStringLiteral("(a)\n(b)\n(c)"));
    emit versions->itemDoubleClicked(versions->topLevelItem(1), 0);
    CHECK(shows(QStringLiteral("Wiersz 1\n  (a)\n  (b)\n+ (c)"))); // as it is in the editor

    const int open = page->count();
    history->findChild<QAction*>(QStringLiteral("historyOpen"))->trigger();
    REQUIRE(page->count() == open + 1);
    CHECK(page->text(open) == QStringLiteral("(a)\n(b)\n"));
    CHECK(page->path(open).isEmpty()); // not over the script
    QSettings{}.remove(QStringLiteral("scriptEditor"));
    QSettings{}.remove(QStringLiteral("history"));
}

TEST_CASE("HISTORY shows the same commits beside a drawing and a script", "[ui][commit][history][scripteditor]") {
    const Repository repository; // one commit, with plan.pongo
    repository.write(QStringLiteral("plan.lsp"), "(a)\n(b)\n");
    repository.git({"add", "plan.lsp"});
    repository.git({"commit", "-q", "-m", "Script"});
    repository.save(lines(3), QStringLiteral("plan.pongo"));
    repository.write(QStringLiteral("plan.lsp"), "(a)\n(x)\n");
    repository.write(QStringLiteral("notes.txt"), "one\n");
    repository.git({"add", "-A"});
    repository.git({"commit", "-q", "-m", "Both"});
    repository.write(QStringLiteral("new.lsp"), "(new)\n");

    QSettings{}.remove(QStringLiteral("scriptEditor"));
    QSettings{}.remove(QStringLiteral("history"));
    Shown shown{repository};
    shown.run("_HISTORY");
    auto* history = shown.window.findChild<ui::HistoryPanel*>();
    auto* versions = history->findChild<QTreeWidget*>(QStringLiteral("versions"));
    auto* files = history->findChild<QTreeWidget*>(QStringLiteral("historyFiles"));
    auto* changes = history->findChild<QTreeWidget*>(QStringLiteral("historyChanges"));
    const auto* changed = history->findChild<QPlainTextEdit*>(QStringLiteral("historyLines"));
    const auto* summary = history->findChild<QLabel*>(QStringLiteral("historySummary"));
    const auto row = [&](const char* name) {
        const auto found = files->findItems(QString::fromUtf8(name), Qt::MatchExactly | Qt::MatchRecursive);
        return found.isEmpty() ? nullptr : found.front();
    };
    const auto subjects = [&] {
        QStringList out;
        for (int i = 0; i < versions->topLevelItemCount(); ++i) {
            out << versions->topLevelItem(i)->text(0);
        }
        return out;
    };
    REQUIRE(waitFor([&] { return versions->topLevelItemCount() == 3; }));
    const auto all = subjects();
    CHECK(all.front() == QStringLiteral("Both"));

    versions->topLevelItem(0)->setSelected(true);
    REQUIRE(waitFor([&] { return row("plan.pongo") != nullptr; }));
    CHECK(row("plan.lsp") != nullptr);
    CHECK(row("notes.txt") != nullptr);
    CHECK(files->currentItem() == row("plan.pongo")); // the one at hand
    REQUIRE(waitFor([&] { return changes->topLevelItemCount() > 0; }));
    CHECK(summary->text().startsWith(QStringLiteral("Obiekty zmienione w tym commicie: ")));
    files->setCurrentItem(row("plan.lsp"));
    CHECK(waitFor([&] { return changed->toPlainText() == QStringLiteral("Wiersz 1\n  (a)\n- (b)\n+ (x)"); }));

    // A script that is not in any commit: the repository is the same.
    auto* page = shown.window.findChild<ui::ScriptEditorPage*>();
    shown.run("_SCRIPTEDITOR");
    page->openFile(repository.folder.filePath(QStringLiteral("new.lsp")));
    CHECK(history->isVisible());
    REQUIRE(waitFor([&] { return versions->topLevelItemCount() == 3; }));
    CHECK(subjects() == all);

    // A change of a drawing is shown in the drawing, with the panel still there.
    versions->clearSelection();
    versions->topLevelItem(0)->setSelected(true);
    REQUIRE(waitFor([&] { return row("plan.pongo") != nullptr; }));
    files->setCurrentItem(row("plan.pongo"));
    REQUIRE(waitFor([&] { return changes->topLevelItemCount() > 0; }));
    changes->setCurrentItem(changes->topLevelItem(0)->child(0));
    CHECK(shown.window.findChild<ui::CanvasWidget*>()->isVisible());
    CHECK(shown.window.findChild<ui::CanvasWidget*>()->showsPastChange());
    CHECK(history->isVisible());
    CHECK(subjects() == all);

    // Two commits: what has changed between them.
    versions->clearSelection();
    versions->topLevelItem(0)->setSelected(true);
    versions->topLevelItem(2)->setSelected(true);
    REQUIRE(waitFor([&] { return row("plan.lsp") != nullptr && row("plan.lsp")->text(1) == QStringLiteral("nowy"); }));

    shown.run("_SCRIPTEDITOR");
    page->openFile(repository.folder.filePath(QStringLiteral("new.lsp")));
    history->findChild<QCheckBox*>(QStringLiteral("historyOnlyFile"))->click();
    CHECK(waitFor([&] { return history->findChild<QLabel*>(QStringLiteral("historyState"))->text().startsWith(QStringLiteral("Ten skrypt nie ma")); }));
    CHECK(versions->topLevelItemCount() == 0);
    QSettings{}.remove(QStringLiteral("scriptEditor"));
    QSettings{}.remove(QStringLiteral("history"));
}

TEST_CASE("The files of a commit are listed", "[ui][commit][history]") {
    using Kind = ui::ChangedFile::Kind;
    const Repository repository;
    const auto root = ui::repositoryOf(repository.plan);
    const auto head = [&] { return repository.git({"rev-parse", "HEAD"}).trimmed(); };
    const auto first = head();
    CHECK(ui::filesOfVersion(root, first) == std::vector<ui::ChangedFile>{{QStringLiteral("notes.txt"), Kind::New}, {QStringLiteral("plan.pongo"), Kind::New}});
    repository.git({"branch", "side"});
    REQUIRE(QDir{root}.mkpath(QStringLiteral("żółte")));
    repository.write(QStringLiteral("żółte/a b.lsp"), "(one)\n(two)\n(three)\n");
    repository.git({"add", "-A"});
    repository.git({"commit", "-q", "-m", "Folder"});
    const auto second = head();
    repository.git({"mv", "żółte/a b.lsp", "c.lsp"});
    repository.git({"rm", "-q", "plan.pongo"});
    repository.git({"commit", "-q", "-m", "Moved"});
    const auto third = head();
    CHECK(ui::filesOfVersion(root, third) == std::vector<ui::ChangedFile>{
        {QStringLiteral("c.lsp"), Kind::Changed, QStringLiteral("żółte/a b.lsp")}, {QStringLiteral("plan.pongo"), Kind::Deleted}
    });
    CHECK(ui::filesOfVersion(root, third, first) == std::vector<ui::ChangedFile>{{QStringLiteral("c.lsp"), Kind::New}, {QStringLiteral("plan.pongo"), Kind::Deleted}});
    // Its folder is not there any more.
    const auto then = ui::versionOfFile(QDir{root}.filePath(QStringLiteral("żółte/a b.lsp")), {.commit = third + QLatin1Char{'^'}, .date = {}, .author = {}, .description = {}, .file = QStringLiteral("żółte/a b.lsp")});
    REQUIRE(then.has_value());
    CHECK(then->startsWith("(one)"));

    repository.git({"checkout", "-q", "side"});
    repository.write(QStringLiteral("side.txt"), "x");
    repository.git({"add", "-A"});
    repository.git({"commit", "-q", "-m", "Side"});
    repository.git({"checkout", "-q", "main"});
    repository.git({"merge", "-q", "--no-ff", "-m", "Merged", "side"});
    CHECK(ui::filesOfVersion(root, head()) == std::vector<ui::ChangedFile>{{QStringLiteral("side.txt"), Kind::New}}); // what it brought
    const auto commits = ui::repositoryVersions(root);
    REQUIRE(commits.has_value());
    CHECK(commits->size() == 5);
    CHECK(commits->front().description == QStringLiteral("Merged"));
    CHECK(ui::filesOfVersion(root, second).has_value());
}

TEST_CASE("Branches are listed, made and switched", "[ui][commit][branches]") {
    const Repository repository;
    auto state = repository.state();
    CHECK(state.branches == QStringList{QStringLiteral("main")});
    CHECK_FALSE(ui::troubleWithBranch(state, QStringLiteral("main")).isEmpty());
    for (const auto* bad : {"", "a b", "-x", "a..b", "HEAD", "a~1"}) {
        CAPTURE(bad);
        CHECK_FALSE(ui::troubleWithBranch(state, QString::fromLatin1(bad)).isEmpty());
    }
    repository.write(QStringLiteral("notes.txt"), "mine");
    REQUIRE(ui::createBranch(state, QStringLiteral("wariant/żółty"), false));
    state = repository.state();
    CHECK(state.branch == QStringLiteral("wariant/żółty"));
    CHECK(state.files.size() == 1); // changes go along
    REQUIRE(ui::commitFiles(state, state.files, QStringLiteral("Mine"), false));
    REQUIRE(ui::switchBranch(repository.state(), QStringLiteral("main"), false));
    CHECK(repository.state().branch == QStringLiteral("main"));

    // What is not committed is never lost.
    repository.write(QStringLiteral("notes.txt"), "other");
    const auto refused = ui::switchBranch(repository.state(), QStringLiteral("wariant/żółty"), false);
    REQUIRE_FALSE(refused);
    CHECK(refused.error().endsWith(QStringLiteral("notes.txt")));
    CHECK(repository.state().branch == QStringLiteral("main"));

    // One that is only on the server.
    repository.git({"remote", "add", "origin", "https://example.com/a.git"});
    repository.git({"update-ref", "refs/remotes/origin/theirs", "main"});
    repository.git({"update-ref", "refs/remotes/origin/main", "main"});
    state = repository.state();
    CHECK(state.serverBranches == QStringList{QStringLiteral("origin/theirs")});
    REQUIRE(ui::switchBranch(state, QStringLiteral("origin/theirs"), false));
    state = repository.state();
    CHECK(state.branch == QStringLiteral("theirs"));
    CHECK(state.serverBranch == QStringLiteral("refs/heads/theirs"));
}

TEST_CASE("Files are rolled back to the last commit", "[ui][commit][rollback]") {
    const Repository repository;
    repository.write(QStringLiteral("notes.txt"), "two");
    repository.write(QStringLiteral("new [1].txt"), "new");
    QFile::remove(repository.plan);
    repository.git({"add", "-A"});
    const auto state = repository.state();
    REQUIRE(state.files.size() == 3);
    REQUIRE(ui::rollBack(state, {state.files.begin(), state.files.end()}, false));
    CHECK(QFile::exists(repository.plan));
    CHECK(QFile::exists(repository.folder.filePath(QStringLiteral("new [1].txt"))));
    CHECK(repository.state().files == std::vector<ui::ChangedFile>{{QStringLiteral("new [1].txt"), Kind::New}});
}

TEST_CASE("Branches and rolling back run programs only with consent", "[ui][commit][branches][rollback]") {
    const Repository repository;
    repository.write(QStringLiteral(".gitattributes"), "*.txt filter=trap\n");
    repository.git({"add", "-A"});
    repository.git({"commit", "-q", "-m", "Attributes"});
    for (const auto* setting : {"filter.trap.clean", "filter.trap.smudge"}) {
        repository.git({"config", QString::fromLatin1(setting), "echo ran >> ran.txt; cat"});
    }
    for (const auto* name : {"post-checkout", "post-index-change", "reference-transaction"}) {
        repository.hook(name);
    }
    repository.write(QStringLiteral("notes.txt"), "two");
    auto state = repository.state();
    CHECK(state.runs.contains(QStringLiteral("post-checkout")));
    CHECK(ui::needsPrograms(state));
    REQUIRE(ui::rollBack(state, state.files, false));
    REQUIRE(ui::createBranch(state, QStringLiteral("other"), false));
    REQUIRE(ui::switchBranch(repository.state(), QStringLiteral("main"), false));
    CHECK_FALSE(repository.ran());
    REQUIRE(ui::switchBranch(repository.state(), QStringLiteral("other"), true));
    CHECK(repository.ran());
}

TEST_CASE("Open files follow the branch", "[ui][commit][branches][scripteditor]") {
    const Repository repository;
    repository.write(QStringLiteral("plan.lsp"), "(a)\n");
    repository.git({"add", "-A"});
    repository.git({"commit", "-q", "-m", "Script"});
    repository.git({"switch", "-q", "-c", "other"});
    repository.write(QStringLiteral("plan.lsp"), "(b)\n");
    repository.save(lines(5), QStringLiteral("plan.pongo"));
    repository.save(lines(2), QStringLiteral("more.pongo"));
    repository.git({"add", "-A"});
    repository.git({"commit", "-q", "-m", "Other"});
    QSettings{}.remove(QStringLiteral("scriptEditor"));
    Shown shown{repository};
    REQUIRE(shown.window.openDrawingFile(repository.folder.filePath(QStringLiteral("more.pongo"))));
    auto* page = shown.window.findChild<ui::ScriptEditorPage*>();
    shown.run("_SCRIPTEDITOR");
    page->openFile(repository.folder.filePath(QStringLiteral("plan.lsp")));
    const int script = page->current();
    auto* branch = shown.panel->findChild<QToolButton*>(QStringLiteral("commitBranch"));
    REQUIRE(waitFor([&] { return branch->text() == QStringLiteral("other"); }));
    const auto choose = [&](const char* name) {
        emit branch->menu()->aboutToShow();
        for (auto* action : branch->menu()->actions()) {
            if (action->text() == QLatin1String{name}) {
                action->trigger();
                return;
            }
        }
        FAIL("no such branch");
    };
    page->findChildren<ui::CodeEdit*>().constLast()->setPlainText(QStringLiteral("(b) (c)\n"));
    page->findChildren<ui::CodeEdit*>().constLast()->document()->setModified(true);
    REQUIRE(waitFor([&] { return shown.row("plan.lsp") != nullptr; }));
    QTimer::singleShot(100, [] {
        auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
        for (auto* button : box->buttons()) {
            if (box->buttonRole(button) == QMessageBox::YesRole) {
                button->click();
                return;
            }
        }
    });
    choose("main"); // the script is saved, and then git refuses
    REQUIRE(waitFor([&] { return shown.result->text().endsWith(QStringLiteral("plan.lsp")); }));
    CHECK(branch->text() == QStringLiteral("other"));

    repository.git({"checkout", "-q", "plan.lsp"});
    shown.panel->refresh();
    REQUIRE(waitFor([&] { return shown.row("plan.lsp") == nullptr; }));
    choose("main");
    REQUIRE(waitFor([&] { return branch->text() == QStringLiteral("main"); }));
    CHECK(shown.result->text() == QStringLiteral("Jesteś na gałęzi: main"));
    CHECK(page->text(script) == QStringLiteral("(a)\n"));
    CHECK(page->isVisible()); // the same tab as before
    auto* canvas = shown.window.findChild<ui::CanvasWidget*>();
    REQUIRE(shown.window.openDrawingFile(repository.plan));
    canvas->selectAll();
    CHECK(canvas->selectedEntityIds().size() == 1);
    CHECK_FALSE(shown.window.isWindowModified());
    QSettings{}.remove(QStringLiteral("scriptEditor"));
}

TEST_CASE("A drawing is rolled back from the panel", "[ui][commit][rollback]") {
    const Repository repository;
    Shown shown{repository};
    shown.eraseAll();
    REQUIRE(waitFor([&] { return shown.row("plan.pongo") != nullptr; }));
    auto* rollBack = shown.panel->findChild<QToolButton*>(QStringLiteral("commitRollBack"));
    shown.files->setCurrentItem(shown.row("plan.pongo"));
    QTimer::singleShot(100, [] { qobject_cast<QDialog*>(QApplication::activeModalWidget())->reject(); });
    rollBack->click();
    CHECK(shown.window.isWindowModified());
    QTimer::singleShot(100, [] { qobject_cast<QDialog*>(QApplication::activeModalWidget())->accept(); }); // the chosen file is ticked
    rollBack->click();
    REQUIRE(waitFor([&] { return shown.row("plan.pongo") == nullptr; }));
    CHECK_FALSE(shown.window.isWindowModified());
    auto* canvas = shown.window.findChild<ui::CanvasWidget*>();
    canvas->selectAll();
    CHECK(canvas->selectedEntityIds().size() == 1);
    CHECK_FALSE(rollBack->isEnabled());
}

TEST_CASE("Changes of a file open in a tab", "[ui][commit][difference]") {
    const Repository repository;
    repository.write(QStringLiteral("plan.lsp"), "(a)\n(b)\n(c)\n(d)\n");
    repository.git({"add", "-A"});
    repository.git({"commit", "-q", "-m", "Script"});
    repository.write(QStringLiteral("plan.lsp"), "(a)\n(x)\n(y)\n(c)\n");
    repository.save(lines(3), QStringLiteral("plan.pongo"));
    QFile::remove(repository.folder.filePath(QStringLiteral("notes.txt")));
    Shown shown{repository};
    REQUIRE(waitFor([&] { return shown.row("plan.lsp") != nullptr; }));
    const auto* tabs = shown.window.findChild<QTabBar*>(QStringLiteral("drawingTabs"));
    const int before = tabs->count();
    const auto open = [&](const char* name) {
        shown.files->setCurrentItem(shown.row(name));
        emit shown.files->itemDoubleClicked(shown.row(name), 0);
    };
    open("plan.lsp");
    auto* page = shown.window.findChild<ui::DifferencePage*>();
    REQUIRE(page != nullptr);
    CHECK(page->isVisible());
    CHECK(shown.panel->isVisible());
    CHECK(tabs->count() == before + 1);
    CHECK(tabs->tabText(tabs->currentIndex()) == QStringLiteral("Zmiany: plan.lsp"));
    const auto* left = page->findChild<QPlainTextEdit*>(QStringLiteral("linesBefore"));
    const auto* right = page->findChild<QPlainTextEdit*>(QStringLiteral("linesNow"));
    REQUIRE(waitFor([&] { return !left->toPlainText().isEmpty(); }));
    CHECK(left->toPlainText() == QStringLiteral("(a)\n(b)\n\n(c)\n(d)"));
    CHECK(right->toPlainText() == QStringLiteral("(a)\n(x)\n(y)\n(c)\n"));
    page->findChild<QToolButton*>(QStringLiteral("differenceNext"))->click();
    CHECK(left->textCursor().blockNumber() == 4);

    // The same tab shows a drawing.
    open("plan.pongo");
    CHECK(tabs->count() == before + 1);
    auto* changes = page->findChild<QTreeWidget*>(QStringLiteral("differenceChanges"));
    REQUIRE(waitFor([&] { return changes->topLevelItemCount() == 1; }));
    const auto* now = page->findChild<QWidget*>(QStringLiteral("drawingNow"));
    const auto* then = page->findChild<QWidget*>(QStringLiteral("drawingBefore"));
    const auto green = ui::ComparedLook::colors(true).there;
    page->findChild<QToolButton*>(QStringLiteral("differenceNext"))->click();
    REQUIRE(changes->selectedItems().size() == 1);
    const auto picture = const_cast<QWidget*>(now)->grab().toImage();
    CHECK(picture.pixelColor(picture.width() / 2, picture.height() / 2) == green);
    const auto old = const_cast<QWidget*>(then)->grab().toImage();
    CHECK(old.pixelColor(old.width() / 2, old.height() / 2) != green);

    open("notes.txt");
    REQUIRE(waitFor([&] { return left->toPlainText() == QStringLiteral("one"); }));
    CHECK(right->toPlainText().isEmpty());
    shown.run("_CLOSE");
    CHECK(tabs->count() == before);
    CHECK(shown.window.findChild<ui::CanvasWidget*>()->isVisible());
}

TEST_CASE("Pushing asks for a server when there is none", "[ui][commit][send]") {
    const Repository repository;
    Shown shown{repository};
    auto* push = shown.panel->findChild<QToolButton*>(QStringLiteral("commitSend"));
    REQUIRE(waitFor([&] { return push->isVisible(); }));
    QTimer::singleShot(100, [] {
        auto* address = qobject_cast<QInputDialog*>(QApplication::activeModalWidget());
        address->setTextValue(QStringLiteral("https://127.0.0.1:1/a.git")); // nobody answers there
        address->accept();
    });
    push->click();
    CHECK(waitFor([&] { return shown.result->text().startsWith(QStringLiteral("Nie udało się połączyć z serwerem")); }));
    CHECK(repository.state().server == QStringLiteral("origin"));
}

TEST_CASE("Commits are signed off where the user wants it", "[ui][commit][signoff]") {
    const Repository repository;
    repository.save(lines(2), QStringLiteral("plan.pongo"));
    CHECK_FALSE(repository.state().signsOff);
    Shown shown{repository};
    REQUIRE(waitFor([&] { return shown.row("plan.pongo") != nullptr; }));
    auto* box = shown.panel->findChild<QCheckBox*>(QStringLiteral("commitSignOff"));
    CHECK_FALSE(box->isChecked());
    box->click();
    CHECK(repository.state().signsOff);
    shown.message->setPlainText(QStringLiteral("Okna"));
    REQUIRE(shown.button->isEnabled());
    shown.button->click();
    REQUIRE(waitFor([&] { return repository.git({"log", "-1", "--format=%s"}) == QStringLiteral("Okna"); }));
    CHECK(repository.git({"log", "-1", "--format=%B"}) == QStringLiteral("Okna\n\nSigned-off-by: Łucja <somebody@example.com>"));

    REQUIRE(waitFor([&] { return shown.row("plan.pongo") == nullptr; }));
    CHECK(box->isChecked()); // for the next one
    Shown again{repository};
    CHECK(waitFor([&] { return again.panel->findChild<QCheckBox*>(QStringLiteral("commitSignOff"))->isChecked(); }));
    REQUIRE(ui::setSignsOff(repository.folder.path(), false));
    CHECK_FALSE(repository.state().signsOff);
}

TEST_CASE("Files that servers refuse are told before the commit", "[ui][commit]") {
    const Repository repository;
    repository.save(lines(2), QStringLiteral("plan.pongo"));
    repository.write(QStringLiteral("skan.tif"), "II");
    REQUIRE(QFile::resize(repository.folder.filePath(QStringLiteral("skan.tif")), 101 * 1024 * 1024));
    const auto state = repository.state();
    REQUIRE(state.files.size() == 2);
    const std::vector<ui::ChangedFile> large{{QStringLiteral("skan.tif"), Kind::New}};
    CHECK(ui::tooLargeForServers(state, state.files, true) == large);

    Shown shown{repository};
    REQUIRE(waitFor([&] { return shown.row("skan.tif") != nullptr; }));
    shown.row("skan.tif")->setCheckState(0, Qt::Checked);
    shown.message->setPlainText(QStringLiteral("Dwa"));
    const auto answer = [](int which) {
        QTimer::singleShot(100, [which] {
            auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
            CHECK(box->objectName() == QStringLiteral("largeFiles"));
            CHECK(box->informativeText() == QStringLiteral("skan.tif"));
            const auto role = which == 0 ? QMessageBox::RejectRole : QMessageBox::AcceptRole;
            for (auto* button : box->buttons()) {
                if (box->buttonRole(button) == role) {
                    button->click();
                    return;
                }
            }
        });
    };
    answer(0);
    shown.button->click();
    CHECK(shown.message->toPlainText() == QStringLiteral("Dwa"));
    CHECK(shown.button->isEnabled());
    answer(1);
    shown.button->click();
    REQUIRE(waitFor([&] { return shown.message->toPlainText().isEmpty(); }));
    CHECK(repository.git({"show", "--format=", "--name-only", "HEAD"}) == QStringLiteral("plan.pongo"));

    repository.write(QStringLiteral(".gitattributes"), "*.tif filter=lfs\n");
    CHECK(ui::tooLargeForServers(state, state.files, true).empty());
    CHECK(ui::tooLargeForServers(state, state.files, false) == large); // then the filter does not run
}
