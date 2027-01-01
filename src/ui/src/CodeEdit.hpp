#pragma once

#include "CodeColors.hpp"

#include <QPlainTextEdit>

namespace pongocad::ui {

/// The text of a program: colours, numbers of lines, brackets that go together, and the line of an error.
class CodeEdit final : public QPlainTextEdit {
    Q_OBJECT

public:
    /// Keys that would otherwise go to the drawing.
    enum class Wish { New, Open, Save, SaveAs, Close, Run, Find, FindNext, FindPrevious, Leave };
    Q_ENUM(Wish)

    explicit CodeEdit(CodeLanguage language, QWidget* parent = nullptr);

    [[nodiscard]] CodeLanguage language() const noexcept { return colors_->language(); }
    void setLanguage(CodeLanguage language) { colors_->setLanguage(language); }

    /// From 1; 0 takes the mark away. Goes there too.
    void markError(int line);
    [[nodiscard]] int errorLine() const noexcept { return errorLine_; }
    void toggleComment();

signals:
    void wished(pongocad::ui::CodeEdit::Wish wish);

protected:
    bool event(QEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

private:
    void fitMargin();
    void paintNumbers();
    void markLines();
    void newLine();
    /// Of the chosen lines; of the cursor when nothing is chosen.
    void indentLines(bool more);
    template <typename Change>
    void eachChosenLine(Change change);

    CodeColors* colors_;
    QWidget* numbers_;
    int errorLine_{0};
};

} // namespace pongocad::ui
