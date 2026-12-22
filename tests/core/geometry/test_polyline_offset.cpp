#include <microcad/core/geometry/Hatch.hpp>
#include <microcad/core/geometry/PolylineOffset.hpp>
#include <microcad/core/geometry/Region.hpp>
#include <microcad/core/geometry/Tolerance.hpp>

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <random>
#include <sstream>
#include <string>
#include <vector>

namespace geo = microcad::core::geometry;
using geo::Vec2;

namespace {

/// What AutoCAD 2027 makes of polylines:
/// name;closed;distance;side point;vertices with bulges;results...
/// A result with * is closed though the line is open.
constexpr auto kAutoCad = R"(
slot_out;1;5.0;20.0,-10.0;0.0,0.0,0.0 40.0,0.0,1.0 40.0,20.0,0.0 0.0,20.0,1.0;0,-5,0 40,-5,1 40,25,0 0,25,1
slot_in;1;5.0;20.0,10.0;0.0,0.0,0.0 40.0,0.0,1.0 40.0,20.0,0.0 0.0,20.0,1.0;0,5,0 40,5,1 40,15,0 0,15,1
cap_out;1;4.0;20.0,-10.0;0.0,0.0,0.0 40.0,0.0,0.0 40.0,20.0,0.5 0.0,20.0,0.0;-4,-4,0 44,-4,0 44,21.2788206,0.53004914 -4,21.2788206,0
cap_in;1;4.0;20.0,5.0;0.0,0.0,0.0 40.0,0.0,0.0 40.0,20.0,0.5 0.0,20.0,0.0;4,4,0 36,4,0 36,18.60147051,0.46240809 4,18.60147051,0
bite_out;1;4.0;20.0,-10.0;0.0,0.0,0.0 40.0,0.0,0.0 40.0,20.0,-0.5 0.0,20.0,0.0;-4,-4,0 44,-4,0 44,20,0.72075922 36.8,22.4,-0.5 3.2,22.4,0.72075922 -4,20,0
bite_in;1;4.0;5.0,5.0;0.0,0.0,0.0 40.0,0.0,0.0 40.0,20.0,-0.5 0.0,20.0,0.0;4,4,0 36,4,0 36,10.81322676,-0.30082667 4,10.81322676,0
open_left;0;3.0;5.0,3.0;0.0,0.0,0.0 20.0,0.0,0.5 30.0,10.0,0.0 30.0,30.0,-0.4 50.0,30.0,0.0;0,3,0 20.23536144,3,0.52064835 27,9.76463856,0 27,31.21537451,-0.42230441 52.06896552,32.17241379,-0.42230441
open_right;0;3.0;5.0,-3.0;0.0,0.0,0.0 20.0,0.0,0.5 30.0,10.0,0.0 30.0,30.0,-0.4 50.0,30.0,0.0;0,-3,0 19.80241284,-3,0.48798525 33,10.19758716,0 33,28.6241438,-0.3694057 47.93103448,27.82758621,-0.3694057
tight_left;0;8.0;5.0,8.0;0.0,0.0,0.0 20.0,0.0,1.0 20.0,10.0,0.0 0.0,10.0,0.0
tight_right;0;8.0;5.0,-8.0;0.0,0.0,0.0 20.0,0.0,1.0 20.0,10.0,0.0 0.0,10.0,0.0;0,-8,0 20,-8,1 20,18,0 0,18,0
ushape_in;0;6.0;5.0,6.0;0.0,0.0,0.0 20.0,0.0,0.0 20.0,10.0,0.0 0.0,10.0,0.0
neck_in;1;3.0;5.0,5.0;0.0,0.0,0.0 20.0,0.0,0.0 20.0,8.0,0.0 40.0,8.0,0.0 40.0,0.0,0.0 60.0,0.0,0.0 60.0,20.0,0.0 40.0,20.0,0.0 40.0,12.0,0.0 20.0,12.0,0.0 20.0,20.0,0.0 0.0,20.0,0.0;3,3,0 17,3,0 17,11,0 17,17,0 3,17,0;43,9,0 43,3,0 57,3,0 57,17,0 43,17,0
notch_out;1;4.0;-10.0,5.0;0.0,0.0,0.0 40.0,0.0,0.0 40.0,20.0,0.0 23.0,20.0,0.0 23.0,5.0,0.0 17.0,5.0,0.0 17.0,20.0,0.0 0.0,20.0,0.0;-4,-4,0 44,-4,0 44,24,0 19,24,0 -4,24,0
arcs_out;1;2.0;-30.0,0.0;0.0,0.0,0.4 20.0,0.0,0.4 20.0,20.0,-0.4 0.0,20.0,0.4;-1.41458315,-1.41458315,0.40171566 21.41458315,-1.41458315,0.43909703 19.87206843,22.83238857,-0.48950112 0.12793157,22.83238857,0.43909703
arcs_in;1;2.0;10.0,5.0;0.0,0.0,0.4 20.0,0.0,0.4 20.0,20.0,-0.4 0.0,20.0,0.4;1.41470148,1.41470148,0.39773823 18.58529852,1.41470148,0.35618847 19.73413739,17.17721616,-0.32639935 0.26586261,17.17721616,0.35618847
vee_out;0;5.0;20.0,-5.0;0.0,0.0,0.0 40.0,0.0,0.0 0.0,6.0,0.0;0,-5,0 107.03958069,-5,0 0.74170226,10.94468176,0
lens_out;1;3.0;0.0,-20.0;-20.0,0.0,0.3 20.0,0.0,0.3;-25.03996805,0,0.35942538 25.03996805,0,0.35942538
lens_in;1;3.0;0.0,0.0;-20.0,0.0,0.3 20.0,0.0,0.3;-13.82027496,0,0.21707238 13.82027496,0,0.21707238
eight_a;1;2.0;-3.0,10.0;0.0,0.0,0.0 40.0,20.0,0.0 40.0,0.0,0.0 0.0,20.0,0.0;24.47213595,10,0 38,16.76393202,0 38,3.23606798,0
eight_b;1;2.0;3.0,10.0;0.0,0.0,0.0 40.0,20.0,0.0 40.0,0.0,0.0 0.0,20.0,0.0;2,3.23606798,0 15.52786405,10,0 2,16.76393202,0
loop_left;0;2.0;5.0,3.0;0.0,0.0,0.0 40.0,0.0,0.0 40.0,20.0,0.0 20.0,20.0,0.0 20.0,-20.0,0.0;0,2,0 18,2,0;22,-2,0 22,-20,0;*22,2,0 38,2,0 38,18,0 22,18,0
loop_right;0;2.0;5.0,-3.0;0.0,0.0,0.0 40.0,0.0,0.0 40.0,20.0,0.0 20.0,20.0,0.0 20.0,-20.0,0.0;0,-2,0 18,-2,0 18,-20,0;22,-2,0 42,-2,0 42,22,0 18,22,0 18,2,0
loop_mid;0;2.0;5.0,3.0;0.0,0.0,0.0 40.0,0.0,0.0 40.0,20.0,0.0 15.0,20.0,0.0 15.0,-14.0,0.0;0,2,0 13,2,0;17,-2,0 17,-14,0;*17,2,0 38,2,0 38,18,0 17,18,0
sharp_a;1;2.42;0.0,0.0;21.2014895,37.6488721,-0.187354255 -23.3382861,12.7269609,-0.117036778 -6.38512958,-51.1036157,-0.180156001;8.33196039,22.57397542,-0.10511521 -19.64604837,10.88249423,-0.06237345 -7.4280162,-23.13217223,-0.08986915
sharp_b;1;2.42;900.0,700.0;21.2014895,37.6488721,-0.187354255 -23.3382861,12.7269609,-0.117036778 -6.38512958,-51.1036157,-0.180156001
cee;0;3.0;10.0,10.0;20.0,8.0,0.0 20.0,0.0,0.0 0.0,0.0,0.0 0.0,20.0,0.0 30.0,20.0,0.0 30.0,10.0,0.0 21.0,10.0,0.0;17,8,0 17,3,0 3,3,0 3,17,0 27,17,0 27,13,0 21,13,0
stub;0;4.0;5.0,1.0;0.0,0.0,0.0 40.0,0.0,0.0 40.0,20.0,0.0 20.0,20.0,0.0 20.0,2.0,0.0;0,4,0 16,4,0;*24,4,0 36,4,0 36,16,0 24,16,0
near_end;0;4.0;5.0,1.0;0.0,0.0,0.0 40.0,0.0,0.0 40.0,20.0,0.0 20.0,20.0,0.0 20.0,7.0,0.0;0,4,0 17.35424869,4,0;22.64575131,4,0 36,4,0 36,16,0 24,16,0 24,7,0
r209;0;10.116955566;0.0,0.0;31.7233245,0.111513285,-0.235631042 17.2220842,19.8835981,0.0 -0.513017359,52.1903038,-0.0274747864 -45.4108463,24.372742,0.0 -51.1958232,-14.5208892,-0.0668312747 -11.9138813,-26.668875,0.0 2.09782345,-30.8253656,0.106727274 19.5860535,-8.75637782,0.0;15.42518481,0.46533361,-0.1196831 7.60310523,16.38216831,0 -4.02141744,37.55769029,-0.01916752 -36.13975234,17.9375603,0 -39.77242104,-6.48564469,-0.0505453 -8.34341662,-17.17532641,0 -0.45422499,-19.51560916,0.08346755 10.509357,-4.28800333,0.08346755
spike_wall;1;2.0;5.0,20.0;0.0,0.0,0.0 18.0,0.0,0.0 20.0,15.0,0.0 22.0,0.0,0.0 40.0,0.0,0.0 40.0,22.0,0.0 0.0,22.0,0.0;*2,2,0 16.24896721,2,0 18.64896721,20,0 2,20,0;*21.35103279,20,0 23.75103279,2,0 38,2,0 38,20,0
spike_close;1;2.0;5.0,15.0;0.0,0.0,0.0 18.0,0.0,0.0 20.0,15.0,0.0 22.0,0.0,0.0 40.0,0.0,0.0 40.0,18.5,0.0 0.0,18.5,0.0;*2,2,0 16.24896721,2,0 18.18230054,16.5,0 2,16.5,0;*21.81769946,16.5,0 23.75103279,2,0 38,2,0 38,16.5,0
spikes;1;2.0;5.0,15.0;0.0,0.0,0.0 18.0,0.0,0.0 20.0,15.0,0.0 22.0,0.0,0.0 40.0,0.0,0.0 40.0,34.5,0.0 23.0,34.5,0.0 21.0,19.5,0.0 19.0,34.5,0.0 0.0,34.5,0.0;*2,2,0 16.24896721,2,0 18.78230054,21,0 17.24896721,32.5,0 2,32.5,0;*22.21769946,13.5,0 23.75103279,2,0 38,2,0 38,32.5,0 24.75103279,32.5,0
teeth30;1;2.0;0.0,0.0;7.500000000,0.000000000,0.0 9.226526961,1.961158847,0.2 9.552350306,4.252980368,0.0 8.162680600,5.930534598,0.2 5.690932020,6.320420322,0.0 3.223825159,5.583828969,0.2 1.509632281,4.646170419,0.0 0.475880689,4.527702312,0.2 -0.586007480,5.575488736,0.0 -2.333214800,7.180896781,0.2 -4.735479898,8.202091782,0.0 -7.002120376,7.776642521,0.2 -8.141782577,5.915351297,0.0 -7.726123510,3.439891814,0.2 -6.260694962,1.330751795,0.0 -4.860912720,0.000000000,0.2 -4.462765966,-0.948590189,0.0 -5.157501879,-2.296267781,0.2 -6.149232308,-4.467678785,0.0 -6.362568411,-7.066348103,0.2 -5.235911035,-9.068863933,0.0 -3.101677890,-9.545982977,0.2 -0.879016964,-8.363287743,0.0 0.664151459,-6.318979045,0.2 1.494807566,-4.600544640,0.0 2.286560991,-3.960439813,0.2 3.804343087,-4.225151045,0.0 6.190005891,-4.497302530,0.2 8.720605234,-3.882663605,0.0 10.249323239,-2.178560909,0.2
)";

std::vector<std::string> splitAt(const std::string& text, char by) {
    std::vector<std::string> out;
    std::istringstream in{text};
    for (std::string part; std::getline(in, part, by);) {
        out.push_back(part);
    }
    return out;
}

std::vector<double> numbers(const std::string& text) {
    std::vector<double> out;
    for (const auto& part : splitAt(text, ',')) {
        out.push_back(std::stod(part));
    }
    return out;
}

geo::Polyline polylineOf(const std::string& text, bool closed) {
    geo::Polyline out;
    out.closed = closed;
    for (const auto& vertex : splitAt(text, ' ')) {
        const auto v = numbers(vertex);
        out.vertices.emplace_back(Vec2{v[0], v[1]}, v[2]);
    }
    return out;
}

std::string textOf(const std::vector<geo::Polyline>& lines) {
    std::ostringstream out;
    out.precision(9);
    for (const auto& line : lines) {
        out << (line.closed ? "closed" : "open");
        for (const auto& v : line.vertices) {
            out << ' ' << v.position.x << ',' << v.position.y << ',' << v.bulge;
        }
        out << '\n';
    }
    return out.str();
}

/// Points all along the line, with none at the corners.
std::vector<Vec2> pointsOn(const geo::Polyline& line) {
    std::vector<Vec2> out;
    for (std::size_t i = 0; i < line.segmentCount(); ++i) {
        const auto& a = line.vertices[i];
        const Vec2 b = line.vertices[(i + 1) % line.vertices.size()].position;
        for (int k = 1; k < 16; ++k) {
            const double t = k / 16.0;
            if (const auto arc = geo::bulgeToArc(a.position, b, a.bulge)) {
                const auto turn = geo::Angle::fromRadians(4.0 * std::atan(a.bulge) * t);
                out.push_back(a.position.rotatedAround(arc->center, turn));
            } else {
                out.push_back(geo::lerp(a.position, b, t));
            }
        }
    }
    return out;
}

/// Both lie on one another.
bool sameShape(const std::vector<geo::Polyline>& a, const std::vector<geo::Polyline>& b, double eps) {
    const auto covers = [&](const auto& these, const auto& those) {
        for (const auto& line : these) {
            for (const auto& p : pointsOn(line)) {
                if (std::ranges::none_of(those, [&](const auto& other) { return other.distanceToPoint(p) < eps; })) {
                    return false;
                }
            }
        }
        return true;
    };
    return covers(a, b) && covers(b, a);
}

} // namespace

TEST_CASE("Polyline offset: the same as in AutoCAD", "[geometry][offset]") {
    for (const auto& row : splitAt(kAutoCad, '\n')) {
        if (row.empty()) {
            continue;
        }
        const auto fields = splitAt(row, ';');
        const bool closed = fields[1] == "1";
        const auto at = numbers(fields[3]);
        const auto line = polylineOf(fields[4], closed);
        std::vector<geo::Polyline> expected;
        for (std::size_t i = 5; i < fields.size(); ++i) {
            const bool loop = fields[i].starts_with('*');
            expected.push_back(polylineOf(fields[i].substr(loop ? 1 : 0), closed || loop));
        }
        const auto made = geo::offsetPolyline(line, std::stod(fields[2]), {at[0], at[1]});
        INFO(fields[0] << "\nmade\n" << textOf(made) << "expected\n" << textOf(expected));
        CHECK(made.size() == expected.size());
        CHECK(sameShape(made, expected, 1e-6));
    }
}

TEST_CASE("Polyline offset: any shape keeps its distance", "[geometry][offset]") {
    std::mt19937 random{7};
    std::uniform_real_distribution<double> real{0.0, 1.0};
    for (int round = 0; round < 400; ++round) {
        // A star around the origin, so that it does not cross itself.
        geo::Polyline line;
        line.closed = round % 2 == 0;
        const int count = 3 + round % 6;
        for (int i = 0; i < count; ++i) {
            const auto angle = geo::Angle::fromRadians(geo::kTwoPi * (i + 0.6 * real(random)) / count);
            const double bulge = real(random) < 0.5 ? 0.0 : 0.5 * real(random) - 0.25;
            line.vertices.emplace_back(Vec2{20.0 + 40.0 * real(random), 0.0}.rotated(angle), bulge);
        }
        const double distance = 0.5 + 10.0 * real(random);
        for (const Vec2 side : {Vec2{0.0, 0.0}, Vec2{900.0, 700.0}}) {
            const auto made = geo::offsetPolyline(line, distance, side);
            INFO("round " << round << " by " << distance << "\n" << textOf({line}) << "made\n" << textOf(made));
            for (const auto& part : made) {
                for (const auto& p : pointsOn(part)) {
                    CHECK(line.distanceToPoint(p) > distance - 1e-6);
                }
                CHECK((part.closed || !line.closed));
            }
            if (line.closed && line.vertices.size() > 3 && side.x > 0.0) {
                // Around it goes at least the line itself.
                REQUIRE(!made.empty());
                double most = 0.0;
                for (const auto& part : made) {
                    most = std::max(most, std::abs(geo::signedArea(part)));
                }
                CHECK(most > std::abs(geo::signedArea(line)));
            }
        }
    }
}

TEST_CASE("Polyline offset: straight shapes match offset regions", "[geometry][offset]") {
    // The two are worked out in quite different ways.
    std::mt19937 random{11};
    std::uniform_real_distribution<double> real{0.0, 1.0};
    int parts = 0;
    for (int round = 0; round < 60; ++round) {
        geo::Polyline line;
        line.closed = true;
        const int count = 4 + round % 20;
        for (int i = 0; i < count; ++i) {
            const auto angle = geo::Angle::fromRadians(geo::kTwoPi * (i + 0.6 * real(random)) / count);
            line.vertices.emplace_back(Vec2{20.0 + 40.0 * real(random), 0.0}.rotated(angle));
        }
        if (round % 2 == 1) {
            // A strip with narrow places.
            line.vertices.clear();
            for (int i = 0; i < count; ++i) {
                line.vertices.emplace_back(Vec2{12.0 * i, -1.0 - 20.0 * real(random)});
            }
            for (int i = count - 1; i >= 0; --i) {
                line.vertices.emplace_back(Vec2{12.0 * i, 1.0 + 20.0 * real(random)});
            }
        }
        const double distance = 0.5 + 14.0 * real(random);
        const geo::Region region{{line}};
        for (const double sign : {1.0, -1.0}) {
            const auto made = geo::offsetPolyline(line, distance, sign > 0.0 ? Vec2{-900.0, 0.5} : Vec2{0.1, 0.0});
            const auto expected = region.offset(sign * distance).loops;
            INFO("round " << round << " by " << sign * distance << "\n" << textOf({line}) << "made\n" << textOf(made)
                          << "expected\n" << textOf(expected));
            CHECK(made.size() == expected.size());
            CHECK(sameShape(made, expected, 1e-5));
            parts += made.size() > 1 ? 1 : 0;
        }
    }
    CHECK(parts > 5);
}

TEST_CASE("Polyline offset: a jagged ring stays a ring", "[geometry][offset]") {
    for (const bool closed : {true, false}) {
        geo::Polyline line;
        line.closed = closed;
        for (int i = 0; i < 300; ++i) {
            const auto angle = geo::Angle::fromRadians(6.2 * i / 300);
            line.vertices.emplace_back(Vec2{100.0 + 3.0 * std::sin(i * 0.7), 0.0}.rotated(angle), i % 2 * 0.2);
        }
        for (const Vec2 side : {Vec2{0.0, 0.0}, Vec2{300.0, 1.0}}) {
            const auto made = geo::offsetPolyline(line, 2.0, side);
            INFO(textOf(made));
            REQUIRE(made.size() == 1);
            CHECK(made.front().closed == closed);
        }
    }
}
