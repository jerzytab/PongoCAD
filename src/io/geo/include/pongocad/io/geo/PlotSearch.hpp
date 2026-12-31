#pragma once

// The Polish service that finds plots by their numbers (ULDK). What to ask for and what it answers; nothing here connects.

#include <pongocad/io/geo/FeatureSet.hpp>

#include <expected>
#include <string>
#include <string_view>

namespace pongocad::io::geo {

/// Names of what is known about a plot, in the words of the user.
struct PlotNames {
    std::string id{};
    std::string number{};
    std::string district{};
    std::string commune{};
    std::string county{};
    std::string voivodeship{};
};

/// `words`: "141201_1.0001.6509", or a district and a number: "Krzewina 134".
[[nodiscard]] std::string addressOfPlots(std::string_view service, std::string_view words);
/// Plots with their outlines in PL-1992, the values in the order of PlotNames. None when nothing is found; the error is a text
/// for the user.
[[nodiscard]] std::expected<FeatureSet, std::string> readPlots(std::string_view answer, const PlotNames& names);

} // namespace pongocad::io::geo
