#include <catch2/catch_test_macros.hpp>

#include <microcad/core/geometry/Ellipse.hpp>
#include <microcad/core/geometry/Text.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <cmath>

using namespace microcad::core::geometry;

namespace {

Angle deg(double d) { return Angle::fromDegrees(d); }

/// x²/25 + y²/9 = 1
const Ellipse kEllipse{Vec2{0.0, 0.0}, Vec2{5.0, 0.0}, 0.6, Angle{}, Angle{}};

} // namespace

TEST_CASE("Ellipse points, extents and area", "[core][geometry]") {
    CHECK(kEllipse.isFull());
    CHECK(areClose(kEllipse.pointAt(deg(90.0)), Vec2{0.0, 3.0}));
    CHECK(isClose(kEllipse.area(), kPi * 15.0));
    CHECK(areClose(kEllipse.boundingBox().max, Vec2{5.0, 3.0}));

    // Turned by 45 degrees: half extent sqrt((25 + 9) / 2).
    const Ellipse turned{Vec2{1.0, 1.0}, Vec2{5.0, 0.0}.rotated(deg(45.0)), 0.6, Angle{}, Angle{}};
    CHECK(isClose(turned.boundingBox().max.x, 1.0 + std::sqrt(17.0)));

    const Ellipse arc{Vec2{}, Vec2{5.0, 0.0}, 0.6, deg(0.0), deg(90.0)};
    CHECK_FALSE(arc.isFull());
    CHECK(areClose(arc.boundingBox().min, Vec2{0.0, 0.0}));
    CHECK(arc.containsParam(deg(45.0)));
    CHECK_FALSE(arc.containsParam(deg(135.0)));
}

TEST_CASE("Ellipse with a ratio above one swaps its axes and keeps the curve", "[core][geometry]") {
    const Ellipse tall{Vec2{2.0, 1.0}, Vec2{3.0, 0.0}, 2.0, deg(10.0), deg(200.0)};
    const auto n = tall.normalized();
    CHECK(isClose(n.ratio, 0.5));
    CHECK(isClose(n.majorRadius(), 6.0));
    CHECK(areClose(n.startPoint(), tall.startPoint()));
    CHECK(areClose(n.endPoint(), tall.endPoint()));
    CHECK(isClose(n.sweepRadians(), tall.sweepRadians()));
}

TEST_CASE("Closest point on an ellipse", "[core][geometry]") {
    CHECK(areClose(kEllipse.closestPoint(Vec2{0.0, 10.0}), Vec2{0.0, 3.0}));
    CHECK(areClose(kEllipse.closestPoint(Vec2{9.0, 0.0}), Vec2{5.0, 0.0}));
    const Vec2 on = kEllipse.pointAt(deg(33.0));
    CHECK(isClose(kEllipse.distanceToPoint(on), 0.0));
    const Ellipse arc{Vec2{}, Vec2{5.0, 0.0}, 0.6, deg(0.0), deg(90.0)};
    CHECK(areClose(arc.closestPoint(Vec2{-9.0, 0.5}), Vec2{0.0, 3.0}));
}

TEST_CASE("Ellipse intersections", "[core][geometry]") {
    const auto line = intersectSegmentEllipse(LineSegment{{-10.0, 0.0}, {10.0, 0.0}}, kEllipse);
    REQUIRE(line.size() == 2);
    CHECK(areClose(line[0], Vec2{-5.0, 0.0}));
    CHECK(intersectSegmentEllipse(LineSegment{{-1.0, 0.0}, {1.0, 0.0}}, kEllipse).empty());
    CHECK(intersectSegmentEllipse(LineSegment{{-9.0, 3.0}, {9.0, 3.0}}, kEllipse).size() == 1); // tangent
    CHECK(intersectLineEllipse({-1.0, 0.0}, {1.0, 0.0}, kEllipse).size() == 2);

    const auto circle = intersectCircleEllipse(Circle{{0.0, 0.0}, 4.0}, kEllipse);
    REQUIRE(circle.size() == 4);
    for (const auto& p : circle) {
        CHECK(isClose(p.length(), 4.0));
        CHECK(isClose(p.x * p.x / 25.0 + p.y * p.y / 9.0, 1.0));
    }
    CHECK(intersectArcEllipse(Arc{{0.0, 0.0}, 4.0, deg(0.0), deg(90.0)}, kEllipse).size() == 1);

    const Ellipse upright{Vec2{}, Vec2{0.0, 5.0}, 0.6, Angle{}, Angle{}};
    CHECK(intersectEllipseEllipse(kEllipse, upright).size() == 4);
}

TEST_CASE("Perpendicular and tangent points of an ellipse", "[core][geometry]") {
    CHECK(kEllipse.perpendicularPointsFrom(Vec2{0.0, 0.0}).size() == 4);
    const Vec2 from{10.0, 0.0};
    const auto tangents = kEllipse.tangentPointsFrom(from);
    REQUIRE(tangents.size() == 2);
    // Polar line of (10, 0): x = 25 / 10.
    CHECK(isClose(tangents[0].x, 2.5));
    CHECK(isClose(tangents[1].x, 2.5));
}

TEST_CASE("Text frame follows height, alignment and lines", "[core][geometry]") {
    // "HH" in Arial: 2 x 722 / 716 of the height.
    const double width = 10.0 * 2.0 * 722.0 / 716.0;
    Text text{Vec2{100.0, 50.0}, 10.0, Angle{}, "HH"};
    CHECK(isClose(text.boundingBox().width(), width));
    CHECK(isClose(text.boundingBox().max.y, 60.0));
    CHECK(text.boundingBox().min.y < 50.0);

    text.alignH = TextAlignH::Right;
    text.alignV = TextAlignV::Top;
    CHECK(isClose(text.boundingBox().max.x, 100.0));
    CHECK(isClose(text.boundingBox().max.y, 50.0));

    text.alignV = TextAlignV::Middle;
    text.content = "HH\nH";
    REQUIRE(text.lines().size() == 2);
    CHECK(isClose(text.lineOrigin(0).y - text.lineOrigin(1).y, 10.0 * 5.0 / 3.0));
    // Middle: as far from the first capital's top as from the last baseline.
    CHECK(isClose(text.lineOrigin(0).y + 10.0 - 50.0, 50.0 - text.lineOrigin(1).y));

    text.alignV = TextAlignV::Bottom;
    CHECK(isClose(text.boundingBox().min.y, 50.0));
}

TEST_CASE("Polish letters count as one character", "[core][geometry]") {
    CHECK(isClose(textAdvance("ąęóń"), textAdvance("aeon")));
    CHECK(isClose(textAdvance("Łódź"), (556.0 + 556.0 + 556.0 + 500.0) / 716.0));
}

TEST_CASE("Text is picked anywhere inside its frame", "[core][geometry]") {
    const Text text{Vec2{0.0, 0.0}, 10.0, Angle::fromDegrees(90.0), "HHHH"};
    CHECK(isClose(text.distanceToPoint(Vec2{-5.0, 20.0}), 0.0));
    CHECK(isClose(text.distanceToPoint(Vec2{-15.0, 20.0}), 5.0));
}

TEST_CASE("wrapText breaks between words only", "[core][geometry]") {
    const double width = textAdvance("aaa bbb") * 2.0;
    CHECK(wrapText("aaa bbb ccc", 2.0, width) == "aaa bbb\nccc");
    CHECK(wrapText("aaaaaaaaaaaaaaaa b", 2.0, width) == "aaaaaaaaaaaaaaaa\nb");
    CHECK(wrapText("a\n\nb", 2.0, width) == "a\n\nb");
    CHECK(wrapText("aaa bbb ccc", 2.0, 0.0) == "aaa bbb ccc");
}

namespace {

TextFormat bigger(double factor) {
    TextFormat format;
    format.heightFactor = factor;
    return format;
}

} // namespace

TEST_CASE("Parts of a text have formats of their own", "[core][geometry][text]") {
    Text text{{0.0, 0.0}, 2.0, Angle{}, "aa bbb cc"};
    text.alignV = TextAlignV::Top;
    TextFormat bold;
    bold.bold = true;
    text.setRuns({{7, 9, bigger(2.0)}, {3, 5, bold}, {5, 6, bold}, {0, 1, TextFormat{}}, {8, 40, bigger(2.0)}});
    REQUIRE(text.runs.size() == 2); // equal neighbours joined, plain dropped
    CHECK(text.runs[0] == TextRun{3, 6, bold});
    CHECK(text.runs[1] == TextRun{7, 9, bigger(2.0)});

    const auto lines = text.layout();
    REQUIRE(lines.size() == 1);
    REQUIRE(lines[0].pieces.size() == 4);
    CHECK(lines[0].pieces[1].text == "bbb");
    CHECK(isClose(lines[0].pieces[1].width, textAdvance("bbb", "Arial", true) * 2.0));
    CHECK(lines[0].pieces[1].width > textAdvance("bbb") * 2.0);
    CHECK(isClose(lines[0].pieces[2].origin.x, lines[0].pieces[1].origin.x + lines[0].pieces[1].width));
    CHECK(isClose(lines[0].height, 4.0));
    CHECK(isClose(lines[0].origin.y, -4.0)); // the highest letters touch the top
    CHECK(isClose(text.boundingBox().width(), lines[0].width));

    TextFormat raised;
    raised.script = TextScript::Super;
    text.setRuns({{0, 1, raised}});
    CHECK(text.layout()[0].pieces[0].height < 2.0);
    CHECK(text.layout()[0].pieces[0].origin.y > text.layout()[0].origin.y);
    CHECK(isClose(text.layout()[0].height, 2.0));
}

TEST_CASE("A text is wrapped to its column", "[core][geometry][text]") {
    Text text{{0.0, 0.0}, 2.0, Angle{}, "aaa bbb  cc\nd"};
    text.columnWidth = textAdvance("aaa bbb") * 2.0;
    using Lines = std::vector<std::string_view>;
    CHECK(text.lines() == Lines{"aaa bbb", "cc", "d"});
    text.setRuns({{0, 3, bigger(1.5)}});
    CHECK(text.lines() == Lines{"aaa", "bbb  cc", "d"});
    text.columnWidth = 0.1; // words are never broken
    CHECK(text.lines() == Lines{"aaa", "bbb", "cc", "d"});
    text.spacingFactor = 2.0;
    text.setRuns({});
    CHECK(isClose(text.lineOrigin(0).y - text.lineOrigin(1).y, 2.0 * 2.0 * 5.0 / 3.0));
}

TEST_CASE("Formats stay with their letters when the words change", "[core][geometry][text]") {
    TextFormat bold;
    bold.bold = true;
    Text text{{0.0, 0.0}, 2.0, Angle{}, "Rzut piętra"};
    text.setRuns({{5, 12, bold}});
    text.setContent("Pierwszy rzut piętra");
    REQUIRE(text.runs.size() == 1);
    CHECK(text.content.substr(text.runs[0].from, text.runs[0].to - text.runs[0].from) == "piętra");
    text.setContent("Pierwszy rzut piętrą"); // two letters that begin with the same byte
    CHECK(text.runs[0].to == text.content.size());
    text.setContent("x");
    CHECK(text.runs.empty());
}

TEST_CASE("Paragraphs stand at sides of the column", "[core][geometry][text]") {
    Text text{{0.0, 0.0}, 2.0, Angle{}, "aa bb cc\nd\ne"};
    text.columnWidth = 1.2 * textAdvance("aa bb") * 2.0;
    text.setParagraphs({{TextSide::Justify, {}, 0.0}, {TextSide::Right, {}, 0.0}, {}, {TextSide::Left, {}, 0.0}});
    REQUIRE(text.paragraphs.size() == 2); // plain and needless ones dropped
    const auto lines = text.layout();
    REQUIRE(lines.size() == 4);
    CHECK(isClose(lines[0].width, text.columnWidth));
    REQUIRE(lines[0].pieces.size() == 3); // a word, the space, a word
    CHECK(isClose(lines[0].pieces[2].origin.x + lines[0].pieces[2].width, text.columnWidth));
    CHECK(lines[1].width < text.columnWidth); // the last line is not stretched
    CHECK(isClose(lines[2].origin.x + lines[2].width, text.columnWidth));
    CHECK(isClose(lines[3].origin.x, 0.0));

    text.setContent("aa bb cc\nx\nd\ne");
    CHECK(text.paragraph(0).side == TextSide::Justify);
    CHECK(text.paragraph(2).side == TextSide::Right);
    CHECK_FALSE(text.paragraph(3).side.has_value());
    text.setContent("d");
    CHECK(text.paragraphs.size() <= 1);
}

TEST_CASE("Lists count their paragraphs", "[core][geometry][text]") {
    CHECK(listMarker(TextList::Number, 12) == "12.");
    CHECK(listMarker(TextList::Lower, 28) == "ab.");
    CHECK(listMarker(TextList::Upper, 26) == "Z.");
    Text text{{0.0, 0.0}, 2.0, Angle{}, "aa bb\ncc\ndd\nee"};
    text.columnWidth = (kListIndent + textAdvance("aa")) * 2.0 * 1.01;
    const ParagraphFormat item{{}, TextList::Number, 0.0};
    text.setParagraphs({item, item, {}, item});
    const auto lines = text.layout();
    REQUIRE(lines.size() == 5);
    CHECK(lines[0].pieces.front().text == "1.");
    CHECK(isClose(lines[0].pieces.back().origin.x, kListIndent * 2.0));
    CHECK(isClose(lines[1].pieces.front().origin.x, kListIndent * 2.0)); // under the words, not the number
    CHECK(lines[2].pieces.front().text == "2.");
    CHECK(lines[3].pieces.front().text == "dd");
    CHECK(lines[4].pieces.front().text == "1."); // begins again
}

TEST_CASE("Fractions stand in one line", "[core][geometry][text]") {
    Text text{{0.0, 0.0}, 10.0, Angle{}, "H 1/2 a"};
    TextFormat stack;
    stack.script = TextScript::Stack;
    text.setRuns({{2, 5, stack}});
    auto pieces = text.layout().front().pieces;
    REQUIRE(pieces.size() == 5);
    CHECK(pieces[1].text == "1");
    CHECK(isClose(pieces[1].height, 7.0));
    CHECK(pieces[1].origin.y > 5.0);
    CHECK(pieces[2].origin.y + 7.0 < 5.0);
    CHECK(pieces[3].rule);
    CHECK(isClose(pieces[3].origin.y, 5.0));
    CHECK(isClose(text.layout().front().height, 10.0));
    CHECK(text.layout().front().ascent > 13.0);
    text.content[3] = '^';
    CHECK(text.layout().front().pieces.size() == 4); // no bar
    text.content[3] = '#';
    CHECK(text.layout().front().pieces[2].text == "/");
    CHECK(isClose(text.layout().front().pieces[2].height, 10.0));
}
