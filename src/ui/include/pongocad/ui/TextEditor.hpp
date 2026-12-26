#pragma once

#include <pongocad/core/geometry/Text.hpp>

#include <QColor>
#include <QObject>
#include <QPointF>
#include <QPointer>

#include <functional>
#include <optional>
#include <vector>

class QFrame;
class QTextBlock;
class QTextBlockFormat;
class QTextCharFormat;
class QTextCursor;
class QTextEdit;

namespace pongocad::ui {

class TextFormatBar;

/// MTEXT: a text edited where it stands on the drawing, in its own size and
/// font, with the "Text Formatting" bar over it. Turned texts are edited
/// level. Lives over a widget that shows the drawing.
class TextEditor final : public QObject {
    Q_OBJECT

public:
    struct Look {
        QColor letters{Qt::white}; ///< of parts without a colour of their own
        QColor background{Qt::black};
        /// A colour as the drawing shows it.
        std::function<QColor(const core::geometry::Rgb&)> toColor{};
        /// A place of the drawing on the canvas.
        std::function<QPointF(const core::geometry::Vec2&)> toCanvas{};
    };

    TextEditor(core::geometry::Text text, std::vector<core::geometry::TextStyle> styles, Look look, QWidget* canvas);
    ~TextEditor() override;

    /// Shows the editor, or follows the view after it changed.
    void place(double pixelsPerUnit);
    void hide(); ///< until place()
    void focus();
    /// Off the screen at once; to be deleted later.
    void close();

    /// The text as it is now; its place does not change.
    [[nodiscard]] core::geometry::Text text() const;
    [[nodiscard]] bool isChanged() const;
    [[nodiscard]] QTextEdit* edit() const noexcept { return edit_; }
    [[nodiscard]] QWidget* bar() const noexcept;

    /// Changes the selected letters, or those to be typed.
    void changeFormat(const std::function<void(core::geometry::TextFormat&)>& change);
    /// Changes the paragraphs of the selection or of the cursor.
    void changeParagraphs(const std::function<void(core::geometry::ParagraphFormat&)>& change);
    /// Makes the selected letters ("1/2", "1#2", "0^1"), or those before the
    /// cursor, one fraction; a fraction becomes letters again.
    void toggleFraction();
    /// In place of the selection, one letter for the cursor.
    void insertField(const core::geometry::TextField& field, const std::string& letters);
    void accept();

signals:
    /// A new one, or the one that is selected.
    void fieldRequested(const core::geometry::TextField& field);
    void accepted();
    void cancelled();

private:
    bool eventFilter(QObject* watched, QEvent* event) override;
    bool handleKey(int key, Qt::KeyboardModifiers modifiers);
    void cancel();
    void load();
    /// Formats again every letter: the size on the screen or the style changed.
    void refresh();
    void arrange();
    void showState();
    void changeCase(bool upper);
    void chooseSide(core::geometry::TextSide side);
    void choosePlace(core::geometry::TextAlignH alignH, core::geometry::TextAlignV alignV);
    /// Letters typed after a fraction are not a part of it.
    void leaveFraction();
    void applyBrush();
    void insertFraction(QTextCursor& cursor, const QString& letters, core::geometry::TextFormat format) const;
    [[nodiscard]] core::geometry::ParagraphFormat paragraphAt(const QTextBlock& block) const;
    [[nodiscard]] QTextCharFormat shown(const core::geometry::TextFormat& format) const;
    [[nodiscard]] QTextCharFormat shownField(
        const QString& letters, core::geometry::TextFormat format, core::geometry::TextField field
    ) const;
    /// The same letter, fraction or field in another format.
    [[nodiscard]] QTextCharFormat shownLike(const QTextCharFormat& old, core::geometry::TextFormat format) const;
    /// The field written at a place of the document.
    [[nodiscard]] std::optional<core::geometry::TextField> fieldAt(int place) const;
    void requestField();
    bool openField(const QPoint& at); ///< in the editor; false when there is none
    /// At the cursor or where the selection begins.
    [[nodiscard]] core::geometry::TextFormat shownFormat() const;
    [[nodiscard]] core::geometry::TextFormat formatAt(const QTextCharFormat& format) const;

    core::geometry::Text text_; ///< the content and the runs are in the document of edit_
    core::geometry::Text before_{}; ///< as opened
    std::vector<core::geometry::TextStyle> styles_;
    Look look_;
    QPointer<QWidget> canvas_;
    QPointer<QFrame> box_;
    QTextEdit* edit_{nullptr};
    QWidget* handle_{nullptr}; ///< at the right side: the width of the column
    QPointer<TextFormatBar> bar_;
    core::geometry::Vec2 grabbedPosition_{};
    std::optional<core::geometry::TextFormat> brush_{}; ///< to be given to the next selection
    double scale_{1.0}; ///< pixels per unit in the editor; small texts are shown bigger
    double grabbedWidth_{0.0};
    int grabbedX_{0};
    bool busy_{false};
};

} // namespace pongocad::ui
