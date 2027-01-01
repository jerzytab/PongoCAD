#pragma once

#include "CodeColors.hpp"
#include "FileDifference.hpp"

#include <QWidget>

#include <optional>
#include <vector>

namespace pongocad::ui {

class LinesView;

/// Two texts beside each other, the one before on the left. What has changed stands at the same height on both sides.
class LinesSides final : public QWidget {
public:
    explicit LinesSides(QWidget* parent = nullptr);
    /// Colours the words of a program of this `language`.
    void fill(const LinesDifference& difference, std::optional<CodeLanguage> language);
    [[nodiscard]] int changeCount() const noexcept { return static_cast<int>(starts_.size()); }
    /// Goes to a change, counted from 0.
    void showChange(int index);

private:
    LinesView* before_;
    LinesView* now_;
    std::vector<int> starts_{}; ///< rows at which the changes begin
};

} // namespace pongocad::ui
