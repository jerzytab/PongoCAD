#include "Machine.hpp"

#include <algorithm>
#include <array>
#include <iterator>
#include <utility>

namespace pongocad::lisp {

namespace {

/// CAR, CDR and what is made of them: the last letter is done first.
template <char... Steps>
Value path(Machine& m, Arguments a) {
    constexpr std::array kSteps{Steps...};
    Value out = a[0];
    for (auto step = kSteps.rbegin(); step != kSteps.rend(); ++step) {
        if (isNil(out)) {
            return {};
        }
        const auto* list = listOf(out);
        if (list == nullptr) {
            m.badType("listp", out);
        }
        Value next = *step == 'A' ? list->car : list->cdr;
        out = std::move(next);
    }
    return out;
}

Value consFunction(Machine& m, Arguments a) { return m.cons(a[0], a[1]); }
Value listFunction(Machine& m, Arguments a) { return m.list(a); }

/// The last argument ends the list as it is.
Value listWithEnd(Machine& m, Arguments a) {
    Value out = a.back();
    for (auto i = a.size() - 1; i-- > 0;) {
        out = m.cons(a[i], std::move(out));
    }
    return out;
}

Value append(Machine& m, Arguments a) {
    if (a.empty()) {
        return {};
    }
    Value out = a.back();
    for (auto i = a.size() - 1; i-- > 0;) {
        const auto items = m.items(a[i]);
        for (auto item = items.rbegin(); item != items.rend(); ++item) {
            out = m.cons(*item, std::move(out));
        }
    }
    return out;
}

Value reverse(Machine& m, Arguments a) {
    Value out;
    for (auto& item : m.items(a[0])) {
        out = m.cons(std::move(item), std::move(out));
    }
    return out;
}

Value length(Machine& m, Arguments a) { return static_cast<std::int32_t>(m.items(a[0]).size()); }

Value last(Machine& m, Arguments a) {
    const auto items = m.items(a[0]);
    return items.empty() ? Value{} : items.back();
}

Value nth(Machine& m, Arguments a) {
    auto left = m.whole(a[0]);
    if (left < 0) {
        m.badType("fixnump:", a[0]);
    }
    if (!isNil(a[1]) && listOf(a[1]) == nullptr) {
        m.badType("listp", a[1]);
    }
    const auto* one = listOf(a[1]);
    for (; one != nullptr && left > 0; --left) {
        one = listOf(one->cdr);
    }
    return one != nullptr ? one->car : Value{};
}

Value assoc(Machine& m, Arguments a) {
    for (const auto* one = listOf(a[1]); one != nullptr; one = listOf(one->cdr)) {
        const auto* pair = listOf(one->car);
        if (pair != nullptr && m.areEqual(pair->car, a[0], 0.0)) {
            return one->car;
        }
    }
    return {};
}

/// The rest of the list from the first item that is good.
template <typename Good>
Value from(Machine& m, const Value& list, Good good) {
    if (!isNil(list) && listOf(list) == nullptr) {
        m.badType("listp", list);
    }
    Value rest = list;
    while (const auto* one = listOf(rest)) {
        m.checkStop();
        if (good(one->car)) {
            return rest;
        }
        Value next = one->cdr;
        rest = std::move(next);
    }
    return {};
}

bool holds(Machine& m, const Value& test, const Value& item) { return !isNil(m.apply(test, Arguments{&item, 1})); }

Value member(Machine& m, Arguments a) {
    return from(m, a[1], [&](const Value& item) { return m.areEqual(item, a[0], 0.0); });
}
Value memberIf(Machine& m, Arguments a) {
    return from(m, a[1], [&](const Value& item) { return holds(m, a[0], item); });
}
Value memberIfNot(Machine& m, Arguments a) {
    return from(m, a[1], [&](const Value& item) { return !holds(m, a[0], item); });
}

template <typename Good>
Value kept(Machine& m, const Value& list, Good good) {
    std::vector<Value> out;
    for (const auto& item : m.items(list)) {
        m.checkStop();
        if (good(item)) {
            out.push_back(item);
        }
    }
    return m.list(out);
}
Value remove(Machine& m, Arguments a) {
    return kept(m, a[1], [&](const Value& item) { return !m.areEqual(item, a[0], 0.0); });
}
Value removeIf(Machine& m, Arguments a) {
    return kept(m, a[1], [&](const Value& item) { return !holds(m, a[0], item); });
}
Value removeIfNot(Machine& m, Arguments a) {
    return kept(m, a[1], [&](const Value& item) { return holds(m, a[0], item); });
}

Value position(Machine& m, Arguments a) {
    const auto items = m.items(a[1]);
    const auto at = std::ranges::find_if(items, [&](const Value& item) { return m.areEqual(item, a[0], 0.0); });
    return at == items.end() ? Value{} : Value{static_cast<std::int32_t>(at - items.begin())};
}

Value subst(Machine& m, Arguments a) {
    auto items = m.items(a[2]);
    for (auto& item : items) {
        if (m.areEqual(item, a[1], 0.0)) {
            item = a[0];
        }
    }
    return m.list(items);
}

/// Calls the function with the first items of all lists, then with the second ones, until the shortest list ends or `go` says no.
template <typename Go>
void together(Machine& m, Arguments a, Go go) {
    std::vector<std::vector<Value>> lists;
    for (const auto& list : a.subspan(1)) {
        lists.push_back(m.items(list));
    }
    const auto count = std::ranges::min(lists, {}, [](const auto& list) { return list.size(); }).size();
    std::vector<Value> arguments(lists.size());
    for (std::size_t i = 0; i < count; ++i) {
        m.checkStop();
        for (std::size_t k = 0; k < lists.size(); ++k) {
            arguments[k] = lists[k][i];
        }
        if (!go(m.apply(a[0], arguments))) {
            return;
        }
    }
}
Value mapcar(Machine& m, Arguments a) {
    std::vector<Value> out;
    together(m, a, [&](Value value) {
        out.push_back(std::move(value));
        return true;
    });
    return m.list(out);
}
Value some(Machine& m, Arguments a) {
    Value out;
    together(m, a, [&](Value value) {
        out = std::move(value);
        return isNil(out);
    });
    return out;
}
Value every(Machine& m, Arguments a) {
    bool all = true;
    together(m, a, [&](const Value& value) {
        all = !isNil(value);
        return all;
    });
    return m.truth(all);
}

/// By hand: a function of the user may contradict itself, which the sorting of the library does not survive.
std::vector<Value> sorted(Machine& m, const Value& before, std::vector<Value> items) {
    if (items.size() < 2) {
        return items;
    }
    const auto half = items.begin() + static_cast<std::ptrdiff_t>(items.size() / 2);
    const auto left = sorted(m, before, {items.begin(), half});
    const auto right = sorted(m, before, {half, items.end()});
    std::vector<Value> out;
    out.reserve(items.size());
    std::size_t i = 0;
    std::size_t k = 0;
    while (i < left.size() && k < right.size()) {
        const std::array<Value, 2> both{right[k], left[i]};
        out.push_back(!isNil(m.apply(before, both)) ? right[k++] : left[i++]);
    }
    std::copy(left.begin() + static_cast<std::ptrdiff_t>(i), left.end(), std::back_inserter(out));
    std::copy(right.begin() + static_cast<std::ptrdiff_t>(k), right.end(), std::back_inserter(out));
    return out;
}
Value sort(Machine& m, Arguments a) { return m.list(sorted(m, a[1], m.items(a[0]))); }

Value applyFunction(Machine& m, Arguments a) { return m.apply(a[0], m.items(a[1])); }
Value eval(Machine& m, Arguments a) { return m.evaluate(a[0]); }
Value set(Machine& m, Arguments a) {
    m.symbolIn(a[0])->value = a[1];
    return a[1];
}

Value isNothing(Machine& m, Arguments a) { return m.truth(isNil(a[0])); }
Value isAtom(Machine& m, Arguments a) { return m.truth(listOf(a[0]) == nullptr); }
Value isList(Machine& m, Arguments a) { return m.truth(isNil(a[0]) || listOf(a[0]) != nullptr); }
Value isPair(Machine& m, Arguments a) { return m.truth(listOf(a[0]) != nullptr); }
Value isSymbol(Machine& m, Arguments a) { return m.truth(std::holds_alternative<Symbol*>(a[0])); }
Value isNumber(Machine& m, Arguments a) {
    return m.truth(std::holds_alternative<double>(a[0]) || std::holds_alternative<std::int32_t>(a[0]));
}
Value isBound(Machine& m, Arguments a) {
    const auto* symbol = std::get_if<Symbol*>(&a[0]);
    return m.truth(symbol != nullptr && !isNil((*symbol)->value));
}
Value isSame(Machine& m, Arguments a) { return m.truth(a[0] == a[1]); }
Value isEqual(Machine& m, Arguments a) { return m.truth(m.areEqual(a[0], a[1], a.size() == 3 ? m.number(a[2]) : 0.0)); }

Value type(Machine& m, Arguments a) {
    struct Names {
        const char* operator()(std::monostate) const { return nullptr; }
        const char* operator()(std::int32_t) const { return "INT"; }
        const char* operator()(double) const { return "REAL"; }
        const char* operator()(const Text&) const { return "STR"; }
        const char* operator()(const Symbol*) const { return "SYM"; }
        const char* operator()(const ConsPtr&) const { return "LIST"; }
        const char* operator()(const std::shared_ptr<const Function>&) const { return "USUBR"; }
        const char* operator()(const Builtin*) const { return "SUBR"; }
        const char* operator()(const ObjectName&) const { return "ENAME"; }
        const char* operator()(const std::shared_ptr<File>&) const { return "FILE"; }
        const char* operator()(const std::shared_ptr<Selection>&) const { return "PICKSET"; }
        const char* operator()(const std::shared_ptr<const Caught>&) const { return "VL-CATCH-ALL-APPLY-ERROR"; }
    };
    const char* name = std::visit(Names{}, a[0]);
    return name != nullptr ? Value{m.symbol(name)} : Value{};
}

Value catchAll(Machine& m, Arguments a) {
    const auto caught = [&](std::string message) -> Value {
        m.checkStop(); // the end of the whole program is not to be caught
        return std::make_shared<const Caught>(std::move(message));
    };
    const Machine::Catching catching{m};
    try {
        return m.apply(a[0], a.size() == 2 ? m.items(a[1]) : std::vector<Value>{});
    } catch (const Failure& failure) {
        return caught(failure.kind == Failure::Kind::Quit ? "quit / exit abort" : failure.message);
    } catch (const Stopped&) {
        return caught("Function cancelled");
    } catch (const Refused& refused) {
        return caught(refused.message);
    }
}
Value isCaught(Machine& m, Arguments a) { return m.truth(std::holds_alternative<std::shared_ptr<const Caught>>(a[0])); }
Value caughtMessage(Machine& m, Arguments a) {
    const auto* caught = std::get_if<std::shared_ptr<const Caught>>(&a[0]);
    if (caught == nullptr) {
        m.badType("VL-CATCH-ALL-APPLY-ERROR", a[0]);
    }
    return m.text((*caught)->message);
}

constexpr std::array kFunctions{
    Builtin{"CAR", 1, 1, path<'A'>},
    Builtin{"CDR", 1, 1, path<'D'>},
    Builtin{"CAAR", 1, 1, path<'A', 'A'>},
    Builtin{"CADR", 1, 1, path<'A', 'D'>},
    Builtin{"CDAR", 1, 1, path<'D', 'A'>},
    Builtin{"CDDR", 1, 1, path<'D', 'D'>},
    Builtin{"CAAAR", 1, 1, path<'A', 'A', 'A'>},
    Builtin{"CAADR", 1, 1, path<'A', 'A', 'D'>},
    Builtin{"CADAR", 1, 1, path<'A', 'D', 'A'>},
    Builtin{"CADDR", 1, 1, path<'A', 'D', 'D'>},
    Builtin{"CDAAR", 1, 1, path<'D', 'A', 'A'>},
    Builtin{"CDADR", 1, 1, path<'D', 'A', 'D'>},
    Builtin{"CDDAR", 1, 1, path<'D', 'D', 'A'>},
    Builtin{"CDDDR", 1, 1, path<'D', 'D', 'D'>},
    Builtin{"CADDAR", 1, 1, path<'A', 'D', 'D', 'A'>},
    Builtin{"CADADR", 1, 1, path<'A', 'D', 'A', 'D'>},
    Builtin{"CAADDR", 1, 1, path<'A', 'A', 'D', 'D'>},
    Builtin{"CADDDR", 1, 1, path<'A', 'D', 'D', 'D'>},
    Builtin{"CDADDR", 1, 1, path<'D', 'A', 'D', 'D'>},
    Builtin{"CDDADR", 1, 1, path<'D', 'D', 'A', 'D'>},
    Builtin{"CDDDDR", 1, 1, path<'D', 'D', 'D', 'D'>},
    Builtin{"CONS", 2, 2, consFunction},
    Builtin{"LIST", 0, kAny, listFunction},
    Builtin{"VL-LIST*", 1, kAny, listWithEnd},
    Builtin{"APPEND", 0, kAny, append},
    Builtin{"REVERSE", 1, 1, reverse},
    Builtin{"LENGTH", 1, 1, length},
    Builtin{"LAST", 1, 1, last},
    Builtin{"NTH", 2, 2, nth},
    Builtin{"ASSOC", 2, 2, assoc},
    Builtin{"MEMBER", 2, 2, member},
    Builtin{"VL-MEMBER-IF", 2, 2, memberIf},
    Builtin{"VL-MEMBER-IF-NOT", 2, 2, memberIfNot},
    Builtin{"VL-REMOVE", 2, 2, remove},
    Builtin{"VL-REMOVE-IF", 2, 2, removeIf},
    Builtin{"VL-REMOVE-IF-NOT", 2, 2, removeIfNot},
    Builtin{"VL-POSITION", 2, 2, position},
    Builtin{"SUBST", 3, 3, subst},
    Builtin{"MAPCAR", 2, kAny, mapcar},
    Builtin{"VL-SOME", 2, kAny, some},
    Builtin{"VL-EVERY", 2, kAny, every},
    Builtin{"VL-SORT", 2, 2, sort},
    Builtin{"APPLY", 2, 2, applyFunction},
    Builtin{"EVAL", 1, 1, eval},
    Builtin{"SET", 2, 2, set},
    Builtin{"NOT", 1, 1, isNothing},
    Builtin{"NULL", 1, 1, isNothing},
    Builtin{"ATOM", 1, 1, isAtom},
    Builtin{"LISTP", 1, 1, isList},
    Builtin{"VL-CONSP", 1, 1, isPair},
    Builtin{"VL-SYMBOLP", 1, 1, isSymbol},
    Builtin{"NUMBERP", 1, 1, isNumber},
    Builtin{"BOUNDP", 1, 1, isBound},
    Builtin{"EQ", 2, 2, isSame},
    Builtin{"EQUAL", 2, 3, isEqual},
    Builtin{"TYPE", 1, 1, type},
    Builtin{"VL-CATCH-ALL-APPLY", 1, 2, catchAll},
    Builtin{"VL-CATCH-ALL-ERROR-P", 1, 1, isCaught},
    Builtin{"VL-CATCH-ALL-ERROR-MESSAGE", 1, 1, caughtMessage},
};

} // namespace

std::span<const Builtin> listFunctions() { return kFunctions; }

} // namespace pongocad::lisp
