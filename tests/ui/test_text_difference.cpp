// Lines that differ between two texts.

#include "../../src/ui/src/TextDifference.hpp"

#include <catch2/catch_test_macros.hpp>

#include <random>

using pongocad::ui::differentLines;
using pongocad::ui::LineChange;
using pongocad::ui::linesOf;

namespace {

std::vector<LineChange> between(const char* before, const char* now) {
    return differentLines(QString::fromUtf8(before).split(QLatin1Char{' '}), QString::fromUtf8(now).split(QLatin1Char{' '}));
}

/// The new text made of the old one and the changes.
QStringList applied(const QStringList& before, const QStringList& now, const std::vector<LineChange>& changes) {
    QStringList out;
    int at = 0;
    for (const auto& change : changes) {
        out += before.mid(at, change.before - at);
        REQUIRE(out.size() == change.now);
        out += now.mid(change.now, change.added);
        at = change.before + change.removed;
    }
    return out + before.mid(at);
}

} // namespace

TEST_CASE("Different lines are found", "[ui][difference]") {
    CHECK(between("a b c", "a b c").empty());
    CHECK(between("a b c", "a x c") == std::vector<LineChange>{{1, 1, 1, 1}});
    CHECK(between("a b c", "a c") == std::vector<LineChange>{{1, 1, 1, 0}});
    CHECK(between("a c", "a b c") == std::vector<LineChange>{{1, 0, 1, 1}});
    CHECK(between("a b c d e", "b c x d") == std::vector<LineChange>{{0, 1, 0, 0}, {3, 0, 2, 1}, {4, 1, 4, 0}});
    CHECK(differentLines({}, {QStringLiteral("a")}) == std::vector<LineChange>{{0, 0, 0, 1}});
    CHECK(linesOf(QStringLiteral("a\r\nb\r\n")) == linesOf(QStringLiteral("a\nb")));
    CHECK(linesOf({}).isEmpty());
}

TEST_CASE("Changes of lines lead from one text to the other", "[ui][difference]") {
    std::mt19937 random{3}; // NOLINT(cert-msc51-cpp): the same each time
    for (int round = 0; round < 500; ++round) {
        QStringList before;
        QStringList now;
        for (auto* text : {&before, &now}) {
            for (auto i = random() % 30; i > 0; --i) {
                *text << QString::number(random() % 5);
            }
        }
        REQUIRE(applied(before, now, differentLines(before, now)) == now);
    }
    QStringList large;
    QStringList other;
    for (int i = 0; i < 6000; ++i) { // nothing in common: too much to go through, but still right
        large << QStringLiteral("a%1").arg(i);
        other << QStringLiteral("b%1").arg(i);
    }
    CHECK(differentLines(large, other) == std::vector<LineChange>{{0, 6000, 0, 6000}});
}
