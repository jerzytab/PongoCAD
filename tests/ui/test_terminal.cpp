// The terminal under the scripts: codes of programs, keys, and a real shell.

#include "../../src/ui/src/TerminalProcess.hpp"
#include "../../src/ui/src/TerminalView.hpp"

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QClipboard>
#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QKeyEvent>
#include <QTemporaryDir>

#include <memory>
#include <random>

using pongocad::ui::TerminalProcess;
using pongocad::ui::TerminalScreen;
using pongocad::ui::TerminalView;

namespace {

QString shown(const TerminalScreen& screen) {
    QStringList lines;
    for (int i = 0; i < screen.lineCount(); ++i) {
        lines << screen.text(i);
    }
    return lines.join(QLatin1Char{'|'});
}
QString after(const QByteArray& bytes, int columns = 10, int rows = 3) {
    TerminalScreen screen{columns, rows};
    screen.feed(bytes);
    return shown(screen);
}

QByteArray keyOf(TerminalView& view, int key, Qt::KeyboardModifiers modifiers = Qt::NoModifier, const QString& text = {}) {
    QByteArray out;
    const auto link = QObject::connect(&view, &TerminalView::typed, &view, [&](const QByteArray& bytes) { out += bytes; });
    QKeyEvent event{QEvent::KeyPress, key, modifiers, text};
    QApplication::sendEvent(&view, &event);
    QObject::disconnect(link);
    return out;
}

} // namespace

TEST_CASE("Text stands on the screen of a terminal as in xterm", "[ui][terminal]") {
    CHECK(after("ab\r\ncd") == QStringLiteral("ab|cd|"));
    CHECK(after("ab\rc") == QStringLiteral("cb||"));
    CHECK(after("0123456789") == QStringLiteral("0123456789||")); // the line below only with the next letter
    CHECK(after("0123456789a") == QStringLiteral("0123456789|a|"));
    CHECK(after("a\r\nb\r\nc\r\nd") == QStringLiteral("a|b|c|d")); // a went up
    CHECK(after("a\tb") == QStringLiteral("a       b||"));
    CHECK(after("abc\b\bX") == QStringLiteral("aXc||"));
    CHECK(after("\xC5\xBC\xC3\xB3\xC5\x82w") == QStringLiteral("żółw||"));
    CHECK(after("\xE4\xB8\xADx") == QStringLiteral("中x||"));
    TerminalScreen screen{10, 3};
    screen.feed("\xC5"); // a letter cut in two
    screen.feed("\xBC\x1b[");
    screen.feed("3");
    screen.feed("1mx");
    CHECK(shown(screen) == QStringLiteral("żx||"));
    CHECK(screen.line(0)[1].look.ink == 1);
}

TEST_CASE("Codes move, erase and colour", "[ui][terminal]") {
    CHECK(after("\x1b[2;3Hx") == QStringLiteral("|  x|"));
    CHECK(after("abcdef\x1b[3D\x1b[K") == QStringLiteral("abc||"));
    CHECK(after("abcdef\x1b[3D\x1b[1K") == QStringLiteral("    ef||"));
    CHECK(after("abcdef\x1b[3G\x1b[2P") == QStringLiteral("abef||"));
    CHECK(after("abcdef\x1b[3G\x1b[2@") == QStringLiteral("ab  cdef||"));
    CHECK(after("abcdef\x1b[3G\x1b[2X") == QStringLiteral("ab  ef||"));
    CHECK(after("a\r\nb\r\nc\x1b[2J") == QStringLiteral("||"));
    CHECK(after("a\r\nb\r\nc\x1b[2;1H\x1b[L") == QStringLiteral("a||b"));
    CHECK(after("a\r\nb\r\nc\x1b[2;1H\x1b[M") == QStringLiteral("a|c|"));
    CHECK(after("a\r\nb\r\nc\x1b[1;1H\x1bM") == QStringLiteral("|a|b"));
    CHECK(after("a\r\nb\r\nc\x1b[1;2r\x1b[2;1H\nd") == QStringLiteral("a|b|d|c")); // only the upper part goes up
    CHECK(after("a\x1b]0;title\x07"
                "b\x1b]52;c;aGVq\x1b\\c") == QStringLiteral("abc||")); // neither a title nor the clipboard
    CHECK(after("usual\x1b[?1049hwhole\x1b[?1049l!") == QStringLiteral("usual!||"));

    TerminalScreen screen{10, 3};
    screen.feed("\x1b[1;38;5;200;48;2;1;2;3ma\x1b[0mb\x1b[6n");
    CHECK(screen.line(0)[0].look == TerminalScreen::Look{.ink = 200, .back = TerminalScreen::kRgb | 0x010203, .bold = true});
    CHECK(screen.line(0)[1].look == TerminalScreen::Look{});
    CHECK(screen.takeAnswer() == "\x1b[1;3R");
    CHECK(screen.takeAnswer().isEmpty());
}

TEST_CASE("The screen of a terminal changes its size", "[ui][terminal]") {
    TerminalScreen screen{10, 4};
    screen.feed("a\r\nb\r\nc");
    screen.resize(10, 2);
    CHECK(shown(screen) == QStringLiteral("a|b|c"));
    CHECK(screen.cursorLine() == 2);
    screen.resize(5, 4);
    screen.feed("d");
    CHECK(screen.text(screen.cursorLine()) == QStringLiteral("cd"));
}

TEST_CASE("Nothing that a program writes breaks the terminal", "[ui][terminal]") {
    std::mt19937 random{7}; // NOLINT(cert-msc51-cpp): the same each time
    const QByteArray parts{"\x1b[]?;:0123456789ABCDEFGHJKLMPSTXabcdfhlmnrsu@\r\n\t\b\xC5\xBC\xE4\xB8\xAD\x07\\78"};
    TerminalScreen screen{7, 5};
    for (int round = 0; round < 3000; ++round) {
        QByteArray some;
        for (int i = 0; i < 40; ++i) {
            some += random() % 4 == 0 ? QByteArray{"\x1b["} : QByteArray{1, parts[static_cast<qsizetype>(random() % static_cast<unsigned>(parts.size()))]};
        }
        screen.feed(some);
        if (round % 50 == 0) {
            screen.resize(1 + static_cast<int>(random() % 20), 1 + static_cast<int>(random() % 9));
        }
        REQUIRE(screen.cursorLine() < screen.lineCount());
        REQUIRE(static_cast<int>(screen.line(screen.cursorLine()).size()) == screen.columns());
        (void)screen.takeAnswer();
    }
    CHECK(screen.lineCount() <= 5000 + 9 + 1);
}

TEST_CASE("Keys go to the program in the terminal", "[ui][terminal]") {
    TerminalView view;
    CHECK(keyOf(view, Qt::Key_Up) == "\x1b[A");
    view.feed("\x1b[?1h");
    CHECK(keyOf(view, Qt::Key_Up) == "\x1bOA");
    CHECK(keyOf(view, Qt::Key_Left, Qt::ControlModifier) == "\x1b[1;5D");
    CHECK(keyOf(view, Qt::Key_Return, Qt::NoModifier, QStringLiteral("\r")) == "\r");
    CHECK(keyOf(view, Qt::Key_Tab, Qt::NoModifier, QStringLiteral("\t")) == "\t");
    CHECK(keyOf(view, Qt::Key_C, Qt::ControlModifier, QStringLiteral("\x03")) == "\x03");
    CHECK(keyOf(view, Qt::Key_A, Qt::ControlModifier | Qt::AltModifier, QStringLiteral("ą")) == "ą"); // AltGr
    CHECK(keyOf(view, Qt::Key_B, Qt::AltModifier, QStringLiteral("b")) == "\x1b"
                                                                          "b");
    CHECK(keyOf(view, Qt::Key_Shift, Qt::ShiftModifier).isEmpty());

    QApplication::clipboard()->setText(QStringLiteral("a\nb\x1b[201~"));
    CHECK(keyOf(view, Qt::Key_V, Qt::ControlModifier) == "a\rb[201~");
    view.feed("\x1b[?2004h");
    CHECK(keyOf(view, Qt::Key_V, Qt::ControlModifier) == "\x1b[200~a\rb[201~\x1b[201~");
}

TEST_CASE("A shell runs in the terminal", "[ui][terminal]") {
    QTemporaryDir folder;
    TerminalView view;
    view.resize(800, 400);
    bool ended = false;
    TerminalProcess process;
    QObject::connect(&process, &TerminalProcess::came, &view, &TerminalView::feed);
    QObject::connect(&process, &TerminalProcess::ended, &view, [&] { ended = true; });
    QObject::connect(&view, &TerminalView::typed, &process, &TerminalProcess::write);
    REQUIRE(process.start(folder.path(), view.screen().columns(), view.screen().rows()));
    const auto wait = [&](auto done) {
        const QDeadlineTimer limit{30000};
        while (!done() && !limit.hasExpired()) {
            QApplication::processEvents(QEventLoop::WaitForMoreEvents, 50);
        }
        return done();
    };
    process.write("echo $((20+3))-zolw\r"); // the same in PowerShell and sh
    CHECK(wait([&] { return view.text().contains(QStringLiteral("23-zolw")) || view.text().contains(QStringLiteral("23\n-zolw")); }));
    INFO(view.text().toStdString());
    process.resize(60, 20);
    process.write("exit\r");
    CHECK(wait([&] { return ended; }));
}

TEST_CASE("A terminal closes with a program still in it", "[ui][terminal]") {
    QTemporaryDir folder;
    auto process = std::make_unique<TerminalProcess>();
    bool came = false;
    QObject::connect(process.get(), &TerminalProcess::came, process.get(), [&] { came = true; });
    REQUIRE(process->start(folder.path(), 80, 24));
    const QDeadlineTimer limit{30000};
    while (!came && !limit.hasExpired()) {
        QApplication::processEvents(QEventLoop::WaitForMoreEvents, 50);
    }
    process->write("sleep 60\r");
    QElapsedTimer timer;
    timer.start();
    process.reset();
    CHECK(timer.elapsed() < 10000);
}
