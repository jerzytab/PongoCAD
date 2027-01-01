#pragma once

#include "TextDifference.hpp"

#include <QPlainTextEdit>

namespace pongocad::ui {

/// How the lines of a text have changed, one under the other: those taken out and those put in, with a few around them.
class DifferenceText final : public QPlainTextEdit {
public:
    explicit DifferenceText(QWidget* parent = nullptr);
    void fill(const QStringList& before, const QStringList& now, const std::vector<LineChange>& changes);
};

} // namespace pongocad::ui
