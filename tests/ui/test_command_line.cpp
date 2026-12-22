#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/CommandLineDock.hpp>
#include <microcad/ui/CommandPrompt.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QFocusEvent>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>

using microcad::tools::ToolKind;
using microcad::ui::CanvasWidget;
using microcad::ui::CommandLineDock;
using microcad::ui::CommandPrompt;

namespace {

struct Window {
    microcad::ui::MainWindow window;
    CanvasWidget* canvas{window.findChild<CanvasWidget*>()};
    CommandLineDock* dock{window.findChild<CommandLineDock*>()};

    Window() {
        QMetaObject::invokeMethod(&window, "onCommandSubmitted", Q_ARG(QString, QStringLiteral("NOWY")));
    }

    void type(QWidget* to, const QString& letters) {
        for (const QChar c : letters) {
            const bool enter = c == QLatin1Char{'\n'};
            const int key = enter ? static_cast<int>(Qt::Key_Return) : c.toUpper().unicode();
            QKeyEvent event{QEvent::KeyPress, key, Qt::NoModifier, enter ? QStringLiteral("\r") : QString{c}};
            QApplication::sendEvent(to, &event);
        }
    }
    void choose(const QString& shown) {
        const auto& parts = dock->prompt().parts;
        for (std::size_t i = 0; i < parts.size(); ++i) {
            if (parts[i].option && parts[i].text == shown) {
                emit dock->findChild<QLabel*>(QStringLiteral("commandPrompt"))->linkActivated(QString::number(i));
                return;
            }
        }
        FAIL("no such choice");
    }
};

} // namespace

TEST_CASE("Prompts are taken apart", "[ui][commandline]") {
    const auto prompt = CommandPrompt::parse(
        QStringLiteral("LINIA Określ punkt lub [Zamknij (Z)/pIon/Koniec (I)/Typ (T): Polilinia, Enter = gotowe] <P>:")
    );
    CHECK(prompt.command == QStringLiteral("LINIA"));
    CHECK(prompt.text() == QStringLiteral("Określ punkt lub [Zamknij/pIon/konIec/Typ: Polilinia, Enter = gotowe] <P>:"));
    const auto options = prompt.options();
    REQUIRE(options.size() == 5);
    CHECK(options[0].key == QStringLiteral("Z"));
    CHECK(options[1].key == QStringLiteral("I"));
    CHECK(options[2].key == QStringLiteral("I"));
    CHECK(options[3].key == QStringLiteral("T"));
    CHECK(options[4].key.isEmpty());
    // Remarks and shapes of an answer are not choices.
    CHECK(CommandPrompt::parse(QStringLiteral("Punkt [Enter/Esc aby zakończyć]:")).options().empty());
    CHECK(CommandPrompt::parse(QStringLiteral("Narożnik [szerokość,wysokość]:")).options().empty());
}

TEST_CASE("The command line asks, remembers and takes clicks", "[ui][commandline]") {
    Window w;
    REQUIRE((w.canvas != nullptr && w.dock != nullptr));
    w.type(w.canvas, QStringLiteral("linia\n"));
    CHECK(w.canvas->activeDrawTool() == ToolKind::Line);
    CHECK(w.dock->prompt().command == QStringLiteral("LINIA"));
    CHECK(w.dock->prompt().text() == QStringLiteral("Określ pierwszy punkt:"));
    w.type(w.canvas, QStringLiteral("0,0\n50,0\n"));
    CHECK(w.dock->history().contains(QStringLiteral("Określ pierwszy punkt: 0,0\n")));
    CHECK(w.dock->input()->text().isEmpty());
    CHECK(w.dock->prompt().text() == QStringLiteral("Określ następny punkt lub [Cofaj]:"));

    w.choose(QStringLiteral("Cofaj"));
    CHECK(w.dock->history().endsWith(QStringLiteral("Określ następny punkt lub [Cofaj]: C")));
    CHECK(w.canvas->activeDrawTool() == ToolKind::Line);
    // By its name, at the cursor.
    w.type(w.canvas, QStringLiteral("cof\n"));
    CHECK(w.dock->prompt().text() == QStringLiteral("Określ pierwszy punkt:"));

    w.canvas->cancelActiveTool();
    CHECK(w.dock->prompt().parts.empty());
}

TEST_CASE("The keyboard comes back to the drawing", "[ui][commandline]") {
    Window w;
    CHECK(w.window.focusWidget() == w.canvas);
    w.dock->input()->setFocus();
    w.dock->input()->setText(QStringLiteral("LINIA"));
    w.type(w.dock->input(), QStringLiteral("\n"));
    CHECK(w.canvas->activeDrawTool() == ToolKind::Line);
    CHECK(w.window.focusWidget() == w.canvas);
    CHECK(w.dock->history().contains(QStringLiteral("Polecenie: LINIA")));
}

TEST_CASE("Letters typed over the drawing show in the console", "[ui][commandline]") {
    Window w;
    w.type(w.canvas, QStringLiteral("li"));
    CHECK(w.dock->input()->text() == QStringLiteral("LI"));
    // Clicked in the middle: typed on there.
    QFocusEvent focus{QEvent::FocusIn, Qt::MouseFocusReason};
    QApplication::sendEvent(w.dock->input(), &focus);
    CHECK(w.dock->input()->text() == QStringLiteral("LI"));
    w.dock->input()->clear();
    w.type(w.canvas, QStringLiteral("linia\n12"));
    CHECK(w.canvas->activeDrawTool() == ToolKind::Line);
    CHECK(w.dock->input()->text() == QStringLiteral("12"));
}
