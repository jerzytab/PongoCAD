#pragma once

#include <microcad/core/geometry/Text.hpp>

#include <QColor>
#include <QObject>
#include <QPointF>
#include <QPointer>

#include <functional>
#include <vector>

class QFrame;
class QTextCharFormat;
class QTextEdit;

namespace microcad::ui {

class TextFormatBar;

/// WTEKST: a text edited where it stands on the drawing, in its own size and
/// font, with the "Formatowanie tekstu" bar over it. Turned texts are edited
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
    void accept();

signals:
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
    [[nodiscard]] QTextCharFormat shown(const core::geometry::TextFormat& format) const;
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
    double scale_{1.0}; ///< pixels per unit in the editor; small texts are shown bigger
    double grabbedWidth_{0.0};
    int grabbedX_{0};
    bool busy_{false};
};

} // namespace microcad::ui
