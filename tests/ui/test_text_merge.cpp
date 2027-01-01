// Texts that two people changed.

#include "../../src/ui/src/TextMerge.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <random>

using pongocad::ui::KeepLines;
using pongocad::ui::linesOf;
using pongocad::ui::mergedLines;
using pongocad::ui::TextPiece;
using pongocad::ui::writtenLike;

namespace {

QStringList words(const char* text) { return QString::fromUtf8(text).split(QLatin1Char{' '}, Qt::SkipEmptyParts); }

std::vector<TextPiece> merged(const char* base, const char* mine, const char* theirs) { return mergedLines(words(base), words(mine), words(theirs)); }

qsizetype clashes(const std::vector<TextPiece>& pieces) { return std::ranges::count_if(pieces, &TextPiece::clash); }

} // namespace

TEST_CASE("Lines changed in different places are merged", "[ui][merge]") {
    CHECK(merged("a b c d e", "a x c d e", "a b c d y") == std::vector<TextPiece>{{false, words("a x c d y"), {}, {}}});
    CHECK(merged("a b c d e", "a b c d e", "a c d e z") == std::vector<TextPiece>{{false, words("a c d e z"), {}, {}}});
    CHECK(merged("a b c", "a x c", "a x c") == std::vector<TextPiece>{{false, words("a x c"), {}, {}}});
    CHECK(merged("", "a", "") == std::vector<TextPiece>{{false, words("a"), {}, {}}});
    CHECK(merged("", "", "").empty());
}

TEST_CASE("Lines changed in two ways wait for an answer", "[ui][merge]") {
    const auto pieces = merged("a b c d", "a x c d", "a y z c d");
    REQUIRE(pieces == std::vector<TextPiece>{{false, words("a"), {}, {}}, {true, words("x"), words("b"), words("y z")}, {false, words("c d"), {}, {}}});
    CHECK(linesOf(pieces) == words("a x c d"));
    CHECK(linesOf(pieces, std::vector{KeepLines::Theirs}) == words("a y z c d"));
    CHECK(linesOf(pieces, std::vector{KeepLines::Both}) == words("a x y z c d"));

    CHECK(clashes(merged("a b c d", "a x c d", "a b y d")) == 1); // next to each other
    CHECK(clashes(merged("a b", "a x b", "a y b")) == 1);         // both put something in one place
    CHECK(clashes(merged("a b c", "a c", "a y c")) == 1);         // removed and changed
    CHECK(clashes(merged("", "a", "b")) == 1);                    // two new files
}

TEST_CASE("Whatever is changed, nothing is lost in merging texts", "[ui][merge]") {
    std::mt19937 random{11}; // NOLINT(cert-msc51-cpp): the same each time
    const auto below = [&random](qsizetype most) { return static_cast<qsizetype>(random() % static_cast<unsigned>(most)); };
    const auto changed = [&](QStringList lines) {
        for (auto times = below(5); times > 0; --times) {
            const auto at = below(lines.size() + 1);
            if (random() % 2 == 0 && at < lines.size()) {
                lines.removeAt(at);
            } else {
                lines.insert(at, QString::number(random() % 6));
            }
        }
        return lines;
    };
    for (int round = 0; round < 2000; ++round) {
        QStringList base;
        for (auto count = below(15); count > 0; --count) {
            base << QString::number(random() % 6);
        }
        const auto mine = changed(base);
        const auto theirs = changed(base);
        CHECK(linesOf(mergedLines(base, mine, base)) == mine);
        CHECK(linesOf(mergedLines(base, base, theirs)) == theirs);
        CHECK(linesOf(mergedLines(base, mine, mine)) == mine);
        const auto pieces = mergedLines(base, mine, theirs);
        const auto back = mergedLines(base, theirs, mine);
        REQUIRE(pieces.size() == back.size());
        for (std::size_t i = 0; i < pieces.size(); ++i) { // the same from the other side
            CHECK(pieces[i].clash == back[i].clash);
            CHECK(pieces[i].mine == (pieces[i].clash ? back[i].theirs : back[i].mine));
        }
    }
}

TEST_CASE("A merged text is written as the file was", "[ui][merge]") {
    CHECK(writtenLike(words("a b"), "x\r\ny\r\n") == "a\r\nb\r\n");
    CHECK(writtenLike(words("a b"), "x\ny") == "a\nb");
    CHECK(writtenLike(words("ż"), "\xEF\xBB\xBFx\n") == "\xEF\xBB\xBF\xC5\xBC\n");
    CHECK(writtenLike({}, "x\n").isEmpty());
}
