#pragma once

#include <QByteArray>
#include <QString>
#include <QStringDecoder>

#include <algorithm>
#include <cstdint>
#include <deque>
#include <vector>

namespace pongocad::ui {

/// What a program in a terminal has written, as it stands on the screen. Understands the part of the codes of xterm that
/// shells and programs like git and less use. Codes that would reach outside of the screen, such as the clipboard, do nothing.
class TerminalScreen {
public:
    /// -1 is the usual one, up to 255 a number of xterm, and above kRgb a colour itself.
    static constexpr int kRgb = 0x1000000;
    struct Look {
        int ink{-1};
        int back{-1};
        bool bold{false};
        bool faint{false};
        bool italic{false};
        bool underlined{false};
        bool inverse{false};

        bool operator==(const Look&) const = default;
    };
    struct Cell {
        char32_t letter{U' '}; ///< 0: the second half of a wide one before it
        Look look{};
    };
    using Line = std::vector<Cell>;

    TerminalScreen(int columns, int rows);

    void feed(const QByteArray& bytes);
    void resize(int columns, int rows);
    /// What has to go back to the program, e.g. where the cursor is.
    [[nodiscard]] QByteArray takeAnswer();

    [[nodiscard]] int columns() const noexcept { return columns_; }
    [[nodiscard]] int rows() const noexcept { return rows_; }
    /// With those that have gone up out of the screen.
    [[nodiscard]] int lineCount() const noexcept { return static_cast<int>(past_.size()) + rows_; }
    [[nodiscard]] const Line& line(int index) const;
    /// How many lines have been forgotten since the beginning: indices have moved by that.
    [[nodiscard]] qint64 forgotten() const noexcept { return forgotten_; }
    [[nodiscard]] QString text(int index) const; ///< without the spaces at its end

    [[nodiscard]] int cursorColumn() const noexcept { return std::min(x_, columns_ - 1); }
    [[nodiscard]] int cursorLine() const noexcept { return static_cast<int>(past_.size()) + y_; }
    [[nodiscard]] bool cursorShown() const noexcept { return cursorShown_; }
    [[nodiscard]] bool arrowsForProgram() const noexcept { return arrowsForProgram_; }
    [[nodiscard]] bool marksPasted() const noexcept { return marksPasted_; }
    /// A program like less has the whole screen, and nothing goes up out of it.
    [[nodiscard]] bool isWhole() const noexcept { return whole_; }

private:
    enum class State : std::uint8_t { Text, Escape, EscapeMore, Control, Words, WordsEscape };

    void take(char32_t letter);
    void takeEscape(char32_t letter);
    void control(char32_t last);
    void put(char32_t letter);
    void lineDown();
    void lineUp();
    void scrollUp(int first, int count);
    void scrollDown(int first, int count);
    void erase(int row, int from, int to);
    void eraseScreen(int what);
    void setLook();
    void setMode(bool on);
    void useWhole(bool on);
    void reset();
    [[nodiscard]] int number(std::size_t index, int usual) const;
    [[nodiscard]] Line emptyLine() const;
    [[nodiscard]] Line& row(int y) { return grid_[static_cast<std::size_t>(y)]; }

    int columns_;
    int rows_;
    std::deque<Line> past_{};
    std::vector<Line> grid_{};
    std::vector<Line> kept_{}; ///< the usual screen, while a program has the whole one
    qint64 forgotten_{0};
    int x_{0}; ///< columns_ after the last column has been written: the next letter goes below
    int y_{0};
    int keptX_{0};
    int keptY_{0};
    int top_{0}; ///< of the part that scrolls
    int bottom_;
    Look look_{};
    Look keptLook_{};
    bool cursorShown_{true};
    bool arrowsForProgram_{false};
    bool marksPasted_{false};
    bool whole_{false};
    bool wraps_{true};
    State state_{State::Text};
    char32_t private_{0};
    std::vector<int> numbers_{};
    char32_t last_{U' '};
    QByteArray answer_{};
    QStringDecoder decoder_{QStringDecoder::Utf8};
    char16_t half_{0}; ///< of a letter made of two
};

} // namespace pongocad::ui
