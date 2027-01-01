#include "TerminalScreen.hpp"

#include <QChar>

#include <utility>

namespace pongocad::ui {

namespace {

constexpr std::size_t kMostPast = 5000;
constexpr std::size_t kMostNumbers = 32;
constexpr int kLargestNumber = 9999;
constexpr int kTab = 8;

/// Takes two columns: writing of East Asia and pictures.
bool isWide(char32_t letter) {
    return (letter >= 0x1100 && letter <= 0x115F) || (letter >= 0x2E80 && letter <= 0xA4CF) || (letter >= 0xAC00 && letter <= 0xD7A3)
        || (letter >= 0xF900 && letter <= 0xFAFF) || (letter >= 0xFE30 && letter <= 0xFE6F) || (letter >= 0xFF00 && letter <= 0xFF60)
        || (letter >= 0x1F300 && letter <= 0x1FAFF) || (letter >= 0x20000 && letter <= 0x3FFFD);
}

bool takesNoPlace(char32_t letter) {
    const auto kind = QChar::category(letter);
    return kind == QChar::Mark_NonSpacing || kind == QChar::Mark_Enclosing || kind == QChar::Other_Format;
}

} // namespace

TerminalScreen::TerminalScreen(int columns, int rows) : columns_{std::max(1, columns)}, rows_{std::max(1, rows)}, bottom_{rows_ - 1} {
    grid_.assign(static_cast<std::size_t>(rows_), emptyLine());
}

TerminalScreen::Line TerminalScreen::emptyLine() const {
    return Line(static_cast<std::size_t>(columns_), Cell{.look = {.back = look_.back}});
}

const TerminalScreen::Line& TerminalScreen::line(int index) const {
    const auto at = static_cast<std::size_t>(index);
    return at < past_.size() ? past_[at] : grid_[at - past_.size()];
}

QString TerminalScreen::text(int index) const {
    QString out;
    for (const auto& cell : line(index)) {
        if (cell.letter != 0) {
            out += QChar::fromUcs4(cell.letter);
        }
    }
    while (out.endsWith(QLatin1Char{' '})) {
        out.chop(1);
    }
    return out;
}

QByteArray TerminalScreen::takeAnswer() { return std::exchange(answer_, {}); }

void TerminalScreen::feed(const QByteArray& bytes) {
    const QString text = decoder_.decode(bytes);
    for (const QChar unit : text) {
        if (unit.isHighSurrogate()) {
            half_ = unit.unicode();
        } else if (unit.isLowSurrogate() && half_ != 0) {
            take(QChar::surrogateToUcs4(std::exchange(half_, u'\0'), unit.unicode()));
        } else {
            take(unit.unicode());
        }
    }
}

void TerminalScreen::resize(int columns, int rows) {
    columns = std::max(1, columns);
    rows = std::max(1, rows);
    if (columns == columns_ && rows == rows_) {
        return;
    }
    // Empty rows below the cursor go first, then those at the top go up.
    const auto fit = [&](std::vector<Line>& grid, int& y, bool keepsPast) {
        while (static_cast<int>(grid.size()) > rows && static_cast<int>(grid.size()) > y + 1) {
            grid.pop_back();
        }
        while (static_cast<int>(grid.size()) > rows) {
            if (keepsPast) {
                past_.push_back(std::move(grid.front()));
            }
            grid.erase(grid.begin());
            --y;
        }
        for (auto& line : grid) {
            line.resize(static_cast<std::size_t>(columns));
        }
        grid.resize(static_cast<std::size_t>(rows), Line(static_cast<std::size_t>(columns)));
    };
    fit(grid_, y_, !whole_);
    if (whole_) {
        fit(kept_, keptY_, true);
    }
    columns_ = columns;
    rows_ = rows;
    x_ = std::min(x_, columns_);
    y_ = std::clamp(y_, 0, rows_ - 1);
    keptX_ = std::min(keptX_, columns_ - 1);
    keptY_ = std::clamp(keptY_, 0, rows_ - 1);
    top_ = 0;
    bottom_ = rows_ - 1;
}

void TerminalScreen::take(char32_t letter) {
    constexpr char32_t kEscape = 0x1B;
    constexpr char32_t kBell = 0x07;
    switch (state_) {
        case State::Text: break;
        case State::Escape: takeEscape(letter); return;
        case State::EscapeMore: state_ = State::Text; return; // the choice of a set of letters
        case State::Control:
            if (letter >= U'0' && letter <= U'9') {
                numbers_.back() = std::min(kLargestNumber, std::max(0, numbers_.back()) * 10 + static_cast<int>(letter - U'0'));
            } else if (letter == U';' || letter == U':') {
                if (numbers_.size() < kMostNumbers) {
                    numbers_.push_back(-1);
                }
            } else if (letter >= 0x3C && letter <= 0x3F) {
                private_ = letter;
            } else if (letter >= 0x40 && letter <= 0x7E) {
                state_ = State::Text;
                control(letter);
            } else if (letter == kEscape) {
                state_ = State::Escape;
            } else if (letter >= 0x20 && letter <= 0x2F) {
                private_ = letter; // none of those with such a sign is known here
            }
            return;
        case State::Words: // a title, a link or the clipboard: nothing of them is used
            state_ = letter == kBell ? State::Text : letter == kEscape ? State::WordsEscape : State::Words;
            return;
        case State::WordsEscape:
            state_ = State::Escape;
            if (letter == U'\\') {
                state_ = State::Text;
            } else {
                takeEscape(letter);
            }
            return;
    }
    switch (letter) {
        case kEscape: state_ = State::Escape; break;
        case U'\r': x_ = 0; break;
        case U'\n':
        case 0x0B:
        case 0x0C: lineDown(); break;
        case U'\b': x_ = std::max(0, std::min(x_, columns_ - 1) - 1); break;
        case U'\t': x_ = std::min(columns_ - 1, (x_ / kTab + 1) * kTab); break;
        default:
            if (letter >= 0x20 && (letter < 0x7F || letter > 0x9F)) {
                put(letter);
            }
    }
}

void TerminalScreen::takeEscape(char32_t letter) {
    state_ = State::Text;
    switch (letter) {
        case U'[':
            state_ = State::Control;
            private_ = 0;
            numbers_.assign(1, -1);
            break;
        case U']':
        case U'P':
        case U'X':
        case U'^':
        case U'_': state_ = State::Words; break;
        case U'(':
        case U')':
        case U'*':
        case U'+':
        case U'#':
        case U'%':
        case U' ': state_ = State::EscapeMore; break;
        case U'7':
            keptX_ = x_;
            keptY_ = y_;
            keptLook_ = look_;
            break;
        case U'8':
            x_ = keptX_;
            y_ = keptY_;
            look_ = keptLook_;
            break;
        case U'D': lineDown(); break;
        case U'E':
            x_ = 0;
            lineDown();
            break;
        case U'M': lineUp(); break;
        case U'c': reset(); break;
        default: break;
    }
}

int TerminalScreen::number(std::size_t index, int usual) const {
    return index < numbers_.size() && numbers_[index] > 0 ? numbers_[index] : usual;
}

void TerminalScreen::control(char32_t last) {
    if (private_ == U'?' && (last == U'h' || last == U'l')) {
        setMode(last == U'h');
        return;
    }
    if (private_ != 0) {
        return;
    }
    const int count = number(0, 1);
    const int x = std::min(x_, columns_ - 1);
    auto& line = row(y_);
    switch (last) {
        case U'A': y_ = std::max(y_ >= top_ ? top_ : 0, y_ - count); break;
        case U'B':
        case U'e': y_ = std::min(y_ <= bottom_ ? bottom_ : rows_ - 1, y_ + count); break;
        case U'C':
        case U'a': x_ = std::min(columns_ - 1, x + count); break;
        case U'D': x_ = std::max(0, x - count); break;
        case U'E':
            x_ = 0;
            y_ = std::min(rows_ - 1, y_ + count);
            break;
        case U'F':
            x_ = 0;
            y_ = std::max(0, y_ - count);
            break;
        case U'G':
        case U'`': x_ = std::min(columns_, count) - 1; break;
        case U'd': y_ = std::min(rows_, count) - 1; break;
        case U'H':
        case U'f':
            y_ = std::min(rows_, count) - 1;
            x_ = std::min(columns_, number(1, 1)) - 1;
            break;
        case U'J': eraseScreen(number(0, 0)); break;
        case U'K': {
            const int what = number(0, 0);
            erase(y_, what == 0 ? x : 0, what == 1 ? x + 1 : columns_);
            break;
        }
        case U'X': erase(y_, x, std::min(columns_, x + count)); break;
        case U'@':
            line.insert(line.begin() + x, static_cast<std::size_t>(std::min(count, columns_ - x)), Cell{.look = {.back = look_.back}});
            line.resize(static_cast<std::size_t>(columns_));
            break;
        case U'P':
            line.erase(line.begin() + x, line.begin() + std::min(columns_, x + count));
            line.resize(static_cast<std::size_t>(columns_), Cell{.look = {.back = look_.back}});
            break;
        case U'L':
            if (y_ >= top_ && y_ <= bottom_) {
                scrollDown(y_, count);
            }
            break;
        case U'M':
            if (y_ >= top_ && y_ <= bottom_) {
                scrollUp(y_, count);
            }
            break;
        case U'S': scrollUp(top_, count); break;
        case U'T': scrollDown(top_, count); break;
        case U'b':
            for (int i = 0; i < std::min(count, columns_ * rows_); ++i) {
                put(last_);
            }
            break;
        case U'm': setLook(); break;
        case U'r': {
            const int top = count - 1;
            const int bottom = std::min(rows_, number(1, rows_)) - 1;
            if (top < bottom) {
                top_ = top;
                bottom_ = bottom;
                x_ = 0;
                y_ = 0;
            }
            break;
        }
        case U's': takeEscape(U'7'); break;
        case U'u': takeEscape(U'8'); break;
        case U'n':
            if (count == 6) {
                answer_ += "\x1b[" + QByteArray::number(y_ + 1) + ';' + QByteArray::number(x + 1) + 'R';
            } else if (count == 5) {
                answer_ += "\x1b[0n";
            }
            break;
        case U'c': answer_ += "\x1b[?1;2c"; break; // a VT100 with colours
        default: break;
    }
}

void TerminalScreen::setMode(bool on) {
    for (const int mode : numbers_) {
        switch (mode) {
            case 1: arrowsForProgram_ = on; break;
            case 7: wraps_ = on; break;
            case 25: cursorShown_ = on; break;
            case 47:
            case 1047:
            case 1049: useWhole(on); break;
            case 2004: marksPasted_ = on; break;
            default: break;
        }
    }
}

void TerminalScreen::useWhole(bool on) {
    if (on == whole_) {
        return;
    }
    whole_ = on;
    if (on) {
        keptX_ = x_;
        keptY_ = y_;
        keptLook_ = look_;
        kept_ = std::exchange(grid_, std::vector<Line>(static_cast<std::size_t>(rows_), emptyLine()));
    } else {
        grid_ = std::move(kept_);
        kept_.clear();
        x_ = keptX_;
        y_ = keptY_;
        look_ = keptLook_;
    }
    top_ = 0;
    bottom_ = rows_ - 1;
}

void TerminalScreen::reset() {
    useWhole(false);
    look_ = {};
    grid_.assign(static_cast<std::size_t>(rows_), emptyLine());
    x_ = 0;
    y_ = 0;
    keptX_ = 0;
    keptY_ = 0;
    top_ = 0;
    bottom_ = rows_ - 1;
    cursorShown_ = true;
    arrowsForProgram_ = false;
    marksPasted_ = false;
    wraps_ = true;
}

void TerminalScreen::put(char32_t letter) {
    if (takesNoPlace(letter)) {
        return;
    }
    const int wide = isWide(letter) && columns_ > 1 ? 2 : 1;
    if (x_ + wide > columns_) {
        if (wraps_) {
            x_ = 0;
            lineDown();
        } else {
            x_ = columns_ - wide;
        }
    }
    auto& line = row(y_);
    line[static_cast<std::size_t>(x_)] = {letter, look_};
    if (wide == 2) {
        line[static_cast<std::size_t>(x_) + 1] = {0, look_};
    }
    x_ += wide;
    last_ = letter;
}

void TerminalScreen::lineDown() {
    if (y_ == bottom_) {
        scrollUp(top_, 1);
    } else if (y_ < rows_ - 1) {
        ++y_;
    }
}

void TerminalScreen::lineUp() {
    if (y_ == top_) {
        scrollDown(top_, 1);
    } else if (y_ > 0) {
        --y_;
    }
}

void TerminalScreen::scrollUp(int first, int count) {
    for (int i = std::min(count, bottom_ - first + 1); i > 0; --i) {
        if (first == 0 && !whole_) {
            past_.push_back(std::move(grid_.front()));
            if (past_.size() > kMostPast) {
                past_.pop_front();
                ++forgotten_;
            }
        }
        grid_.erase(grid_.begin() + first);
        grid_.insert(grid_.begin() + bottom_, emptyLine());
    }
}

void TerminalScreen::scrollDown(int first, int count) {
    for (int i = std::min(count, bottom_ - first + 1); i > 0; --i) {
        grid_.erase(grid_.begin() + bottom_);
        grid_.insert(grid_.begin() + first, emptyLine());
    }
}

void TerminalScreen::erase(int y, int from, int to) {
    auto& line = row(y);
    std::fill(line.begin() + from, line.begin() + to, Cell{.look = {.back = look_.back}});
}

void TerminalScreen::eraseScreen(int what) {
    const int x = std::min(x_, columns_ - 1);
    if (what == 3) {
        forgotten_ += static_cast<qint64>(past_.size());
        past_.clear();
        return;
    }
    if (what == 0) {
        erase(y_, x, columns_);
    } else if (what == 1) {
        erase(y_, 0, x + 1);
    }
    const int from = what == 0 ? y_ + 1 : 0;
    const int to = what == 1 ? y_ : rows_;
    for (int y = from; y < to; ++y) {
        erase(y, 0, columns_);
    }
}

void TerminalScreen::setLook() {
    for (std::size_t i = 0; i < numbers_.size(); ++i) {
        const int what = std::max(0, numbers_[i]);
        const auto longColor = [&]() -> int { // 5;n or 2;r;g;b
            const int kind = number(i + 1, 0);
            const auto part = [&](std::size_t at) { return std::min(255, number(i + at, 0)); };
            if (kind == 5) {
                const int out = part(2);
                i += 2;
                return out;
            }
            if (kind == 2) {
                const int out = kRgb | (part(2) << 16) | (part(3) << 8) | part(4);
                i += 4;
                return out;
            }
            return -1;
        };
        if (what >= 30 && what <= 37) {
            look_.ink = what - 30;
        } else if (what >= 40 && what <= 47) {
            look_.back = what - 40;
        } else if (what >= 90 && what <= 97) {
            look_.ink = what - 90 + 8;
        } else if (what >= 100 && what <= 107) {
            look_.back = what - 100 + 8;
        } else {
            switch (what) {
                case 0: look_ = {}; break;
                case 1: look_.bold = true; break;
                case 2: look_.faint = true; break;
                case 3: look_.italic = true; break;
                case 4: look_.underlined = true; break;
                case 7: look_.inverse = true; break;
                case 22:
                    look_.bold = false;
                    look_.faint = false;
                    break;
                case 23: look_.italic = false; break;
                case 24: look_.underlined = false; break;
                case 27: look_.inverse = false; break;
                case 38: look_.ink = longColor(); break;
                case 39: look_.ink = -1; break;
                case 48: look_.back = longColor(); break;
                case 49: look_.back = -1; break;
                default: break;
            }
        }
    }
}

} // namespace pongocad::ui
