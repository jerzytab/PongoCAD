#pragma once

// A repository of git in a folder of its own, for tests.

#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/DocumentFile.hpp>
#include <pongocad/ui/GitChanges.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QProcess>
#include <QStandardPaths>
#include <QStringList>
#include <QTemporaryDir>

namespace pongocad::test {

namespace geo = core::geometry;
namespace model = core::model;

inline model::Document lines(int count) {
    model::Document document;
    for (int i = 0; i < count; ++i) {
        document.addEntity(geo::LineSegment{{0, i * 10.0}, {100, i * 10.0}});
    }
    return document;
}

template <typename Done> bool waitFor(Done done) {
    constexpr int kLongest = 20'000;
    QElapsedTimer timer;
    timer.start();
    while (!done() && timer.elapsed() < kLongest) {
        QApplication::processEvents(QEventLoop::AllEvents, 20);
    }
    return done();
}

/// With a commit of plan.pongo (one line) and notes.txt.
struct Repository {
    QTemporaryDir settings{};
    QTemporaryDir folder{};
    QString plan{folder.filePath(QStringLiteral("plan.pongo"))};

    explicit Repository(bool author = true) {
        if (!ui::hasGit()) {
            SKIP("git is not installed");
        }
        // The settings of this computer are not a part of the tests.
        QFile empty{settings.filePath(QStringLiteral("config"))};
        REQUIRE(empty.open(QIODevice::WriteOnly));
        qputenv("GIT_CONFIG_GLOBAL", empty.fileName().toUtf8());
        qputenv("GIT_CONFIG_NOSYSTEM", "1");
        git({"init", "-q", "-b", "main"});
        if (author) {
            git({"config", "user.name", "Łucja"});
            git({"config", "user.email", "somebody@example.com"});
        }
        save(lines(1), QStringLiteral("plan.pongo"));
        write(QStringLiteral("notes.txt"), "one");
        git({"add", "-A"});
        git({"-c", "user.name=A", "-c", "user.email=a@example.com", "commit", "-q", "-m", "First"});
    }
    ~Repository() {
        qunsetenv("GIT_CONFIG_GLOBAL");
        qunsetenv("GIT_CONFIG_NOSYSTEM");
    }
    QString git(const QStringList& arguments) const {
        QProcess process;
        process.setWorkingDirectory(folder.path());
        process.start(QStandardPaths::findExecutable(QStringLiteral("git")), arguments);
        REQUIRE(process.waitForFinished());
        INFO(process.readAllStandardError().toStdString());
        REQUIRE(process.exitCode() == 0);
        return QString::fromUtf8(process.readAllStandardOutput()).trimmed();
    }
    void write(const QString& name, const QByteArray& contents) const {
        QFile file{folder.filePath(name)};
        REQUIRE(file.open(QIODevice::WriteOnly));
        file.write(contents);
    }
    void save(const model::Document& document, const QString& name) const {
        REQUIRE(io::native::saveFile(document, ui::toPath(folder.filePath(name))));
    }
    void hook(const char* name) const {
        const auto path = QStringLiteral(".git/hooks/") + QLatin1String{name};
        QDir{folder.path()}.mkpath(QStringLiteral(".git/hooks"));
        write(path, "#!/bin/sh\necho ran >> ran.txt\n");
        QFile::setPermissions(folder.filePath(path), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
    }
    bool ran() const { return QFile::exists(folder.filePath(QStringLiteral("ran.txt"))); }
    ui::RepositoryState state(const QStringList& unsaved = {}) const {
        const auto read = ui::readRepository(plan, unsaved, false);
        INFO((read ? QString{} : read.error()).toStdString());
        REQUIRE(read);
        return *read;
    }
};

} // namespace pongocad::test
