// Names of commands, choices, and that every text has its translation.

#include "fake_host.hpp"

#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/model/Units.hpp>
#include <pongocad/core/text/Language.hpp>
#include <pongocad/tools/CommandCatalog.hpp>
#include <pongocad/tools/EntityProperties.hpp>
#include <pongocad/tools/Message.hpp>
#include <pongocad/tools/ToolInput.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>

using namespace pongocad;
using namespace pongocad::test;
using core::text::Language;

namespace {

struct InEnglish {
    InEnglish() { core::text::setLanguage(Language::English); }
    ~InEnglish() { core::text::setLanguage(Language::Polish); }
    InEnglish(const InEnglish&) = delete;
    InEnglish& operator=(const InEnglish&) = delete;
};

std::vector<std::string> placeholders(std::string_view text) {
    static const std::regex pattern{R"(\{[^}]*\}|%\d)"};
    const std::string s{text};
    std::vector<std::string> out;
    for (std::sregex_iterator it{s.begin(), s.end(), pattern}, end; it != end; ++it) {
        out.push_back(it->str());
    }
    return out;
}

std::string readFile(const std::filesystem::path& path) {
    std::ifstream file{path, std::ios::binary};
    std::stringstream read;
    read << file.rdbuf();
    return read.str();
}

/// Literals of a source, neighbours joined, with escapes resolved.
std::vector<std::string> literalsOf(const std::string& code) {
    std::vector<std::string> out;
    bool joins = false;
    for (std::size_t i = 0; i < code.size(); ++i) {
        if (code.compare(i, 2, "//") == 0) {
            i = std::min(code.find('\n', i), code.size());
        } else if (code[i] == '\'' && i + 2 < code.size() && (code[i + 2] == '\'' || code[i + 1] == '\\')) {
            i = std::min(code.find('\'', i + 2), code.size());
            joins = false;
        } else if (code[i] == '"') {
            std::string text;
            for (++i; i < code.size() && code[i] != '"'; ++i) {
                if (code[i] == '\\' && i + 1 < code.size()) {
                    ++i;
                    text += code[i] == 'n' ? '\n' : code[i];
                } else {
                    text += code[i];
                }
            }
            joins ? void(out.back() += text) : out.push_back(std::move(text));
            joins = true;
        } else if (std::string_view{" \t\r\n"}.find(code[i]) == std::string_view::npos) {
            joins = false;
        }
    }
    return out;
}

bool isSentence(const std::string& text) {
    static const std::regex word{"[a-z]{3}"};
    return text.contains(' ') && std::regex_search(text, word);
}

bool hasPolishLetter(const std::string& text) {
    return std::ranges::any_of(
               std::to_array<std::string_view>({"ą", "ć", "ę", "ł", "ń", "ó", "ś", "ź", "ż", "Ą", "Ć", "Ę", "Ł",
                                                "Ń", "Ó", "Ś", "Ź", "Ż"}),
               [&](std::string_view letter) { return text.contains(letter); }
           );
}

} // namespace

TEST_CASE("Typed names of commands are in the language of the program", "[language]") {
    const auto commands = standardCommands();
    const auto* trim = findCommand(commands, "PRZETNIJ");
    REQUIRE(trim != nullptr);
    CHECK(findCommand(commands, "TRIM") == trim);
    CHECK(findCommand(commands, "UTNIJ") == trim);
    CHECK(findCommand(commands, "_TRIM") == trim);
    CHECK(findTypedCommand(commands, "PRZETNIJ") == trim);
    CHECK(findTypedCommand(commands, "UTNIJ") == trim);
    CHECK(findTypedCommand(commands, "UT") == trim);
    CHECK(findTypedCommand(commands, "TR") == nullptr);
    CHECK(findTypedCommand(commands, "_TR") == trim);
    CHECK(findTypedCommand(commands, "_UT") == nullptr);
    CHECK(findTypedCommand(commands, "E")->name == "ELLIPSE");
    CHECK(findTypedCommand(commands, "_E")->name == "ERASE");
    CHECK(findTypedCommand(commands, "_TRIM") == trim);
    CHECK(findTypedCommand(commands, "TRIM") == nullptr);
    CHECK(findTypedCommand(commands, "XREF") == nullptr);
    CHECK(findTypedCommand(commands, "_XREF") != nullptr);
    CHECK(findTypedCommand(commands, "") == nullptr);
    CHECK(findCommand(commands, "_TR") == trim);
    CHECK(findCommand(commands, "_PRZETNIJ") == nullptr);
    CHECK(findCommand(commands, "_") == nullptr);
    CHECK(shownName(*trim) == "PRZETNIJ");
    CHECK(shownTitle(*trim) == "PRZETNIJ (UT)");
    const InEnglish english;
    CHECK(shownName(*trim) == "TRIM");
    CHECK(shownTitle(*trim) == "TRIM (TR)");
    CHECK(shownTitle(*findCommand(commands, "RZUTNIA")) == "MVIEW (MV)");
    CHECK(shownTitle(*findCommand(commands, "NOWY"), "Ctrl+N") == "NEW (Ctrl+N)");
    CHECK(findCommand(commands, "UTNIJ") == trim); // to tell that it is taken
    CHECK(findTypedCommand(commands, "UTNIJ") == nullptr);
    CHECK(findTypedCommand(commands, "UT") == nullptr);
    CHECK(findTypedCommand(commands, "E")->name == "ERASE");
    for (const char* name : {"TRIM", "_TRIM", "TR"}) {
        CHECK(findTypedCommand(commands, name) == trim);
    }
    CHECK(findTypedCommand(commands, "MV") != nullptr);
    CHECK(findTypedCommand(commands, "XREF") != nullptr);
}

TEST_CASE("No name means two commands in one language", "[language]") {
    for (const bool inEnglish : {false, true}) {
        std::set<std::string_view> seen;
        for (const auto& info : standardCommands()) {
            std::set<std::string_view> own{inEnglish ? info.name : info.polishName, inEnglish ? info.shortName : info.polishShort};
            for (const auto name : info.extraAliases) {
                if (name.starts_with('_') == inEnglish) {
                    own.insert(name.substr(inEnglish ? 1 : 0));
                }
            }
            for (const auto name : own) {
                INFO(name);
                CHECK((name.empty() || seen.insert(name).second));
            }
        }
    }
}

TEST_CASE("Choices are matched by their place", "[language]") {
    const Message close{"LINE Specify the next point or [Close (C)/Undo (U)]:"};
    CHECK(close.polish() == "LINIA Określ następny punkt lub [Zamknij (Z)/Cofaj (C)]:");
    const PromptChoices choices{close};
    CHECK(choices.keyword("Z") == "C");
    CHECK(choices.keyword("ZAMKNIJ") == "C");
    CHECK(choices.keyword("C") == "U");
    CHECK(choices.keyword("_C") == "C");
    CHECK(choices.keyword("_UNDO") == "U");
    CHECK(choices.keyword("_Z").empty());
    CHECK(choices.keyword("U").empty());
    const PromptChoices kinds{Message{"ELLIPSE Specify the axis endpoint of the elliptical arc or [Center (C)]:"}};
    for (const char* typed : {"S", "ŚRODEK", "SRODEK", "_CENTER"}) {
        CHECK(kinds.keyword(typed) == "C");
    }
    const InEnglish english;
    CHECK(choices.keyword("C") == "C");
    CHECK(choices.keyword("CLOSE") == "C");
    CHECK(choices.keyword("_C") == "C");
    CHECK(choices.keyword("U") == "U");
    CHECK(choices.keyword("Z").empty());
    // The author of a script wrote these.
    CHECK(PromptChoices{Message::verbatim("Rodzaj [Dom (D)/Garaż (G)]:")}.keyword("G") == "G");
}

TEST_CASE("Lines are closed with C in English", "[language]") {
    const InEnglish english;
    FakeHost host;
    const auto tool = makeTool(ToolKind::Line);
    tool->start(host);
    for (const char* point : {"0,0", "10,0", "10,10", "20,20"}) {
        REQUIRE(applyTypedInput(*tool, host, point, {}));
    }
    CHECK(host.prompts.back() == "LINE Specify the next point or [Close (C)/Undo (U)]:");
    REQUIRE(applyTypedInput(*tool, host, "U", {}));
    CHECK(host.doc.entityCount() == 2);
    CHECK_FALSE(applyTypedInput(*tool, host, "Z", {}));
    REQUIRE(applyTypedInput(*tool, host, "C", {}));
    CHECK(host.doc.entityCount() == 3);
    CHECK(tool->isFinished());
}

TEST_CASE("Choices still work after a remark without them", "[language]") {
    for (const bool inEnglish : {false, true}) {
        core::text::setLanguage(inEnglish ? core::text::Language::English : core::text::Language::Polish);
        FakeHost host;
        const auto tool = makeTool(ToolKind::Fillet);
        tool->start(host);
        tool->onPoint(host, {50, 50}); // nothing there
        CHECK_FALSE(host.prompts.back().contains('['));
        CHECK(applyTypedInput(*tool, host, inEnglish ? "R" : "P", {}));
        CHECK_FALSE(applyTypedInput(*tool, host, "BZDURA", {}));
    }
    core::text::setLanguage(core::text::Language::Polish);
}

TEST_CASE("Names from the drawing are not translated", "[language]") {
    const InEnglish english;
    const std::string layer = "region"; // also a word of the program
    CHECK(msg("{} Layer “{}” selected.", "LAYMRG", std::string{"polilinia"}).shown() == "LAYMRG Layer “polilinia” selected.");
    CHECK(msg("{} Enter the block name <{}>:", "INSERT", layer).shown() == "INSERT Enter the block name <region>:");
}

TEST_CASE("Translations have the same values and choices", "[language]") {
    std::set<std::string_view> seen;
    for (const auto table : {core::text::windowTranslations(), core::text::messageTranslations(), core::text::helpTranslations()}) {
        for (const auto& [english, polish] : table) {
            INFO(english);
            CHECK(seen.insert(english).second);
            auto before = placeholders(polish);
            auto after = placeholders(english);
            std::ranges::sort(before);
            std::ranges::sort(after);
            CHECK(before == after);
            CHECK(polish.starts_with(' ') == english.starts_with(' '));
            CHECK(polish.ends_with(' ') == english.ends_with(' '));
            CHECK(polish.ends_with("...") == english.ends_with("..."));
        }
    }
    for (const auto& [english, polish] : core::text::consoleTranslations()) {
        INFO(english);
        CHECK(seen.insert(english).second);
        CHECK(placeholders(polish) == placeholders(english));
        CHECK(polish.ends_with(':') == english.ends_with(':'));
        // Fragments such as "/Ukryty (U)" have no brackets of their own.
        const auto choices = [](std::string_view text) {
            return PromptChoices::parse(text.contains('[') ? std::string{text} : "[" + std::string{text} + "]");
        };
        if (!polish.contains('[') && (!polish.contains(" (") || polish.ends_with(':') || polish.ends_with('.'))) {
            continue;
        }
        const auto before = choices(polish);
        const auto after = choices(english);
        CHECK(before.size() == after.size());
        std::set<std::string> keys;
        for (const auto& choice : after) {
            CHECK(keys.insert(choice.key).second);
        }
    }
}

TEST_CASE("Everything the tools say is translated", "[language]") {
    int sentences = 0;
    for (const auto& file : std::filesystem::directory_iterator{PONGOCAD_TOOLS_SOURCE}) {
        const auto name = file.path().filename().string();
        // The catalog has the English names.
        if (!name.ends_with(".cpp") || name == "CommandCatalog.cpp" || name == "Message.cpp") {
            continue;
        }
        for (const auto& text : literalsOf(readFile(file.path()))) {
            if (isSentence(text)) {
                INFO(name << ": " << text);
                CHECK((!polishText(text).empty() || text.starts_with("CommandCatalog")));
                ++sentences;
            }
        }
    }
    CHECK(sentences > 400);
}

TEST_CASE("Everything the window says in the console is translated", "[language]") {
    static const std::string kCall = "tl(\"";
    int found = 0;
    for (const auto& file : std::filesystem::directory_iterator{PONGOCAD_UI_SOURCE}) {
        const auto code = readFile(file.path());
        for (auto at = code.find(kCall); at != std::string::npos; at = code.find(kCall, at + 1)) {
            const auto text = literalsOf(code.substr(at, 1000)).front();
            INFO(file.path().filename().string() << ": " << text);
            CHECK(!polishText(text).empty());
            ++found;
        }
    }
    CHECK(found > 1400);
}

TEST_CASE("Texts of windows are translated and asked for", "[language]") {
    static const std::regex kRaw{R"re(QStringLiteral\(\s*("(?:[^"\\\n]|\\.)*"(?:\s*"(?:[^"\\\n]|\\.)*")*)\s*\))re"};
    std::vector<std::filesystem::path> files;
    for (const char* folder : {PONGOCAD_UI_SOURCE, PONGOCAD_UI_HEADERS}) {
        for (const auto& file : std::filesystem::directory_iterator{folder}) {
            files.push_back(file.path());
        }
    }
    for (const auto& file : files) {
        const auto name = file.filename().string();
        const auto code = readFile(file);
        for (std::sregex_iterator it{code.begin(), code.end(), kRaw}, end; it != end; ++it) {
            const auto text = literalsOf((*it)[1].str()).front();
            const auto polish = core::text::polish(text);
            INFO(name << " shows it without tl(): " << text);
            CHECK((!polish || *polish == text));
        }
    }
}

TEST_CASE("Errors of files, packages and scripts are translated", "[language]") {
    // Asked for by said(), shown() or, in Python, say(); joined with the text before the quote.
    static const std::regex kAsked{R"re(\b(?:_?say|said|shown)\(\s*("(?:[^"\\\n]|\\.)*"))re"};
    const std::filesystem::path source{PONGOCAD_SOURCE};
    int asked = 0;
    for (const char* folder : {"automation/src", "automation/python/pongocad", "io/native/src", "io/package/src", "io/dxf/src"}) {
        for (const auto& file : std::filesystem::directory_iterator{source / folder}) {
            if (!file.is_regular_file()) {
                continue;
            }
            const auto name = file.path().filename().string();
            const auto code = readFile(file.path());
            for (std::sregex_iterator it{code.begin(), code.end(), kAsked}, end; it != end; ++it) {
                const auto at = static_cast<std::size_t>(it->position(1));
                const auto text = literalsOf(code.substr(at, 1000)).front();
                INFO(name << ": " << text);
                CHECK(core::text::polish(text).has_value());
                ++asked;
            }
            if (name.ends_with(".py")) {
                static const std::regex kRaw{R"re((?:Error|print)\(f?"[^"]*")re"};
                CHECK_FALSE(std::regex_search(code, kRaw));
            }
        }
    }
    CHECK(asked > 200);
}

TEST_CASE("Errors with names in them are in the language of the program", "[language]") {
    CHECK(core::text::shown("Block “%1” already exists", "Okno") == "Blok „Okno” już istnieje");
    const InEnglish english;
    CHECK(core::text::shown("Block “%1” already exists", "Okno") == "Block “Okno” already exists");
    CHECK(core::text::shown("Okno 5") == "Okno 5");
    CHECK(Message::ofProgram("Ciągła").shown() == "Continuous"); // kept in a drawing made in Polish
}

TEST_CASE("Names kept by the core are translated", "[language]") {
    const auto check = [](std::string_view name) {
        INFO(name);
        CHECK((core::text::polish(name) || core::text::english(name)));
    };
    for (const auto& pattern : core::geometry::hatchPatterns()) {
        check(pattern.description);
    }
    const core::model::Document document;
    for (const auto& linetype : document.linetypes()) {
        check(linetype.description);
    }
    for (const auto& unit : core::model::insertUnits()) {
        check(unit.name);
    }
    for (const auto shape : gradientShapeNames()) {
        check(shape);
    }
}

TEST_CASE("The code knows commands by their English names", "[language]") {
    std::set<std::string> polish;
    for (const auto& info : standardCommands()) {
        if (info.polishName != info.name) {
            polish.emplace(info.polishName);
        }
    }
    for (const auto& file : std::filesystem::recursive_directory_iterator{PONGOCAD_SOURCE}) {
        const auto name = file.path().filename().string();
        if (file.path().extension() != ".cpp" || name == "CommandCatalog.cpp" || name == "TableFormula.cpp"
            || name == "PolishWindows.cpp") { // "LUW" is also the name of a toolbar
            continue;
        }
        for (const auto& text : literalsOf(readFile(file.path()))) {
            INFO(name << ": " << text);
            CHECK_FALSE(polish.contains(text));
        }
    }
}

TEST_CASE("Texts in the code are in English", "[language]") {
    static const std::set<std::string_view> kKept{
        "Układ", "stóp²",     // next to the English ones
        "Ą", "Ć", "Ę", "Ł", "Ń", "Ó", "Ś", "Ź", "Ż", // typed with or without the marks
        "ą", "ć", "ę", "ł", "ń", "ó", "ś", "ź", "ż",
        "ŚREDNIA",            // a formula of a table
        "Podkład",            // a layer name that is the same in every language
        "AaBb Żółć Ø20 ±0,1", // the sample of a font
    };
    for (const auto& file : std::filesystem::recursive_directory_iterator{PONGOCAD_SOURCE}) {
        const auto extension = file.path().extension();
        const auto name = file.path().filename().string();
        // The dictionary, and the letters whose widths are known.
        if ((extension != ".cpp" && extension != ".hpp") || name.starts_with("Polish") || name == "FontWidths.hpp" || name == "CommandCatalog.cpp") {
            continue;
        }
        for (const auto& text : literalsOf(readFile(file.path()))) {
            if (hasPolishLetter(text) && !text.contains("“Podkład”")) {
                INFO(name << ": " << text);
                CHECK(kKept.contains(text));
            }
        }
    }
}
