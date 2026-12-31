// Forms whose arguments are not simply evaluated one after another.

#include "Machine.hpp"

#include <array>

namespace pongocad::lisp {

namespace {

const Cons& part(const Value& rest) {
    const auto* out = listOf(rest);
    if (out == nullptr) {
        Machine::fail("too few arguments");
    }
    return *out;
}

Value quote(Machine&, const Value& rest) { return part(rest).car; }

Value setq(Machine& m, const Value& rest) {
    Value out;
    for (const auto* name = listOf(rest); name != nullptr;) {
        auto* symbol = m.symbolIn(name->car);
        const auto& value = part(name->cdr);
        out = m.evaluate(value.car);
        symbol->value = out;
        name = listOf(value.cdr);
    }
    return out;
}

Value cond(Machine& m, const Value& rest) {
    for (const auto* clause = listOf(rest); clause != nullptr; clause = listOf(clause->cdr)) {
        const auto& one = part(clause->car);
        auto test = m.evaluate(one.car);
        if (!isNil(test)) {
            return isNil(one.cdr) ? test : m.evaluateAll(one.cdr);
        }
    }
    return {};
}

Value ifForm(Machine& m, const Value& rest) {
    const auto& test = part(rest);
    const auto& then = part(test.cdr);
    if (!isNil(m.evaluate(test.car))) {
        return m.evaluate(then.car);
    }
    const auto* otherwise = listOf(then.cdr);
    if (otherwise != nullptr && !isNil(otherwise->cdr)) {
        Machine::fail("too many arguments");
    }
    return otherwise != nullptr ? m.evaluate(otherwise->car) : Value{};
}

Value progn(Machine& m, const Value& rest) { return m.evaluateAll(rest); }

Value andForm(Machine& m, const Value& rest) {
    for (const auto* one = listOf(rest); one != nullptr; one = listOf(one->cdr)) {
        if (isNil(m.evaluate(one->car))) {
            return {};
        }
    }
    return m.truth(true);
}

Value orForm(Machine& m, const Value& rest) {
    for (const auto* one = listOf(rest); one != nullptr; one = listOf(one->cdr)) {
        if (!isNil(m.evaluate(one->car))) {
            return m.truth(true);
        }
    }
    return {};
}

Value whileForm(Machine& m, const Value& rest) {
    const auto& test = part(rest);
    Value out;
    while (!isNil(m.evaluate(test.car))) {
        out = m.evaluateAll(test.cdr);
    }
    return out;
}

Value repeat(Machine& m, const Value& rest) {
    const auto& count = part(rest);
    Value out;
    for (auto left = m.whole(m.evaluate(count.car)); left > 0; --left) {
        m.checkStop();
        out = m.evaluateAll(count.cdr);
    }
    return out;
}

/// The variable of a loop, which has its old value again after it.
class Turn {
public:
    explicit Turn(Symbol* symbol) : symbol_{symbol}, before_{symbol->value} {}
    ~Turn() { symbol_->value = std::move(before_); }
    Turn(const Turn&) = delete;
    Turn& operator=(const Turn&) = delete;

private:
    Symbol* symbol_;
    Value before_;
};

Value foreach(Machine& m, const Value& rest) {
    const auto& name = part(rest);
    auto* symbol = m.symbolIn(name.car);
    const auto& list = part(name.cdr);
    const auto items = m.items(m.evaluate(list.car));
    const Turn turn{symbol};
    Value out;
    for (const auto& item : items) {
        m.checkStop();
        symbol->value = item;
        out = m.evaluateAll(list.cdr);
    }
    return out;
}

Value defun(Machine& m, const Value& rest) {
    const auto& name = part(rest);
    auto* symbol = m.symbolIn(name.car);
    symbol->value = m.makeFunction(symbol->name, name.cdr);
    return symbol;
}

Value lambda(Machine& m, const Value& rest) { return m.makeFunction({}, rest); }

Value function(Machine& m, const Value& rest) {
    const auto& what = part(rest);
    const auto* list = listOf(what.car);
    const auto* first = list != nullptr ? std::get_if<Symbol*>(&list->car) : nullptr;
    return first != nullptr && (*first)->name == "LAMBDA" ? m.makeFunction({}, list->cdr) : what.car;
}

constexpr std::array kForms{
    Builtin{"QUOTE", 0, 0, nullptr, quote},     Builtin{"SETQ", 0, 0, nullptr, setq},       Builtin{"COND", 0, 0, nullptr, cond},
    Builtin{"IF", 0, 0, nullptr, ifForm},       Builtin{"PROGN", 0, 0, nullptr, progn},     Builtin{"AND", 0, 0, nullptr, andForm},
    Builtin{"OR", 0, 0, nullptr, orForm},       Builtin{"WHILE", 0, 0, nullptr, whileForm}, Builtin{"REPEAT", 0, 0, nullptr, repeat},
    Builtin{"FOREACH", 0, 0, nullptr, foreach}, Builtin{"DEFUN", 0, 0, nullptr, defun},     Builtin{"DEFUN-Q", 0, 0, nullptr, defun},
    Builtin{"LAMBDA", 0, 0, nullptr, lambda},   Builtin{"FUNCTION", 0, 0, nullptr, function},
};

} // namespace

std::span<const Builtin> specialForms() { return kForms; }

} // namespace pongocad::lisp
