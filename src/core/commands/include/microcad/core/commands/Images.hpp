#pragma once

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/RasterImage.hpp>

#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace microcad::core::commands {

/// Adds the picture; `locked` puts it on the locked layer kUnderlayLayer, else
/// it goes on the current one.
[[nodiscard]] std::unique_ptr<Command> attachImage(const model::Document& document, model::RasterImage image, bool locked);

/// A file with pictures of it in the drawing.
struct ImageUse {
    std::string file;
    std::size_t images{0};   ///< in the drawing, all spaces
    std::size_t inBlocks{0}; ///< but for those in attached drawings
};
[[nodiscard]] std::vector<ImageUse> imageFiles(const model::Document& document);

/// Shows another file, or the same one of a new size, wherever `file` is seen.
/// The width stays, the height follows the proportions of the new file.
/// nullptr when nothing changes.
[[nodiscard]] std::unique_ptr<Command> setImageFile(
    const model::Document& document, std::string_view file, const std::string& newFile, int pixelsWide, int pixelsHigh
);

/// Points at another place of the very same file wherever `file` is seen.
[[nodiscard]] std::unique_ptr<Command> renameImageFile(
    const model::Document& document, std::string_view file, const std::string& newFile
);

/// Removes the pictures of the file, but for those in blocks. nullptr when there are none.
[[nodiscard]] std::unique_ptr<Command> detachImage(const model::Document& document, std::string_view file);

} // namespace microcad::core::commands
