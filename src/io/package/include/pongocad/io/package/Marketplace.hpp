#pragma once

#include <pongocad/io/package/Package.hpp>

#include <compare>
#include <cstdint>

namespace pongocad::io::package {

inline constexpr int kMarketVersion = 1;
inline constexpr std::string_view kMarketFormatName = "pongocad-marketplace";
inline constexpr std::int64_t kLargestIndex = 8 * 1024 * 1024;

/// What the index says about a package, to choose it before downloading.
struct MarketEntry {
    std::string id;
    std::string name;
    std::string version;
    std::string author;
    std::string licence;
    std::string description;
    std::vector<std::string> symbols; ///< names of the blocks
    std::vector<std::string> scripts; ///< file names
    std::int64_t size{0};             ///< of the file, in bytes
    std::string sha256;               ///< of the file, 64 lower-case hexadecimal digits
};

struct MarketIndex {
    std::vector<MarketEntry> packages; ///< in the order of the index
    int skipped{0};                    ///< broken entries and repeated ids
};

/// The index lies next to the folder "packages" with files named after ids.
/// It never says where to download from, so it cannot send anyone elsewhere.
[[nodiscard]] std::string marketPathOf(const MarketEntry& entry);
[[nodiscard]] std::expected<MarketIndex, PackageError> readMarketIndex(std::string_view json);

/// The package from a downloaded file, if that is the very file the index means.
[[nodiscard]] std::expected<Package, PackageError> readMarketPackage(const MarketEntry& entry, std::string_view file);

/// By numbers: 0.10 is after 0.9, and 1.0 the same as 1.0.0.
[[nodiscard]] std::strong_ordering compareVersions(std::string_view a, std::string_view b);

enum class MarketState {
    NotInstalled,
    Installed,   ///< this version or a later one
    Outdated,
    OtherAuthor, ///< a package with this id, but somebody else's: replaced only when asked
};
[[nodiscard]] MarketState marketStateOf(const MarketEntry& entry, const Package* installed);

} // namespace pongocad::io::package
