#include <microcad/core/text/Language.hpp>
#include <microcad/tools/CommandCatalog.hpp>
#include <microcad/tools/CommandHelp.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <ranges>
#include <regex>
#include <set>
#include <string>
#include <vector>

using namespace microcad;

namespace {

std::ptrdiff_t steps(std::string_view text) { return std::ranges::count(text, '|'); }

void checkNames(std::string_view text) {
    static const std::regex kName{R"(\{(-?[A-Z]+)\})"};
    const std::string s{text};
    for (std::sregex_iterator it{s.begin(), s.end(), kName}, end; it != end; ++it) {
        INFO(it->str(1));
        CHECK(tools::findHelp(it->str(1)) != nullptr);
    }
}

} // namespace

TEST_CASE("The help describes commands of the catalog, each once", "[help]") {
    std::set<std::string_view> seen;
    std::vector<std::string_view> groups;
    for (const auto& help : tools::commandHelp()) {
        INFO(help.command);
        const auto* info = tools::findCommand(tools::standardCommands(), help.command);
        REQUIRE(info != nullptr);
        CHECK(info->name == help.command);
        CHECK(seen.insert(help.command).second);
        CHECK_FALSE(help.about.empty());
        CHECK_FALSE(help.steps.empty());
        if (groups.empty() || groups.back() != help.group) {
            CHECK_FALSE(std::ranges::contains(groups, help.group)); // a group stands together
            groups.push_back(help.group);
        }
    }
}

TEST_CASE("The help is whole in both languages", "[help][language]") {
    const auto check = [](std::string_view english) {
        INFO(english);
        const auto polish = core::text::polish(english);
        REQUIRE(polish);
        CHECK(steps(*polish) == steps(english));
        checkNames(english);
        checkNames(*polish);
    };
    for (const auto& help : tools::commandHelp()) {
        check(help.group);
        check(help.about);
        check(help.steps);
        if (!help.example.empty()) {
            check(help.example);
            CHECK(help.example.contains(" = "));
            CHECK(core::text::polish(help.example)->contains(" = "));
        }
    }
    for (const auto& topic : tools::helpTopics()) {
        check(topic.title);
        check(topic.about);
        check(topic.items);
        for (const auto text : {topic.items, *core::text::polish(topic.items)}) {
            for (const auto item : std::views::split(text, '|')) {
                CHECK(std::string_view{item.begin(), item.end()}.contains(" - "));
            }
        }
    }
}
