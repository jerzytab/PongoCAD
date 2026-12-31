#pragma once

#include <pongocad/core/model/Document.hpp>
#include <pongocad/lisp/Drawing.hpp>

#include <expected>
#include <optional>
#include <string>

// Objects of the drawing as AutoLISP sees them, in the codes of DXF.

namespace pongocad::ui {

/// Without regard to capitals, as programs in AutoLISP expect; null when there is none.
[[nodiscard]] const core::model::Layer* layerNamed(const core::model::Document& document, const std::string& name) noexcept;

/// Without the names that programs know the object by (-1 and 5).
[[nodiscard]] lisp::Record recordOf(const core::model::Document& document, const core::model::Entity& entity);

/// Puts what the record says into the object; what it leaves out stays. False: it cannot be so. A text is the reason, when
/// PongoCAD has no such thing.
[[nodiscard]] std::expected<bool, std::string> applyRecord(const core::model::Document& document, const lisp::Record& record, core::model::Entity& entity);

/// A new object, by its kind (0), on the current layer unless told otherwise.
[[nodiscard]] std::expected<std::optional<core::model::Entity>, std::string> objectFrom(const core::model::Document& document, const lisp::Record& record);

[[nodiscard]] lisp::Record recordOf(const core::model::Document& document, const core::model::Layer& layer);
[[nodiscard]] std::expected<bool, std::string> applyRecord(const core::model::Document& document, const lisp::Record& record, core::model::Layer& layer);

/// One attribute of an insert: `text` shows its value, `tag` is its name.
[[nodiscard]] lisp::Record attributeRecord(const core::model::Document& document, const core::model::Entity& text, const std::string& tag);

[[nodiscard]] std::optional<lisp::Record> tableEntry(const core::model::Document& document, lisp::Table table, const std::string& name);
[[nodiscard]] std::vector<std::string> tableNames(const core::model::Document& document, lisp::Table table);

} // namespace pongocad::ui
