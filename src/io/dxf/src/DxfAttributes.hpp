#pragma once

// Block attributes, which libdxfrw does not know. It takes them for texts: a
// file is changed before it is read and after it is written, and the tag,
// question and value travel together as the content of a TEXT. So libdxfrw
// still converts code pages and numbers objects.

#include <optional>
#include <string>
#include <string_view>

namespace microcad::io::dxf {

struct PackedAttribute {
    enum class Kind {
        Definition, ///< ATTDEF, in a block
        Value,      ///< ATTRIB, after its INSERT
        End,        ///< SEQEND, after the last value
    };
    Kind kind{Kind::Definition};
    std::string tag{};
    std::string prompt{};
    std::string value{}; ///< the default one in a definition
    bool hidden{false};
    bool constant{false};
};

[[nodiscard]] std::string packAttribute(const PackedAttribute& attribute);
/// nullopt for ordinary texts.
[[nodiscard]] std::optional<PackedAttribute> unpackAttribute(std::string_view text);

/// ATTDEF and ATTRIB of an ASCII DXF as packed TEXTs.
[[nodiscard]] std::string attributesAsTexts(const std::string& dxf);
/// The other way, for a file written by libdxfrw.
[[nodiscard]] std::string textsAsAttributes(const std::string& dxf);

} // namespace microcad::io::dxf
