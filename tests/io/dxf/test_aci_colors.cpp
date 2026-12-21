#include <opencad2d/io/dxf/AciColors.hpp>

#include <catch2/catch_test_macros.hpp>

namespace {

using opencad2d::core::model::ColorRgb;
using opencad2d::io::dxf::aciToRgb;
using opencad2d::io::dxf::isAciColor;
using opencad2d::io::dxf::nearestAci;

} // namespace

TEST_CASE("ACI palette matches AutoCAD's standard colours", "[io][dxf][aci]") {
    CHECK(aciToRgb(1) == ColorRgb{255, 0, 0});
    CHECK(aciToRgb(2) == ColorRgb{255, 255, 0});
    CHECK(aciToRgb(3) == ColorRgb{0, 255, 0});
    CHECK(aciToRgb(4) == ColorRgb{0, 255, 255});
    CHECK(aciToRgb(5) == ColorRgb{0, 0, 255});
    CHECK(aciToRgb(6) == ColorRgb{255, 0, 255});
    CHECK(aciToRgb(7) == ColorRgb{255, 255, 255});
    CHECK(aciToRgb(8) == ColorRgb{128, 128, 128});
    CHECK(aciToRgb(9) == ColorRgb{192, 192, 192});
    CHECK(aciToRgb(10) == ColorRgb{255, 0, 0});
    CHECK(aciToRgb(11) == ColorRgb{255, 127, 127});
    CHECK(aciToRgb(12) == ColorRgb{204, 0, 0});
    CHECK(aciToRgb(13) == ColorRgb{204, 102, 102});
    CHECK(aciToRgb(19) == ColorRgb{76, 38, 38});
    CHECK(aciToRgb(20) == ColorRgb{255, 63, 0});
    CHECK(aciToRgb(21) == ColorRgb{255, 159, 127});
    CHECK(aciToRgb(30) == ColorRgb{255, 127, 0});
    CHECK(aciToRgb(40) == ColorRgb{255, 191, 0});
    CHECK(aciToRgb(50) == ColorRgb{255, 255, 0});
    CHECK(aciToRgb(60) == ColorRgb{191, 255, 0});
    CHECK(aciToRgb(140) == ColorRgb{0, 191, 255});
    CHECK(aciToRgb(250) == ColorRgb{51, 51, 51});
    CHECK(aciToRgb(251) == ColorRgb{80, 80, 80});
    CHECK(aciToRgb(252) == ColorRgb{105, 105, 105});
    CHECK(aciToRgb(253) == ColorRgb{130, 130, 130});
    CHECK(aciToRgb(254) == ColorRgb{190, 190, 190});
    CHECK(aciToRgb(255) == ColorRgb{255, 255, 255});
}

TEST_CASE("Every ACI colour maps back to an identical colour", "[io][dxf][aci]") {
    for (int aci = 1; aci <= 255; ++aci) {
        INFO("ACI " << aci);
        const ColorRgb rgb = aciToRgb(aci);
        CHECK(isAciColor(rgb));
        CHECK(aciToRgb(nearestAci(rgb)) == rgb);
    }
}

TEST_CASE("Colours outside the palette get the nearest index", "[io][dxf][aci]") {
    CHECK_FALSE(isAciColor(ColorRgb{250, 5, 3}));
    CHECK(aciToRgb(nearestAci(ColorRgb{250, 5, 3})) == ColorRgb{255, 0, 0});
    CHECK(nearestAci(ColorRgb{254, 254, 254}) % 248 == 7); // white: 7 or 255
}
