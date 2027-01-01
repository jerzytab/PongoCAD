#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>

#include <QJsonObject>

#include <cstdint>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace pongocad::io::native {

/// Something that both drawings changed, each in its own way.
struct MergeConflict {
    enum class Kind : std::uint8_t { Object, Layer, Linetype, Style, Block, Layout, Setting, Other };
    Kind kind{Kind::Object};
    std::string name{};           ///< of anything but an object; of a setting its key in the file
    core::model::EntityId object{}; ///< the same in mine() and theirs()
    bool removedInMine{false};
    bool removedInTheirs{false};
    // Of an object in both of them: what is not the same.
    bool shape{false};
    bool content{false}; ///< words of a text, attributes of a block
    bool look{false};    ///< layer, colour, style and the like
    bool data{false};    ///< what is told about it

    /// Whether the object of theirs may stand beside mine.
    [[nodiscard]] bool canKeepBoth() const noexcept { return !removedInMine && !removedInTheirs && (shape || content); }
    bool operator==(const MergeConflict&) const = default;
};

enum class Keep : std::uint8_t { Mine, Theirs, Both };

/// One drawing of two, each made of the same older one. Works on all that files keep, so that nothing is lost silently.
class DrawingMerge {
public:
    using Document = core::model::Document;

    /// `base`: the last version they have in common, null when there was none.
    [[nodiscard]] static std::expected<DrawingMerge, NativeError> of(
        const Document* base, const Document& mine, const Document& theirs, const std::filesystem::path& folder = {}
    );

    [[nodiscard]] const std::vector<MergeConflict>& conflicts() const noexcept { return conflicts_; }
    /// As given, but an object, a layer or a layout of one number is the same one in both.
    [[nodiscard]] const Document& mine() const noexcept { return mine_; }
    [[nodiscard]] const Document& theirs() const noexcept { return theirs_; }

    /// `answers` to the conflicts, in their order; the missing ones are mine.
    [[nodiscard]] std::expected<Document, NativeError> result(std::span<const Keep> answers = {}) const;

private:
    DrawingMerge() = default;

    std::filesystem::path folder_{};
    QJsonObject baseJson_{};
    QJsonObject mineJson_{};
    QJsonObject theirsJson_{};
    Document mine_{};
    Document theirs_{};
    std::vector<MergeConflict> conflicts_{};
};

} // namespace pongocad::io::native
