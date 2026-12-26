#pragma once

// Of pictures, what libdxfrw skips: the outline of what is seen of them, and
// the classes without which AutoCAD would not know them.

#include <pongocad/core/model/ImageSettings.hpp>
#include <pongocad/core/model/RasterImage.hpp>

#include <cstddef>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace pongocad::io::dxf {

/// Clips by the handles of their pictures, in places of the picture, but for
/// those that show all of it and for outlines we could not use.
[[nodiscard]] std::unordered_map<std::uint64_t, core::model::InsertClip> imageClipsIn(const std::string& dxf);

/// Of the first object of every BLOCK, in file order; 0 for an empty one.
[[nodiscard]] std::vector<std::uint64_t> firstHandlesOfBlocks(const std::string& dxf);

/// Goes at the end of an IMAGE.
[[nodiscard]] std::string imageClipGroups(const core::model::RasterImage& image);
/// For the CLASSES section, when there are pictures.
[[nodiscard]] std::string imageClasses(std::size_t images, std::size_t files);
/// The object with IMAGEFRAME and IMAGEQUALITY, for the OBJECTS section, and its class.
[[nodiscard]] std::string imageVariables(const core::model::ImageSettings& settings, const std::string& handle);
[[nodiscard]] std::string imageVariablesClass();

} // namespace pongocad::io::dxf
