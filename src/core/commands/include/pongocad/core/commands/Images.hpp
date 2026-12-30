#pragma once

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/RasterImage.hpp>

#include <cstddef>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::commands {

/// Adds the picture; `locked` puts it on the locked layer kUnderlayLayer, else
/// it goes on the current one.
[[nodiscard]] std::unique_ptr<Command> attachImage(const model::Document& document, model::RasterImage image, bool locked);

/// A file with pictures of it in the drawing.
struct ImageUse {
    std::string file;
    std::size_t images{0};   ///< in the drawing, all spaces
    std::size_t inBlocks{0}; ///< but for those in attached drawings
    std::set<int> pages{};   ///< RasterImage::page of all of them
};
[[nodiscard]] std::vector<ImageUse> imageFiles(const model::Document& document);

/// In pixels.
struct PictureSize {
    int wide{1};
    int high{1};
};

/// Shows another file, or the same one of a new size, wherever `file` is seen.
/// The width stays, the height follows the proportions of the new file.
/// `sizes` are by pages, for all those in use. nullptr when nothing changes.
[[nodiscard]] std::unique_ptr<Command> setImageFile(
    const model::Document& document, std::string_view file, const std::string& newFile, const std::map<int, PictureSize>& sizes
);

/// Points at another place of the very same file wherever `file` is seen.
[[nodiscard]] std::unique_ptr<Command> renameImageFile(
    const model::Document& document, std::string_view file, const std::string& newFile
);

/// Removes the pictures of the file, but for those in blocks. nullptr when there are none.
[[nodiscard]] std::unique_ptr<Command> detachImage(const model::Document& document, std::string_view file);

} // namespace pongocad::core::commands
