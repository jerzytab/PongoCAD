// Programs in AutoLISP on their own thread, with the test in place of the window.

#include <pongocad/automation/LispRun.hpp>
#include <pongocad/automation/ScriptLibrary.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QEventLoop>
#include <QTimer>

#include <functional>
#include <map>
#include <optional>

namespace automation = pongocad::automation;
namespace lisp = pongocad::lisp;

namespace {

struct Bench {
    std::map<std::string, lisp::Variable> variables{{"OSMODE", 33}};
    QString printed;
    QString value;
    std::optional<lisp::Failure> failure;
    QEventLoop loop;
    bool timedOut{false};
    automation::LispRun run{
        automation::LispRun::Desk{
            .variable = [this](const std::string& name) { return variables.contains(name) ? variables.at(name) : lisp::Variable{}; },
            .setVariable = [this](const std::string& name, const lisp::Variable& to) {
                variables[name] = to;
                return true;
            },
            .lastObject = [] { return std::optional{lisp::ObjectName{7}}; },
            .alert = [this](const QString& text) { printed += QStringLiteral("!") + text; },
        },
        {}
    };

    Bench() {
        QObject::connect(&run, &automation::LispRun::printed, [this](const QString& text) { printed += text; });
        QObject::connect(&run, &automation::LispRun::ended, [this](const QString& text, const lisp::Failure* why) {
            value = text;
            failure = why != nullptr ? std::optional{*why} : std::nullopt;
            loop.quit();
        });
    }
    void eval(const char* code) {
        run.evaluate(QString::fromUtf8(code));
        wait();
    }
    void wait() {
        timedOut = false;
        QTimer limit;
        limit.setSingleShot(true);
        QObject::connect(&limit, &QTimer::timeout, [this] {
            timedOut = true;
            loop.quit();
        });
        limit.start(20000);
        loop.exec();
        REQUIRE_FALSE(timedOut);
    }
};

} // namespace

TEST_CASE("A program gets answers and gives commands across the threads", "[lisp]") {
    Bench bench;
    QStringList prompts;
    std::size_t given = 0;
    QObject::connect(&bench.run, &automation::LispRun::asked, [&](const lisp::Question& question) {
        prompts << QString::fromStdString(question.prompt);
        bench.run.answer(lisp::Point{3.0, 4.0, 0.0});
    });
    QObject::connect(&bench.run, &automation::LispRun::commandGiven, [&](const std::vector<lisp::CommandInput>& inputs) {
        given += inputs.size();
        bench.run.commandDone();
    });
    bench.eval("(setq p (getpoint \"\\nGdzie: \")) (command \"LINE\" '(0 0) p \"\") (setvar \"OSMODE\" 0) (distance '(0 0 0) p)");
    CHECK_FALSE(bench.failure);
    CHECK(bench.value.startsWith(QStringLiteral("5.0")));
    CHECK(prompts.size() == 1);
    CHECK(given == 4);
    CHECK(bench.variables.at("OSMODE") == lisp::Variable{0});
    bench.eval("p"); // kept for the next one
    CHECK(bench.value.startsWith(QStringLiteral("(3.0 4.0")));
}

TEST_CASE("A refused command is an error that says why", "[lisp]") {
    Bench bench;
    QObject::connect(&bench.run, &automation::LispRun::commandGiven, [&](const auto&) { bench.run.refuse(QStringLiteral("nie ma polecenia")); });
    bench.eval("(command \"X\")");
    REQUIRE(bench.failure);
    CHECK(automation::lispFailureText(*bench.failure).contains(QStringLiteral("nie ma polecenia")));
    bench.eval("(vla-get-layers x)");
    REQUIRE(bench.failure);
    CHECK(automation::lispFailureText(*bench.failure).contains(QStringLiteral("Visual LISP")));
}

TEST_CASE("Deep recursion ends with an error, not with the program", "[lisp]") {
    Bench bench;
    bench.eval("(defun gleboko (n) (if (= n 0) 0 (+ 1 (gleboko (1- n))))) (gleboko 3000)");
    CHECK(bench.value == QStringLiteral("3000"));
    bench.eval("(defun bez-konca (n) (+ 1 (apply 'bez-konca (list (cond ((car (mapcar '(lambda (x) (1+ x)) (list n)))))))))"
               " (bez-konca 0)");
    REQUIRE(bench.failure);
    bench.eval("(+ 1 1)");
    CHECK(bench.value == QStringLiteral("2"));
}

TEST_CASE("A program at work or waiting can be stopped, and left alone when the window closes", "[lisp]") {
    Bench bench;
    QTimer::singleShot(50, [&] { bench.run.stop(); });
    bench.eval("(while T (setq a 1))");
    REQUIRE(bench.failure);
    CHECK(bench.failure->kind == lisp::Failure::Kind::Stopped);
    QObject::connect(&bench.run, &automation::LispRun::asked, [&] { bench.run.stop(); });
    bench.eval("(getpoint)");
    REQUIRE(bench.failure);
    for (const char* code : {"(while T (setq a 1))", "(while T (getvar \"OSMODE\"))"}) {
        Bench other;
        other.run.evaluate(QString::fromUtf8(code));
    }
}

TEST_CASE("Commands of a file are found without running it", "[lisp]") {
    const auto file = automation::inspectLisp({QStringLiteral("a.lsp"), "(defun c:Otw-1 () (princ)) (defun pomoc () nil)"});
    CHECK(file.error.isEmpty());
    REQUIRE(file.commands.size() == 1);
    CHECK(file.commands.front().name.compare(QStringLiteral("OTW-1"), Qt::CaseInsensitive) == 0);
    CHECK_FALSE(automation::inspectLisp({QStringLiteral("a.lsp"), "(defun c:x ("}).error.isEmpty());
}
