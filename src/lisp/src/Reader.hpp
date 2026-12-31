#pragma once

#include <pongocad/lisp/Value.hpp>

#include <functional>
#include <optional>
#include <string_view>

namespace pongocad::lisp {

/// How the reader makes what it finds.
struct Maker {
    std::function<Symbol*(std::string_view)> symbol; ///< the name as it is written
    std::function<ConsPtr(Value car, Value cdr)> cons;
};

/// Reads one expression after another. Throws Failure.
class Reader {
public:
    Reader(std::string_view source, const Maker& maker) noexcept : source_{source}, maker_{maker} {}

    /// Nothing at the end of the text.
    [[nodiscard]] std::optional<Value> next();
    [[nodiscard]] int line() const noexcept { return line_; }
    /// The last comment of one line, when nothing but it is between it and the next expression.
    [[nodiscard]] std::string_view commentBefore();

private:
    void skipSpace();
    [[nodiscard]] char take();
    [[nodiscard]] Value expression(int depth);
    [[nodiscard]] Value list(int depth);
    [[nodiscard]] Value text();
    [[nodiscard]] Value atom();

    std::string_view source_;
    const Maker& maker_;
    std::size_t at_{0};
    int line_{1};
    std::string_view comment_{};
};

/// A whole number, one with a fraction, or nothing when the text is no number.
[[nodiscard]] std::optional<Value> numberOf(std::string_view text);

} // namespace pongocad::lisp
