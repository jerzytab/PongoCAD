#include <opencad2d/io/dxf/AciColors.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <limits>

namespace opencad2d::io::dxf {

namespace {

using core::model::ColorRgb;

// Indices 10-249 are 24 hues (every 15 degrees) x 5 brightness levels x
// {full colour, half saturation}; AutoCAD truncates the components.
constexpr std::array<double, 5> kBrightness{255.0, 204.0, 153.0, 127.0, 76.0};

ColorRgb hueColor(int aci) noexcept {
    const int hueStep = aci / 10 - 1;        // 0..23
    const int shade = aci % 10;              // 0..9
    const double v = kBrightness[static_cast<std::size_t>(shade / 2)];
    const double low = (shade % 2 == 0) ? 0.0 : v * 0.5;
    const double hue = hueStep * 15.0;
    const double sector = hue / 60.0;
    const int sectorIndex = static_cast<int>(sector);
    const double f = sector - sectorIndex;
    const double rising = low + (v - low) * f;
    const double falling = v - (v - low) * f;

    double r = v;
    double g = low;
    double b = low;
    switch (sectorIndex) {
        case 0: r = v; g = rising; b = low; break;
        case 1: r = falling; g = v; b = low; break;
        case 2: r = low; g = v; b = rising; break;
        case 3: r = low; g = falling; b = v; break;
        case 4: r = rising; g = low; b = v; break;
        default: r = v; g = low; b = falling; break;
    }
    const auto channel = [](double c) { return static_cast<std::uint8_t>(std::floor(c + 1e-9)); };
    return ColorRgb{channel(r), channel(g), channel(b)};
}

std::array<ColorRgb, 256> buildPalette() noexcept {
    std::array<ColorRgb, 256> palette{};
    palette[0] = ColorRgb{0, 0, 0};
    palette[1] = ColorRgb{255, 0, 0};
    palette[2] = ColorRgb{255, 255, 0};
    palette[3] = ColorRgb{0, 255, 0};
    palette[4] = ColorRgb{0, 255, 255};
    palette[5] = ColorRgb{0, 0, 255};
    palette[6] = ColorRgb{255, 0, 255};
    palette[7] = ColorRgb{255, 255, 255};
    palette[8] = ColorRgb{128, 128, 128};
    palette[9] = ColorRgb{192, 192, 192};
    for (int aci = 10; aci <= 249; ++aci) {
        palette[static_cast<std::size_t>(aci)] = hueColor(aci);
    }
    constexpr std::array<std::uint8_t, 6> kGreys{51, 80, 105, 130, 190, 255};
    for (std::size_t i = 0; i < kGreys.size(); ++i) {
        palette[250 + i] = ColorRgb{kGreys[i], kGreys[i], kGreys[i]};
    }
    return palette;
}

const std::array<ColorRgb, 256>& palette() noexcept {
    static const std::array<ColorRgb, 256> kPalette = buildPalette();
    return kPalette;
}

} // namespace

ColorRgb aciToRgb(int aci) noexcept {
    if (aci < 1 || aci > 255) {
        return ColorRgb{255, 255, 255};
    }
    return palette()[static_cast<std::size_t>(aci)];
}

int nearestAci(const ColorRgb& color) noexcept {
    int best = 7;
    int bestDistance = std::numeric_limits<int>::max();
    for (int aci = 1; aci <= 255; ++aci) {
        const ColorRgb& c = palette()[static_cast<std::size_t>(aci)];
        const int dr = int{c.r} - int{color.r};
        const int dg = int{c.g} - int{color.g};
        const int db = int{c.b} - int{color.b};
        const int distance = dr * dr + dg * dg + db * db;
        if (distance < bestDistance) {
            bestDistance = distance;
            best = aci;
        }
    }
    return best;
}

bool isAciColor(const ColorRgb& color) noexcept {
    const ColorRgb rgb{color.r, color.g, color.b};
    return aciToRgb(nearestAci(rgb)) == rgb;
}

} // namespace opencad2d::io::dxf
