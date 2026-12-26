#pragma once

#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::model {

// External references (EXTERNALREFERENCES): a block whose contents are the model of
// another drawing. The contents bring their own styles and nested blocks,
// which stay out of the tables of the drawing. Their layers are in its table,
// as "mapa|DROGI", so that they can be switched off, and keep what is set for
// them there. Layer "0" is that of the insert, as in any block.

[[nodiscard]] inline bool isReference(const BlockDefinition& block) noexcept {
    return !block.traits.file.empty();
}

/// Whether the layer comes from a reference of the drawing.
[[nodiscard]] bool isReferenceLayer(const Document& document, std::string_view layerName) noexcept;
[[nodiscard]] bool isReferenceLayer(const Document& document, LayerId id) noexcept;

/// Makes the block `name` show the model of `source`, in every insert it has.
/// False, with nothing changed, when that would be too large.
bool putReference(Document& host, const Document& source, const std::string& name, const std::string& file);

/// The same when the file cannot be read: the block shows a text about it.
void putMissingReference(Document& host, const std::string& name, const std::string& file);

/// The drawing with its references made into blocks of its own, for files
/// that go elsewhere: "mapa|DROGI" becomes "mapa$0$DROGI", as in AutoCAD.
/// Those of .dwg files stay references, without contents: programs that open
/// such files read them again.
/// Nothing for a drawing without references.
[[nodiscard]] std::optional<Document> withOwnReferences(const Document& document);

/// The tables of the drawing when one of its references is a block of its own.
struct OwnReference {
    std::vector<Layer> layers;
    std::vector<BlockPtr> blocks;
};
/// XBIND. Nothing when there is no such reference or its file could not be read.
[[nodiscard]] std::optional<OwnReference> withOwnReference(const Document& document, std::string_view name);

} // namespace pongocad::core::model
