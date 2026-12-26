#pragma once

// The width of polylines where libdxfrw loses or misplaces it.

#include <string>
#include <string_view>

namespace pongocad::io::dxf {

/// An old POLYLINE has widths for those of its VERTEX records that name none.
/// libdxfrw cannot tell such a vertex from one with the width 0, so here they
/// are moved to the vertices.
[[nodiscard]] std::string widthsAtVertices(const std::string& dxf);

/// AutoCAD drops the widths of a vertex unless both are there, also when one is
/// 0, and all of them when the whole LWPOLYLINE has the width 0.
class VertexWidths {
public:
    /// What has to be written before the group `code` of an LWPOLYLINE, or
    /// before the record after it.
    [[nodiscard]] std::string before(std::string_view code);

private:
    bool hasStart_{false};
};

} // namespace pongocad::io::dxf
