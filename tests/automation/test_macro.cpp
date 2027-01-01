// Macros: from lines to a program in AutoLISP and back.

#include <pongocad/automation/LispRun.hpp>
#include <pongocad/automation/Macro.hpp>
#include <pongocad/automation/ScriptLibrary.hpp>

#include <catch2/catch_test_macros.hpp>

using pongocad::automation::Macro;
using pongocad::automation::macroIn;
using pongocad::automation::macroProgram;

TEST_CASE("A macro comes back from its program as it was typed", "[macro]") {
    const Macro macro{QStringLiteral("RAMKA_1"), QStringLiteral("Ramka i opis"), {
        QStringLiteral("LINIA ? 10,20 @5<45 \"\""),
        QStringLiteral("-WARSTWA S \"Osie główne\" \"\""),
        QStringLiteral("WARSTWA S \"C:\\plik \\ x\" \"?\" pause \"\""),
    }};
    const auto program = macroProgram(macro);
    REQUIRE(program);
    INFO(program->toStdString());
    CHECK(program->contains("(command \"_.LINE\" pause \"10,20\" \"@5<45\" \"\")"));
    CHECK(program->contains("\"_.-LAYER\""));
    const auto back = macroIn(*program);
    REQUIRE(back);
    CHECK(*back == macro);
    CHECK(macroIn(QByteArray{*program}.replace("\n", "\r\n")) == macro);

    const auto file = pongocad::automation::inspectLisp({QStringLiteral("a.lsp"), *program});
    CHECK(file.error.isEmpty());
    REQUIRE(file.commands.size() == 1);
    CHECK(file.commands.front().name == QStringLiteral("RAMKA_1"));
    CHECK(file.commands.front().title == QStringLiteral("Ramka i opis"));

    const auto untitled = macroProgram({QStringLiteral("A1B"), {}, {QStringLiteral("linia")}});
    REQUIRE(untitled);
    CHECK(pongocad::automation::inspectLisp({QStringLiteral("a.lsp"), *untitled}).commands.front().title.isEmpty());
    CHECK(macroIn(*untitled)->lines == QStringList{QStringLiteral("LINIA")});
}

TEST_CASE("What is no macro is left alone, and mistakes are named", "[macro]") {
    const auto program = *macroProgram({QStringLiteral("ABC"), {}, {QStringLiteral("LINIA ?")}});
    CHECK_FALSE(macroIn("(defun c:ABC () (princ))"));
    CHECK_FALSE(macroIn(program + "(setq a 1)\n")); // it would be lost
    CHECK_FALSE(macroIn(QByteArray{program}.replace("pause \"", "(getpoint) \"").replace(" pause)", " p)")));

    const auto why = [](QStringList lines) {
        const auto out = macroProgram({QStringLiteral("ABC"), {}, std::move(lines)});
        return out ? QString{} : out.error();
    };
    CHECK(why({QStringLiteral("LINIA"), {}, QStringLiteral("NIEMATAKIEGO 1")}) == QStringLiteral("Wiersz 3: nie ma polecenia „NIEMATAKIEGO”."));
    CHECK(why({QStringLiteral("TEKST \"a")}).startsWith(QStringLiteral("Wiersz 1: ")));
    CHECK_FALSE(why({QStringLiteral("? LINIA")}).isEmpty());
    CHECK_FALSE(why({QStringLiteral("  ")}).isEmpty());
}
