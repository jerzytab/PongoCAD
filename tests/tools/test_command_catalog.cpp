#include <catch2/catch_test_macros.hpp>

#include <pongocad/tools/CommandCatalog.hpp>

#include <set>
#include <string_view>

using pongocad::tools::findCommand;
using pongocad::tools::standardCommands;
using pongocad::tools::suggestCommands;

TEST_CASE("Command catalog resolves every kind of name to the canonical command", "[tools][commands]") {
    const auto commands = standardCommands();

    REQUIRE(findCommand(commands, "L") != nullptr);
    CHECK(findCommand(commands, "L")->name == "LINE");
    CHECK(findCommand(commands, "LINE")->name == "LINE");
    CHECK(findCommand(commands, "LINIA")->name == "LINE");
    CHECK(findCommand(commands, "POLYLINE")->name == "PLINE");
    CHECK(findCommand(commands, "USUŃ")->name == "ERASE");
    CHECK(findCommand(commands, "ZE")->name == "ZOOMEXTENTS");
    CHECK(findCommand(commands, "_U")->name == "UNDO");
    CHECK(findCommand(commands, "SELECTALL")->name == "SELECTALL");

    CHECK(findCommand(commands, "") == nullptr);
    CHECK(findCommand(commands, "NIEMA") == nullptr);
    CHECK(findCommand(commands, "l") == nullptr); // callers upper-case input
}

TEST_CASE("Command catalog has no full name shared by two commands", "[tools][commands]") {
    std::set<std::string_view> seen;
    for (const auto& info : standardCommands()) {
        std::set<std::string_view> own{info.name, info.polishName};
        for (const auto alias : info.extraAliases) {
            if (!alias.empty()) {
                own.insert(alias.substr(alias.starts_with('_') ? 1 : 0));
            }
        }
        for (const auto alias : own) {
            INFO("alias " << alias << " of " << info.name);
            CHECK(seen.insert(alias).second);
        }
    }
}

TEST_CASE("A command typed whole is suggested first", "[tools][commands]") {
    const auto commands = standardCommands();
    CHECK(suggestCommands(commands, "E", 7).front()->name == "ELLIPSE");
    CHECK(suggestCommands(commands, "USUŃ", 7).front()->name == "ERASE");
    CHECK(suggestCommands(commands, "_SAVE", 7).front()->name == "QSAVE");
    CHECK(suggestCommands(commands, "_E", 7).front()->name == "ERASE");
    CHECK(suggestCommands(commands, "_M", 7).front()->name == "MOVE");
    CHECK(suggestCommands(commands, "TRIM", 7).empty());
    CHECK(suggestCommands(commands, "_TRI", 7).front()->name == "TRIM");
    CHECK(suggestCommands(commands, "_PRZET", 7).empty());
}

TEST_CASE("Command suggestions prefer prefixes and respect the limit", "[tools][commands]") {
    const auto commands = standardCommands();

    const auto lin = suggestCommands(commands, "LIN", 7);
    REQUIRE_FALSE(lin.empty());
    CHECK(lin.front()->name == "LINE");
    // PLINIA (PLINE) only contains "LIN", so it comes after the prefix matches.
    bool sawPline = false;
    for (const auto* info : lin) {
        if (info->name == "PLINE") {
            sawPline = true;
        }
    }
    CHECK(sawPline);

    CHECK(suggestCommands(commands, "", 7).empty());
    CHECK(suggestCommands(commands, "W", 3).size() == 3);

    // Hidden commands are never suggested.
    for (const auto* info : suggestCommands(commands, "COF", 7)) {
        CHECK(info->name != "UNDO");
    }
}

TEST_CASE("File commands answer to Polish and AutoCAD names", "[tools][commands]") {
    const auto commands = standardCommands();
    const auto canonical = [&](std::string_view typed) {
        const auto* info = findCommand(commands, typed);
        return info != nullptr ? info->name : std::string_view{};
    };

    CHECK(canonical("NOWY") == "NEW");
    CHECK(canonical("NEW") == "NEW");
    CHECK(canonical("OTWÓRZ") == "OPEN");
    CHECK(canonical("OPEN") == "OPEN");
    CHECK(canonical("ZAPISZ") == "QSAVE");
    CHECK(canonical("QSAVE") == "QSAVE");
    CHECK(canonical("SAVE") == "QSAVE");
    CHECK(canonical("ZAPISZJAKO") == "SAVEAS");
    CHECK(canonical("SAVEAS") == "SAVEAS");
}
