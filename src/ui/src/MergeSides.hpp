#pragma once

#include "CodeColors.hpp"
#include "FileMerge.hpp"

#include <pongocad/core/model/Document.hpp>

#include <QWidget>

#include <array>
#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace pongocad::ui {

class DrawingView;
class LinesView;

/// Two versions of a drawing with their images and underlays.
struct ShownVersions {
    core::model::Document mine{};
    core::model::Document theirs{};
};

/// My version, the result and the other version of a drawing, seen from the same place.
class MergeDrawings final : public QWidget {
public:
    explicit MergeDrawings(QWidget* parent = nullptr);
    void clear();
    void fill(std::shared_ptr<const ShownVersions> versions);
    void setResult(std::shared_ptr<const core::model::Document> result);
    /// Shows what the question is about in colours; goes to it when `go`.
    void showConflict(const io::native::MergeConflict& conflict, bool go);

private:
    void showWhole();
    void follow(const DrawingView& moved);

    std::shared_ptr<const ShownVersions> versions_{};
    std::shared_ptr<const core::model::Document> result_{};
    std::array<DrawingView*, 3> views_{};
    core::model::SpaceId space_{};
    bool whole_{true};
};

/// The same of a text.
class MergeLines final : public QWidget {
public:
    explicit MergeLines(QWidget* parent = nullptr);
    void fill(const std::vector<TextPiece>& pieces, std::span<const Keep> answers, std::optional<CodeLanguage> language);
    void showClash(std::size_t index);

private:
    std::array<LinesView*, 3> views_{};
    std::vector<int> starts_{}; ///< rows at which the clashes begin
};

} // namespace pongocad::ui
