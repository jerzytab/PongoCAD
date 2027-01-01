#pragma once

#include "CodeColors.hpp"

#include <QColor>
#include <QPlainTextEdit>
#include <QString>

#include <memory>
#include <optional>
#include <span>
#include <vector>

namespace pongocad::ui {

/// A row of one side: a line, or nothing beside a line of the other side.
struct LinesRow {
    QString text{};
    static constexpr int kNoNumber = -1; ///< a line with its number not told
    int number{0}; ///< from 1; 0 without a line
    bool changed{false};
};

/// One of the texts that stand beside each other, with the numbers of its lines. Only to be read.
class LinesView final : public QPlainTextEdit {
public:
    LinesView(const char* name, QColor changed, QWidget* parent);

    /// Colours the words of a program of this `language`.
    void fill(const std::vector<LinesRow>& rows, std::optional<CodeLanguage> language);
    void showRow(int row);

protected:
    void resizeEvent(QResizeEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void fitMargin();
    void paintNumbers();

    QColor changed_;
    QWidget* numbers_;
    std::vector<int> rows_{};
    std::unique_ptr<CodeColors> colors_{};
};

/// Scrolls all of them with the one that is scrolled, each as far as it goes.
void scrollTogether(std::span<LinesView* const> views);

} // namespace pongocad::ui
