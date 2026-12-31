#include "Reader.hpp"

#include <pongocad/lisp/Interpreter.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "Utf8.hpp"

namespace pongocad::lisp {

namespace {

constexpr int kDeepest = 400;

bool isSpace(char c) noexcept {
    return c == ' ' || (c >= '\t' && c <= '\r') || c == '\x1a'; // old editors end a file with the last one
}

bool endsAtom(char c) noexcept {
    return isSpace(c) || c == '(' || c == ')' || c == '\'' || c == '"' || c == ';';
}

[[noreturn]] void malformed(const char* message, int line) {
    throw Failure{.kind = Failure::Kind::Syntax, .message = message, .line = line};
}

int digitOf(char c, int base) noexcept {
    const int value = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : base;
    return value < base ? value : -1;
}

} // namespace

std::optional<Value> numberOf(std::string_view text) {
    if (text.starts_with('+')) {
        text.remove_prefix(1);
        if (text.starts_with('-')) {
            return std::nullopt;
        }
    }
    const auto digits = text.starts_with('-') ? text.substr(1) : text;
    if (digits.empty() || !(digitOf(digits[0], 10) >= 0 || (digits[0] == '.' && digits.size() > 1 && digitOf(digits[1], 10) >= 0))) {
        return std::nullopt; // also "inf" and "nan"
    }
    const auto* end = text.data() + text.size();
    if (digits.find_first_not_of("0123456789") == std::string_view::npos) {
        std::int32_t whole = 0;
        if (const auto read = std::from_chars(text.data(), end, whole); read.ec == std::errc{} && read.ptr == end) {
            return Value{whole};
        }
    }
    double real = 0.0;
    const auto read = std::from_chars(text.data(), end, real);
    if (read.ec != std::errc{} || read.ptr != end || !std::isfinite(real)) {
        return std::nullopt;
    }
    return Value{real};
}

char Reader::take() {
    const char c = source_[at_++];
    if (c == '\n') {
        ++line_;
    }
    return c;
}

void Reader::skipSpace() {
    while (at_ < source_.size()) {
        const auto rest = source_.substr(at_);
        if (rest.starts_with(";|")) {
            comment_ = {};
            const auto end = rest.find("|;", 2);
            const auto length = end == std::string_view::npos ? rest.size() : end + 2;
            line_ += static_cast<int>(std::ranges::count(rest.substr(0, length), '\n'));
            at_ += length;
        } else if (rest.front() == ';') {
            const auto length = std::min(rest.find('\n'), rest.size());
            comment_ = rest.substr(0, length);
            at_ += length;
        } else if (isSpace(rest.front())) {
            (void)take();
        } else {
            return;
        }
    }
}

std::string_view Reader::commentBefore() {
    comment_ = {};
    skipSpace();
    auto out = comment_;
    while (!out.empty() && (out.front() == ';' || isSpace(out.front()))) {
        out.remove_prefix(1);
    }
    while (!out.empty() && isSpace(out.back())) {
        out.remove_suffix(1);
    }
    return out;
}

std::optional<Value> Reader::next() {
    skipSpace();
    if (at_ >= source_.size()) {
        return std::nullopt;
    }
    return expression(0);
}

Value Reader::expression(int depth) {
    const int line = line_;
    if (depth > kDeepest) {
        malformed("too many lists within lists", line);
    }
    const char c = source_[at_];
    if (c == '(') {
        (void)take();
        return list(depth);
    }
    if (c == ')') {
        malformed("extra right paren on input", line);
    }
    if (c == '"') {
        (void)take();
        return text();
    }
    if (c == '\'') {
        (void)take();
        skipSpace();
        if (at_ >= source_.size()) {
            malformed("malformed list on input", line);
        }
        auto quoted = maker_.cons(expression(depth + 1), {});
        auto out = maker_.cons(maker_.symbol("QUOTE"), std::move(quoted));
        out->line = line;
        return out;
    }
    return atom();
}

Value Reader::list(int depth) {
    const int line = line_;
    std::vector<std::pair<Value, int>> items;
    Value end;
    while (true) {
        skipSpace();
        if (at_ >= source_.size()) {
            malformed("malformed list on input", line);
        }
        if (source_[at_] == ')') {
            (void)take();
            break;
        }
        if (source_[at_] == '.' && at_ + 1 < source_.size() && endsAtom(source_[at_ + 1]) && !items.empty()) {
            (void)take();
            skipSpace();
            if (at_ >= source_.size()) {
                malformed("malformed list on input", line);
            }
            end = expression(depth + 1);
            skipSpace();
            if (at_ >= source_.size() || source_[at_] != ')') {
                malformed("bad dotted pair", line_);
            }
            (void)take();
            break;
        }
        const int here = line_;
        items.emplace_back(expression(depth + 1), here);
    }
    for (auto item = items.rbegin(); item != items.rend(); ++item) {
        auto cell = maker_.cons(std::move(item->first), std::move(end));
        cell->line = item->second;
        end = std::move(cell);
    }
    if (const auto* first = std::get_if<ConsPtr>(&end); first != nullptr && *first != nullptr) {
        (*first)->line = line;
    }
    return end;
}

Value Reader::text() {
    const int line = line_;
    std::string out;
    while (true) {
        if (at_ >= source_.size()) {
            malformed("malformed string on input", line);
        }
        const char c = take();
        if (c == '"') {
            break;
        }
        if (c != '\\' || at_ >= source_.size()) {
            if (c != '\r') {
                out += c;
            }
            continue;
        }
        const char kind = take();
        const auto code = [&](int base, int most) {
            int value = 0;
            for (int i = 0; i < most && at_ < source_.size() && digitOf(source_[at_], base) >= 0; ++i) {
                value = value * base + digitOf(take(), base);
            }
            return static_cast<char32_t>(value);
        };
        switch (kind) {
            case 'n': out += '\n'; break;
            case 't': out += '\t'; break;
            case 'r': out += '\r'; break;
            case 'e': out += '\x1b'; break;
            case 'U':
                if (at_ < source_.size() && source_[at_] == '+') {
                    (void)take();
                    appendUtf8(out, code(16, 4));
                } else {
                    out += kind;
                }
                break;
            default:
                if (digitOf(kind, 8) >= 0) {
                    --at_;
                    appendUtf8(out, code(8, 3));
                } else {
                    out += kind;
                }
        }
    }
    return std::make_shared<const std::string>(std::move(out));
}

Value Reader::atom() {
    const auto begin = at_;
    while (at_ < source_.size() && !endsAtom(source_[at_])) {
        ++at_;
    }
    const auto word = source_.substr(begin, at_ - begin);
    if (auto number = numberOf(word)) {
        return *number;
    }
    if (word == "nil" || word == "NIL" || word == "Nil") {
        return {};
    }
    return maker_.symbol(word);
}

} // namespace pongocad::lisp
