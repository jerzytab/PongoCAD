#include <pongocad/io/geo/PlotSearch.hpp>

#include "Addresses.hpp"

#include <array>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <format>
#include <optional>
#include <system_error>
#include <utility>
#include <vector>

namespace pongocad::io::geo {

namespace {

using core::geometry::Vec2;

constexpr std::string_view kSpaces{" \t\r\n"};
constexpr std::string_view kSystem{"EPSG:2180"};

std::string_view trimmed(std::string_view text) noexcept {
    const auto from = text.find_first_not_of(kSpaces);
    return from == std::string_view::npos ? std::string_view{} : text.substr(from, text.find_last_not_of(kSpaces) - from + 1);
}

/// Cuts off what is before `mark`, or all.
std::string_view cut(std::string_view& rest, char mark) noexcept {
    const auto end = rest.find(mark);
    const auto out = rest.substr(0, end);
    rest.remove_prefix(end == std::string_view::npos ? rest.size() : end + 1);
    return out;
}

/// "677047.39 481558.91"; a height after them is left out.
std::optional<Vec2> pointIn(std::string_view text) {
    std::array<double, 2> read{};
    for (auto& value : read) {
        text = trimmed(text);
        const auto end = std::from_chars(text.data(), text.data() + text.size(), value);
        if (end.ec != std::errc{} || !std::isfinite(value)) {
            return std::nullopt;
        }
        text.remove_prefix(static_cast<std::size_t>(end.ptr - text.data()));
    }
    return Vec2{read[0], read[1]};
}

/// The rings of "POLYGON((…),(…))" or "MULTIPOLYGON(((…)))": what is in the innermost brackets.
std::vector<std::vector<Vec2>> ringsIn(std::string_view shape) {
    std::vector<std::vector<Vec2>> out;
    if (!shape.contains("POLYGON")) {
        return out;
    }
    for (auto close = shape.find(')'); close != std::string_view::npos; close = shape.find(')', close + 1)) {
        const auto open = shape.rfind('(', close);
        auto inside = open == std::string_view::npos ? std::string_view{} : shape.substr(open + 1, close - open - 1);
        if (inside.empty() || inside.contains(')')) {
            continue; // the end of a group of rings
        }
        std::vector<Vec2> ring;
        while (!inside.empty()) {
            const auto point = pointIn(cut(inside, ','));
            if (!point) {
                return {};
            }
            ring.push_back(*point);
        }
        if (ring.size() > 1 && ring.front().distanceTo(ring.back()) <= 0.0) {
            ring.pop_back();
        }
        if (ring.size() > 2) {
            out.push_back(std::move(ring));
        }
    }
    return out;
}

} // namespace

std::string addressOfPlots(std::string_view service, std::string_view words) {
    return std::format("{}?request=GetParcelByIdOrNr&id={}&result=geom_wkt,teryt,parcel,region,commune,county,voivodeship&srid=2180", service, encodedInAddress(trimmed(words)));
}

std::expected<FeatureSet, std::string> readPlots(std::string_view answer, const PlotNames& names) {
    FeatureSet out;
    out.system = kSystem;
    for (const auto& name : {names.id, names.number, names.district, names.commune, names.county, names.voivodeship}) {
        out.fields.push_back({name, core::model::DataKind::Text, {}});
    }
    const auto first = trimmed(cut(answer, '\n')); // the number of plots, or -1 and what is wrong
    int count = 0;
    const auto read = std::from_chars(first.data(), first.data() + first.size(), count);
    if (read.ec != std::errc{}) {
        return std::unexpected{"The answer of the server cannot be read."};
    }
    if (count < 0) {
        const auto why = trimmed(first.substr(static_cast<std::size_t>(read.ptr - first.data())));
        return why.starts_with("brak wynik") ? std::expected<FeatureSet, std::string>{std::move(out)}
                                             : std::unexpected{why.empty() ? std::string{"The answer of the server cannot be read."} : std::string{why}};
    }
    while (!answer.empty()) {
        auto row = trimmed(cut(answer, '\n'));
        if (row.empty()) {
            continue;
        }
        Feature plot{.kind = Feature::Kind::Areas, .parts = ringsIn(cut(row, '|'))};
        while (plot.values.size() < out.fields.size()) {
            plot.values.emplace_back(trimmed(cut(row, '|')));
        }
        if (plot.parts.empty()) {
            ++out.leftOut;
        } else {
            out.features.push_back(std::move(plot));
        }
    }
    return out;
}

} // namespace pongocad::io::geo
