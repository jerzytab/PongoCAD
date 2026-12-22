#include <microcad/core/geometry/TableFormula.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <limits>
#include <system_error>
#include <vector>

namespace microcad::core::geometry {

namespace {

constexpr std::string_view kGone = "#ADR!";

bool isDigit(char c) noexcept { return c >= '0' && c <= '9'; }
/// Bytes of letters outside ASCII count too: "ŚREDNIA".
bool isLetter(char c) noexcept {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || static_cast<unsigned char>(c) >= 0x80;
}

struct ParsedRef {
    CellRef cell;
    std::size_t length{0};
};

/// "B12" at the start of `s`, not followed by more of a word.
std::optional<ParsedRef> referenceAt(std::string_view s) {
    std::size_t at = 0;
    std::size_t column = 0;
    constexpr std::size_t kMostLetters = 3;
    constexpr std::size_t kMostDigits = 6;
    while (at < s.size() && at <= kMostLetters && ((s[at] >= 'A' && s[at] <= 'Z') || (s[at] >= 'a' && s[at] <= 'z'))) {
        column = column * 26 + static_cast<std::size_t>((s[at] & ~0x20) - 'A' + 1);
        ++at;
    }
    const std::size_t letters = at;
    std::size_t row = 0;
    while (at < s.size() && isDigit(s[at]) && at - letters <= kMostDigits) {
        row = row * 10 + static_cast<std::size_t>(s[at] - '0');
        ++at;
    }
    if (letters == 0 || letters > kMostLetters || at == letters || at - letters > kMostDigits || row == 0
        || (at < s.size() && (isLetter(s[at]) || isDigit(s[at])))) {
        return std::nullopt;
    }
    return ParsedRef{{row - 1, column - 1}, at};
}

class Parser {
public:
    Parser(std::string_view text, const std::function<CellValue(CellRef)>& cell) : text_{text}, cell_{cell} {}

    std::optional<double> whole() {
        const double value = sum();
        skipSpaces();
        return !failed_ && at_ == text_.size() && std::isfinite(value) ? std::optional{value} : std::nullopt;
    }

private:
    double fail() {
        failed_ = true;
        at_ = text_.size();
        return 0.0;
    }
    void skipSpaces() {
        while (at_ < text_.size() && text_[at_] == ' ') {
            ++at_;
        }
    }
    bool take(char c) {
        skipSpaces();
        if (at_ < text_.size() && text_[at_] == c) {
            ++at_;
            return true;
        }
        return false;
    }

    double sum() {
        double value = product();
        while (!failed_) {
            if (take('+')) {
                value += product();
            } else if (take('-')) {
                value -= product();
            } else {
                break;
            }
        }
        return value;
    }

    double product() {
        double value = signedPower();
        while (!failed_) {
            if (take('*')) {
                value *= signedPower();
            } else if (take('/')) {
                const double by = signedPower();
                if (by == 0.0) {
                    return fail();
                }
                value /= by;
            } else {
                break;
            }
        }
        return value;
    }

    double signedPower() {
        // Brackets and signs nest here; a cell must not use up the stack.
        constexpr int kDeepest = 50;
        if (++depth_ > kDeepest) {
            return fail();
        }
        double value = 0.0;
        if (take('-')) {
            value = -signedPower();
        } else if (take('+')) {
            value = signedPower();
        } else {
            value = operand();
            if (take('^')) {
                value = std::pow(value, signedPower());
            }
        }
        --depth_;
        return value;
    }

    double operand() {
        if (take('(')) {
            const double value = sum();
            return take(')') ? value : fail();
        }
        skipSpaces();
        if (at_ >= text_.size()) {
            return fail();
        }
        if (isDigit(text_[at_])) {
            return number();
        }
        if (const auto ref = referenceAt(text_.substr(at_))) {
            at_ += ref->length;
            const auto found = cell_(ref->cell);
            return found.kind == CellValue::Kind::Text || found.kind == CellValue::Kind::Error ? fail() : found.number;
        }
        return function();
    }

    double number() {
        const std::size_t begin = at_;
        while (at_ < text_.size() && isDigit(text_[at_])) {
            ++at_;
        }
        if (at_ + 1 < text_.size() && (text_[at_] == '.' || text_[at_] == ',') && isDigit(text_[at_ + 1])) {
            ++at_;
            while (at_ < text_.size() && isDigit(text_[at_])) {
                ++at_;
            }
        }
        const auto value = numberIn(text_.substr(begin, at_ - begin));
        return value ? *value : fail();
    }

    double function() {
        std::string name;
        while (at_ < text_.size() && isLetter(text_[at_])) {
            const char c = text_[at_++];
            name += c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c;
        }
        if (const auto small = name.find("ś"); small != std::string::npos) {
            name.replace(small, std::string_view{"ś"}.size(), "Ś");
        }
        enum class Kind { Sum, Average, Count, Least, Most };
        struct Known {
            std::string_view name;
            Kind kind;
        };
        constexpr std::array kKnown{
            Known{"SUMA", Kind::Sum},          Known{"SUM", Kind::Sum},     Known{"ŚREDNIA", Kind::Average},
            Known{"AVERAGE", Kind::Average},   Known{"LICZBA", Kind::Count}, Known{"COUNT", Kind::Count},
            Known{"MIN", Kind::Least},         Known{"MAX", Kind::Most},
        };
        const auto known = std::ranges::find(kKnown, name, &Known::name);
        if (known == kKnown.end() || !take('(')) {
            return fail();
        }
        double total = 0.0;
        double least = std::numeric_limits<double>::infinity();
        double most = -least;
        double count = 0.0;
        const auto add = [&](double v) {
            total += v;
            least = std::min(least, v);
            most = std::max(most, v);
            ++count;
        };
        do {
            argument(add);
        } while (!failed_ && (take(';') || take(',')));
        if (failed_ || !take(')')) {
            return fail();
        }
        if (known->kind == Kind::Sum || known->kind == Kind::Count) {
            return known->kind == Kind::Sum ? total : count;
        }
        if (count == 0.0) {
            return fail();
        }
        return known->kind == Kind::Average ? total / count : known->kind == Kind::Least ? least : most;
    }

    /// A range, whose empty cells and texts do not count, or an expression.
    template <typename Add>
    void argument(Add add) {
        skipSpaces();
        const auto from = referenceAt(text_.substr(at_));
        const std::size_t after = from ? at_ + from->length : 0;
        const bool single = from && (after >= text_.size() || text_[after] == ';' || text_[after] == ',' || text_[after] == ')');
        if (!from || (!single && text_[after] != ':')) {
            const double value = sum();
            if (!failed_) {
                add(value);
            }
            return;
        }
        auto to = *from;
        at_ = after;
        if (!single) {
            ++at_;
            const auto end = referenceAt(text_.substr(at_));
            if (!end) {
                fail();
                return;
            }
            at_ += end->length;
            to = *end;
        }
        const auto [top, bottom] = std::minmax(from->cell.row, to.cell.row);
        const auto [left, right] = std::minmax(from->cell.column, to.cell.column);
        constexpr std::size_t kMostCells = 200'000;
        if (bottom - top + 1 > kMostCells / (right - left + 1)) {
            fail();
            return;
        }
        for (std::size_t row = top; row <= bottom; ++row) {
            for (std::size_t column = left; column <= right; ++column) {
                const auto found = cell_({row, column});
                if (found.kind == CellValue::Kind::Error) {
                    fail();
                    return;
                }
                if (found.kind == CellValue::Kind::Number) {
                    add(found.number);
                }
            }
        }
    }

    std::string_view text_;
    const std::function<CellValue(CellRef)>& cell_;
    std::size_t at_{0};
    int depth_{0};
    bool failed_{false};
};

} // namespace

std::string columnName(std::size_t column) {
    std::string out;
    for (std::size_t rest = column + 1; rest > 0; rest = (rest - 1) / 26) {
        out.insert(out.begin(), static_cast<char>('A' + (rest - 1) % 26));
    }
    return out;
}

bool isFormula(std::string_view text) noexcept {
    return text.size() > 1 && text.front() == '=';
}

std::optional<double> numberIn(std::string_view text) noexcept {
    const auto first = text.find_first_not_of(" \n");
    if (first == std::string_view::npos) {
        return std::nullopt;
    }
    text = text.substr(first, text.find_last_not_of(" \n") - first + 1);
    std::array<char, 64> plain{};
    if (text.size() > plain.size() || !(isDigit(text.back()) && (isDigit(text.front()) || text.front() == '-'))) {
        return std::nullopt;
    }
    std::ranges::replace_copy(text, plain.begin(), ',', '.');
    double value = 0.0;
    const auto* end = plain.data() + text.size();
    const auto read = std::from_chars(plain.data(), end, value, std::chars_format::fixed);
    return read.ec == std::errc{} && read.ptr == end ? std::optional{value} : std::nullopt;
}

std::optional<double> evaluateFormula(std::string_view formula, const std::function<CellValue(CellRef)>& cell) {
    return isFormula(formula) ? Parser{formula.substr(1), cell}.whole() : std::nullopt;
}

std::string withMovedReferences(std::string_view formula, bool rows, std::size_t at, bool inserted) {
    struct Found {
        std::size_t begin;
        ParsedRef ref;
    };
    std::vector<Found> found;
    for (std::size_t i = 1; i < formula.size();) {
        if (!isLetter(formula[i])) {
            ++i;
            continue;
        }
        if (const auto ref = referenceAt(formula.substr(i))) {
            found.push_back({i, *ref});
            i += ref->length;
        } else {
            while (i < formula.size() && (isLetter(formula[i]) || isDigit(formula[i]))) {
                ++i;
            }
        }
    }
    const auto partOf = [rows](CellRef& cell) -> std::size_t& { return rows ? cell.row : cell.column; };
    std::string out;
    std::size_t copied = 0;
    for (std::size_t i = 0; i < found.size(); ++i) {
        auto cell = found[i].ref.cell;
        auto& index = partOf(cell);
        const std::size_t end = found[i].begin + found[i].ref.length;
        const bool startsRange = i + 1 < found.size() && formula[end] == ':' && found[i + 1].begin == end + 1;
        const bool endsRange = i > 0 && found[i].begin > 0 && formula[found[i].begin - 1] == ':';
        bool gone = false;
        if (inserted) {
            index += index >= at ? 1 : 0;
        } else if (index == at) {
            // A range gets shorter; only one that was all there is gone.
            auto other = startsRange ? found[i + 1].ref.cell : endsRange ? found[i - 1].ref.cell : cell;
            const auto opposite = partOf(other);
            gone = (!startsRange && !endsRange) || opposite == at;
            index -= !gone && opposite < at ? 1 : 0;
        } else {
            index -= index > at ? 1 : 0;
        }
        out += formula.substr(copied, found[i].begin - copied);
        out += gone ? std::string{kGone} : columnName(cell.column) + std::to_string(cell.row + 1);
        copied = end;
    }
    out += formula.substr(copied);
    return out;
}

} // namespace microcad::core::geometry
