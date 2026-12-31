// The filter of (ssget "X" '((0 . "LINE") (-4 . "<OR") ... (-4 . "OR>"))).

#include <pongocad/lisp/Drawing.hpp>
#include <pongocad/lisp/Patterns.hpp>

#include "Utf8.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace pongocad::lisp {

namespace {

constexpr int kTest = -4;

std::optional<double> numberOf(const Group& group) {
    if (const auto* whole = std::get_if<std::int32_t>(&group.value)) {
        return static_cast<double>(*whole);
    }
    const auto* real = std::get_if<double>(&group.value);
    return real != nullptr ? std::optional{*real} : std::nullopt;
}
std::vector<double> coordinatesOf(const Group& group) {
    if (const auto* point = std::get_if<Point>(&group.value)) {
        return {point->begin(), point->end()};
    }
    if (const auto* flat = std::get_if<FlatPoint>(&group.value)) {
        return {flat->begin(), flat->end()};
    }
    const auto number = numberOf(group);
    return number ? std::vector{*number} : std::vector<double>{};
}

/// What an object says by leaving the group out.
std::optional<Group> otherwise(int code) {
    switch (code) {
        case 6: return Group{6, std::string{"BYLAYER"}};
        case 62: return Group{62, std::int32_t{256}};
        case 48: return Group{48, 1.0};
        case 370: return Group{370, std::int32_t{-1}};
        case 39: return Group{39, 0.0};
        case 60:
        case 66:
        case 67: return Group{code, std::int32_t{0}};
        default: return std::nullopt;
    }
}

bool compares(double a, std::string_view with, double b) {
    constexpr double kSame = 1e-9;
    const bool same = std::abs(a - b) <= kSame * std::max({1.0, std::abs(a), std::abs(b)});
    if (with == "*") {
        return true;
    }
    if (with == "=") {
        return same;
    }
    if (with == "!=" || with == "/=" || with == "<>") {
        return !same;
    }
    if (with == "<") {
        return !same && a < b;
    }
    if (with == "<=") {
        return same || a < b;
    }
    if (with == ">") {
        return !same && a > b;
    }
    if (with == ">=") {
        return same || a > b;
    }
    if (with == "&" || with == "&=") {
        const auto bits = static_cast<std::int64_t>(a) & static_cast<std::int64_t>(b);
        return with == "&" ? bits != 0 : bits == static_cast<std::int64_t>(b);
    }
    return false;
}

bool passesOne(const Group& has, std::string_view with, const Group& wanted) {
    if (const auto* pattern = std::get_if<std::string>(&wanted.value)) {
        const auto* text = std::get_if<std::string>(&has.value);
        const bool fits = text != nullptr && matchesPattern(*text, *pattern);
        return with == "!=" || with == "/=" || with == "<>" ? !fits : fits;
    }
    if (std::holds_alternative<ObjectName>(wanted.value)) {
        return has.value == wanted.value;
    }
    const auto a = coordinatesOf(has);
    const auto b = coordinatesOf(wanted);
    if (a.empty() || b.empty()) {
        return false;
    }
    // Each coordinate has a test of its own: ">,>,*"
    std::size_t from = 0;
    for (std::size_t i = 0; i < std::min(a.size(), b.size()); ++i) {
        const auto end = with.find(',', from);
        if (!compares(a[i], with.substr(from, end == std::string_view::npos ? end : end - from), b[i])) {
            return false;
        }
        from = end == std::string_view::npos ? from : end + 1;
    }
    return true;
}

class Filter {
public:
    Filter(const Record& object, std::span<const Group> filter) : object_{object}, filter_{filter} {}

    /// All tests up to `end`, joined as it says: "AND>", "OR>", "NOT>", "XOR>".
    [[nodiscard]] bool run(std::string_view end, int depth = 0) {
        constexpr int kDeepest = 100;
        std::size_t good = 0;
        std::size_t all = 0;
        while (at_ < filter_.size()) {
            const auto* test = filter_[at_].code == kTest ? std::get_if<std::string>(&filter_[at_].value) : nullptr;
            const auto word = test != nullptr ? upperCase(*test) : std::string{};
            if (test != nullptr && word.size() > 1 && word.ends_with('>') && word.front() != '<' && word != ">") {
                ++at_;
                break;
            }
            ++all;
            if (depth < kDeepest && (word == "<AND" || word == "<OR" || word == "<NOT" || word == "<XOR")) {
                ++at_;
                good += run(word.substr(1) + ">", depth + 1) ? 1U : 0U;
            } else {
                at_ += test != nullptr ? 1U : 0U;
                good += at_ < filter_.size() && has(test != nullptr ? word : "=", filter_[at_]) ? 1U : 0U;
                ++at_;
            }
        }
        return end == "OR>" ? good > 0 : end == "NOT>" ? good == 0 : end == "XOR>" ? good == 1 : good == all;
    }

private:
    [[nodiscard]] bool has(std::string_view with, const Group& wanted) const {
        if (wanted.code == -3) {
            return false; // no object has extended data here
        }
        bool found = false;
        for (const auto& group : object_) {
            if (group.code == wanted.code) {
                found = true;
                if (passesOne(group, with, wanted)) {
                    return true;
                }
            }
        }
        const auto silent = found ? std::nullopt : otherwise(wanted.code);
        return silent && passesOne(*silent, with, wanted);
    }

    const Record& object_;
    std::span<const Group> filter_;
    std::size_t at_{0};
};

} // namespace

const Group* groupOf(const Record& record, int code) noexcept {
    const auto at = std::ranges::find(record, code, &Group::code);
    return at != record.end() ? &*at : nullptr;
}

bool passes(const Record& object, std::span<const Group> filter) { return Filter{object, filter}.run("AND>"); }

} // namespace pongocad::lisp
