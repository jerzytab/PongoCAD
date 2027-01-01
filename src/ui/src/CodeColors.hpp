#pragma once

#include <QSet>
#include <QString>
#include <QSyntaxHighlighter>

#include <functional>

class QTextBlock;

namespace pongocad::ui {

enum class CodeLanguage { Lisp, Python };

[[nodiscard]] bool isScriptFile(const QString& path);
[[nodiscard]] CodeLanguage codeLanguageOf(const QString& path);

/// What a piece of a program is.
enum class CodePart { Plain, Word, Number, Text, Comment, Bracket };

/// Goes through a line of a program, whose state is that of the end of the line before (0 at the beginning); gives the
/// state of its end. A text or a comment may go on for many lines.
int readCodeLine(const QString& line, int state, CodeLanguage language, const std::function<void(qsizetype from, qsizetype length, CodePart part)>& found);

class CodeColors final : public QSyntaxHighlighter {
    Q_OBJECT

public:
    CodeColors(QTextDocument* document, CodeLanguage language);

    [[nodiscard]] CodeLanguage language() const noexcept { return language_; }
    void setLanguage(CodeLanguage language);

protected:
    void highlightBlock(const QString& line) override;

private:
    [[nodiscard]] QTextCharFormat formatOf(const QString& word, const QString& before) const;

    CodeLanguage language_;
};

/// The bracket that goes with the one at this place of the document, or -1.
[[nodiscard]] int matchingBracket(const QTextDocument& document, int place, CodeLanguage language);

/// How far a new line after this place is to begin.
[[nodiscard]] int indentAfter(const QTextDocument& document, int place, CodeLanguage language);

} // namespace pongocad::ui
