#pragma once

#include <pongocad/core/model/Document.hpp>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::io::package {

inline constexpr int kFormatVersion = 1;
inline constexpr std::string_view kFormatName = "pongocad-package";
inline constexpr std::string_view kFileExtension = ".pongopack";
inline constexpr std::int64_t kLargestFile = 64 * 1024 * 1024;

struct PackageError {
    std::string message;
};

/// For blocks drawn in millimetres on the printed map: they are meant for one
/// scale and get smaller or larger on the others.
struct MapSigns {
    int scale{500};         ///< 1:500
    double elsewhere{0.75}; ///< size at any other scale, against that at `scale`

    [[nodiscard]] bool operator==(const MapSigns&) const noexcept = default;
};

/// Never run by itself: it goes through the same consent as any other script.
struct PackageScript {
    std::string name; ///< a plain file name ending with ".py"
    std::string text;

    [[nodiscard]] bool operator==(const PackageScript&) const noexcept = default;
};

struct Package {
    std::string id;      ///< tells packages apart; see idFromName()
    std::string name;
    std::string version; ///< "1.2.0"
    std::string author;
    std::string licence;
    std::string description;
    std::optional<MapSigns> mapSigns;
    /// Each insert is a symbol to choose, on the layer it belongs to; layer
    /// "0" stands for the current one.
    core::model::Document drawing;
    std::vector<PackageScript> scripts;
};

/// Lower-case ASCII letters, digits and hyphens: it is a file name as well.
[[nodiscard]] bool isValidId(std::string_view id) noexcept;
/// "Znaki BDOT500 – próba" gives "znaki-bdot500-proba". Empty when nothing is left.
[[nodiscard]] std::string idFromName(std::string_view name);
/// Numbers with dots between them.
[[nodiscard]] bool isValidVersion(std::string_view version);

/// The symbols: inserts in the model.
[[nodiscard]] std::vector<const core::model::Entity*> symbolsOf(const Package& package);

/// The drawing of a package: an insert of each of the blocks, on the layer of
/// its first insert in `source`, with just the tables they need.
[[nodiscard]] core::model::Document drawingOfBlocks(const core::model::Document& source, std::span<const std::string> blocks);

/// Where a symbol goes.
struct Placement {
    int mapScale{500};
    double unitMillimetres{1000.0}; ///< length of a drawing unit in the terrain; for map signs
    bool onSheet{false};            ///< a sheet of paper, in millimetres
};
/// By what to scale the blocks of the package.
[[nodiscard]] double symbolScale(const Package& package, const core::model::DrawingUnits& drawing, const Placement& placement) noexcept;

/// UTF-8 JSON.
[[nodiscard]] std::string serialize(const Package& package);
/// Refuses anything unexpected: the file may come from a stranger.
[[nodiscard]] std::expected<Package, PackageError> deserialize(std::string_view json);

[[nodiscard]] std::expected<void, PackageError> saveFile(const Package& package, const std::filesystem::path& path);
[[nodiscard]] std::expected<Package, PackageError> loadFile(const std::filesystem::path& path);

} // namespace pongocad::io::package
