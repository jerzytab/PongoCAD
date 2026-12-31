#include "Machine.hpp"

#include <format>

namespace pongocad::lisp {

namespace {

/// With at most six digits, and never to be taken for a whole number.
std::string shortReal(double value) {
    auto out = std::format("{:.6g}", value);
    if (const auto e = out.find('e'); e != std::string::npos) {
        if (out.find('.') == std::string::npos) {
            out.insert(e, ".0");
        }
    } else if (out.find_first_not_of("-0123456789") == std::string::npos) {
        out += ".0";
    }
    return out;
}

std::string quotedText(const std::string& text) {
    std::string out{"\""};
    for (const char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\t': out += "\\t"; break;
            case '\r': out += "\\r"; break;
            case '\x1b': out += "\\e"; break;
            default: out += c;
        }
    }
    return out + '"';
}

void print(std::string& out, const Value& value, bool quoted, int depth) {
    constexpr int kDeepest = 200;
    if (out.size() > kLongestText) {
        Machine::fail("string too long");
    }
    if (const auto* list = listOf(value)) {
        if (depth > kDeepest) {
            out += "...";
            return;
        }
        out += '(';
        for (const Value* rest = &value; !isNil(*rest);) {
            const auto* cell = listOf(*rest);
            if (rest != &value) {
                out += ' ';
            }
            if (cell == nullptr) {
                out += ". ";
                print(out, *rest, quoted, depth + 1);
                break;
            }
            print(out, cell->car, quoted, depth + 1);
            rest = &cell->cdr;
        }
        out += ')';
        (void)list;
        return;
    }
    struct Printing {
        bool quoted;
        std::string operator()(std::monostate) const { return "nil"; }
        std::string operator()(std::int32_t v) const { return std::to_string(v); }
        std::string operator()(double v) const { return shortReal(v); }
        std::string operator()(const Text& v) const { return quoted ? quotedText(*v) : *v; }
        std::string operator()(const Symbol* v) const { return v->name; }
        std::string operator()(const ConsPtr&) const { return {}; }
        std::string operator()(const std::shared_ptr<const Function>& v) const { return "#<USUBR " + (v->name.empty() ? "-lambda-" : v->name) + ">"; }
        std::string operator()(const Builtin* v) const { return "#<SUBR " + std::string{v->name} + ">"; }
        std::string operator()(const ObjectName& v) const {
            return v.part == 0 && v.where == 0 ? std::format("<Entity name: {:x}>", v.id) : std::format("<Entity name: {:x}-{:x}-{:x}>", v.where, v.id, v.part);
        }
        std::string operator()(const std::shared_ptr<Selection>& v) const { return std::format("<Selection set: {}>", v->objects.size()); }
        std::string operator()(const std::shared_ptr<File>&) const { return "#<file>"; }
        std::string operator()(const std::shared_ptr<const Caught>&) const { return "#<%catch-all-apply-error%>"; }
    };
    out += std::visit(Printing{quoted}, value);
}

} // namespace

std::string Machine::printed(const Value& value, bool quoted) const {
    std::string out;
    print(out, value, quoted, 0);
    return out;
}

} // namespace pongocad::lisp
