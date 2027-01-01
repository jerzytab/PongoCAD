#pragma once

#include "TerminalScreen.hpp"

#include <QAbstractScrollArea>

#include <optional>

namespace pongocad::ui {

/// A terminal to look at and to type in. What is typed goes out by typed(), and nothing is shown until the program answers.
class TerminalView final : public QAbstractScrollArea {
    Q_OBJECT

public:
    explicit TerminalView(QWidget* parent = nullptr);

    void feed(const QByteArray& bytes);
    void clear(); ///< for another shell
    [[nodiscard]] const TerminalScreen& screen() const noexcept { return screen_; }
    /// All lines, for tests and for copying.
    [[nodiscard]] QString text() const;
    void copy() const;
    void paste();

signals:
    void typed(const QByteArray& bytes);
    void resized(int columns, int rows);

protected:
    bool event(QEvent* event) override;
    bool focusNextPrevChild(bool /*next*/) override { return false; } // Tab is for the shell
    void keyPressEvent(QKeyEvent* event) override;
    void inputMethodEvent(QInputMethodEvent* event) override;
    [[nodiscard]] QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void focusOutEvent(QFocusEvent* event) override;

private:
    /// Of a letter; the line counts from the first one ever, so that it stays when old ones are forgotten.
    struct Place {
        qint64 line{0};
        int column{0};

        auto operator<=>(const Place&) const = default;
    };
    struct Chosen {
        Place from{};
        Place to{}; ///< after the last letter
    };

    void fit();
    void showBar(bool toEnd);
    void paintLine(QPainter& p, int index, double top) const;
    [[nodiscard]] Place placeAt(const QPointF& at) const;
    [[nodiscard]] std::optional<Chosen> chosen() const;
    [[nodiscard]] QString chosenText() const;
    void send(const QByteArray& bytes);

    TerminalScreen screen_;
    double letterWidth_{8.0};
    double lineHeight_{16.0};
    Place pressed_{};
    Place reached_{};
};

} // namespace pongocad::ui
