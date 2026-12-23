#include <catch2/catch_test_macros.hpp>

#include <microcad/tools/CommandCatalog.hpp>

#include <set>
#include <string_view>

using microcad::tools::findCommand;
using microcad::tools::standardCommands;
using microcad::tools::suggestCommands;

TEST_CASE("Command catalog resolves every kind of name to the canonical command", "[tools][commands]") {
    const auto commands = standardCommands();

    REQUIRE(findCommand(commands, "L") != nullptr);
    CHECK(findCommand(commands, "L")->name == "LINIA");
    CHECK(findCommand(commands, "LINE")->name == "LINIA");
    CHECK(findCommand(commands, "LINIA")->name == "LINIA");
    CHECK(findCommand(commands, "POLYLINE")->name == "PLINIA");
    CHECK(findCommand(commands, "USUŃ")->name == "WYMAŻ");
    CHECK(findCommand(commands, "ZE")->name == "ZOOM");
    CHECK(findCommand(commands, "_U")->name == "COFNIJ");
    CHECK(findCommand(commands, "SELECTALL")->name == "WYBIERZWSZYSTKO");

    CHECK(findCommand(commands, "") == nullptr);
    CHECK(findCommand(commands, "NIEMA") == nullptr);
    CHECK(findCommand(commands, "l") == nullptr); // callers upper-case input
}

TEST_CASE("Command catalog has no full name shared by two commands", "[tools][commands]") {
    std::set<std::string_view> seen;
    for (const auto& info : standardCommands()) {
        std::set<std::string_view> own{info.name, info.englishName};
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
    CHECK(suggestCommands(commands, "E", 7).front()->name == "ELIPSA");
    CHECK(suggestCommands(commands, "USUŃ", 7).front()->name == "WYMAŻ");
    CHECK(suggestCommands(commands, "_SAVE", 7).front()->name == "ZAPISZ");
    CHECK(suggestCommands(commands, "_E", 7).front()->name == "WYMAŻ");
    CHECK(suggestCommands(commands, "_M", 7).front()->name == "PRZESUŃ");
    CHECK(suggestCommands(commands, "TRIM", 7).empty());
    CHECK(suggestCommands(commands, "_TRI", 7).front()->name == "PRZETNIJ");
    CHECK(suggestCommands(commands, "_PRZET", 7).empty());
}

TEST_CASE("Command suggestions prefer prefixes and respect the limit", "[tools][commands]") {
    const auto commands = standardCommands();

    const auto lin = suggestCommands(commands, "LIN", 7);
    REQUIRE_FALSE(lin.empty());
    CHECK(lin.front()->name == "LINIA");
    // PLINIA only contains "LIN", so it comes after the prefix matches.
    bool sawPlinia = false;
    for (const auto* info : lin) {
        if (info->name == "PLINIA") {
            sawPlinia = true;
        }
    }
    CHECK(sawPlinia);

    CHECK(suggestCommands(commands, "", 7).empty());
    CHECK(suggestCommands(commands, "W", 3).size() == 3);

    // Hidden commands are never suggested.
    for (const auto* info : suggestCommands(commands, "COF", 7)) {
        CHECK(info->name != "COFNIJ");
    }
}

TEST_CASE("File commands answer to Polish and AutoCAD names", "[tools][commands]") {
    const auto commands = standardCommands();
    const auto canonical = [&](std::string_view typed) {
        const auto* info = findCommand(commands, typed);
        return info != nullptr ? info->name : std::string_view{};
    };

    CHECK(canonical("NOWY") == "NOWY");
    CHECK(canonical("NEW") == "NOWY");
    CHECK(canonical("OTWÓRZ") == "OTWÓRZ");
    CHECK(canonical("OPEN") == "OTWÓRZ");
    CHECK(canonical("ZAPISZ") == "ZAPISZ");
    CHECK(canonical("QSAVE") == "ZAPISZ");
    CHECK(canonical("SAVE") == "ZAPISZ");
    CHECK(canonical("ZAPISZJAKO") == "ZAPISZJAKO");
    CHECK(canonical("SAVEAS") == "ZAPISZJAKO");
}
