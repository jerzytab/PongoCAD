#include "Machine.hpp"

#include "Utf8.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <numbers>
#include <utility>

namespace pongocad::lisp {

/// One more expression within others.
class Machine::Level {
public:
    explicit Level(const Machine& machine) : machine_{machine} {
        constexpr int kForErrors = 100; // *error* needs some too
        if (machine_.depth_ >= machine_.limits_.depth + (machine_.telling_ ? kForErrors : 0)) {
            fail("LISP stack overflow");
        }
        ++machine_.depth_;
    }
    ~Level() { --machine_.depth_; }
    Level(const Level&) = delete;
    Level& operator=(const Level&) = delete;

private:
    const Machine& machine_;
};

namespace {

/// Gives the variables of a function back to its caller.
class Bindings {
public:
    explicit Bindings(std::size_t count) { before_.reserve(count); }
    ~Bindings() {
        for (auto one = before_.rbegin(); one != before_.rend(); ++one) {
            one->first->value = std::move(one->second);
        }
    }
    Bindings(const Bindings&) = delete;
    Bindings& operator=(const Bindings&) = delete;
    void bind(Symbol* symbol, Value value) { before_.emplace_back(symbol, std::exchange(symbol->value, std::move(value))); }

private:
    std::vector<std::pair<Symbol*, Value>> before_;
};

} // namespace

std::array<std::span<const Builtin>, 10> allFunctions() {
    return {specialForms(), numberFunctions(), listFunctions(), textFunctions(), conversions(), fileFunctions(), drawingFunctions(), objectFunctions(), systemFunctions(), curveFunctions()};
}

Machine::Machine(Host& host, Limits limits) : host_{host}, limits_{limits} {
    maker_.symbol = [this](std::string_view name) { return symbol(name); };
    maker_.cons = [this](Value car, Value cdr) { return cons(std::move(car), std::move(cdr)); };
    t_ = symbol("T");
    t_->value = t_;
    silent_ = symbol("");
    silent_->value = silent_;
    error_ = symbol("*ERROR*");
    lambda_ = symbol("LAMBDA");
    symbol("PI")->value = std::numbers::pi;
    symbol("PAUSE")->value = text("\\");
    for (const auto functions : allFunctions()) {
        define(functions);
    }
}

Machine::~Machine() {
    for (auto& [name, symbol] : symbols_) {
        symbol->value = {};
    }
}

void Machine::define(std::span<const Builtin> functions) {
    for (const auto& function : functions) {
        symbol(function.name)->value = &function;
    }
}

Symbol* Machine::symbol(std::string_view name) {
    auto upper = upperCase(name);
    auto& known = symbols_[upper];
    if (!known) {
        known = std::make_unique<Symbol>(std::move(upper));
    }
    return known.get();
}

ConsPtr Machine::cons(Value car, Value cdr) {
    if (cells_ >= limits_.cells) {
        fail("insufficient node space");
    }
    auto out = std::make_shared<Cons>();
    out->car = std::move(car);
    out->cdr = std::move(cdr);
    out->live = &cells_;
    ++cells_;
    return out;
}

Value Machine::list(std::span<const Value> items) {
    Value out;
    for (auto item = items.rbegin(); item != items.rend(); ++item) {
        out = cons(*item, std::move(out));
    }
    return out;
}

Value Machine::text(std::string value) {
    if (value.size() > kLongestText) {
        fail("string too long");
    }
    return std::make_shared<const std::string>(std::move(value));
}

void Machine::fail(std::string message) {
    throw Failure{.message = std::move(message)};
}

void Machine::checkStop() const {
    if (stop_.load(std::memory_order_relaxed) && !telling_) {
        throw Failure{.kind = Failure::Kind::Stopped, .message = "Function cancelled"};
    }
}

Value Machine::evaluate(const Value& form) {
    if (const auto* name = std::get_if<Symbol*>(&form)) {
        checkStop();
        return (*name)->value;
    }
    const auto* list = listOf(form);
    if (list == nullptr) {
        checkStop();
        return form;
    }
    const Level level{*this};
    checkStop();
    if (counting_ && stepsLeft_-- == 0) {
        fail("Function cancelled");
    }
    if (list->line != 0) {
        line_ = list->line;
    }
    const int line = line_;
    const auto* named = std::get_if<Symbol*>(&list->car);
    const Value function = named != nullptr ? (*named)->value : listOf(list->car) != nullptr ? evaluate(list->car) : list->car;
    if (isNil(function)) {
        const auto name = printed(list->car, false);
        throw Failure{.kind = Failure::Kind::NoFunction, .message = "no function definition: " + name, .subject = name, .line = line};
    }
    if (const auto* builtin = std::get_if<const Builtin*>(&function); builtin != nullptr && (*builtin)->special != nullptr) {
        return (*builtin)->special(*this, list->cdr);
    }
    std::vector<Value> arguments;
    const auto* rest = listOf(list->cdr);
    for (; rest != nullptr; rest = listOf(rest->cdr)) {
        arguments.push_back(evaluate(rest->car));
    }
    line_ = line;
    return apply(function, arguments);
}

Value Machine::evaluateAll(const Value& forms) {
    Value out;
    for (const auto* form = listOf(forms); form != nullptr; form = listOf(form->cdr)) {
        out = evaluate(form->car);
    }
    return out;
}

Value Machine::apply(const Value& function, Arguments arguments) {
    if (const auto* builtin = std::get_if<const Builtin*>(&function)) {
        const auto& one = **builtin;
        if (one.special != nullptr) {
            fail("bad function: " + std::string{one.name});
        }
        if (arguments.size() < one.least) {
            fail("too few arguments");
        }
        if (arguments.size() > one.most) {
            fail("too many arguments");
        }
        return one.plain(*this, arguments);
    }
    if (const auto* own = std::get_if<std::shared_ptr<const Function>>(&function)) {
        const auto kept = *own; // it may define itself anew
        return call(*kept, arguments);
    }
    if (const auto* name = std::get_if<Symbol*>(&function)) {
        const auto meant = (*name)->value;
        if (isNil(meant) || std::holds_alternative<Symbol*>(meant)) {
            throw Failure{.kind = Failure::Kind::NoFunction, .message = "no function definition: " + (*name)->name, .subject = (*name)->name};
        }
        return apply(meant, arguments);
    }
    if (const auto* list = listOf(function)) { // '(lambda (x) …), or the old way of writing a function as a list
        const Level level{*this};
        const auto* first = std::get_if<Symbol*>(&list->car);
        const auto made = makeFunction({}, first != nullptr && *first == lambda_ ? list->cdr : function);
        return call(*std::get<std::shared_ptr<const Function>>(made), arguments);
    }
    fail("bad function: " + printed(function, true));
}

Value Machine::makeFunction(std::string name, const Value& parametersAndBody) {
    const auto* parts = listOf(parametersAndBody);
    if (parts == nullptr || !(isNil(parts->car) || listOf(parts->car) != nullptr)) {
        fail("syntax error");
    }
    auto out = std::make_shared<Function>();
    out->name = std::move(name);
    out->body = parts->cdr;
    bool local = false;
    for (const auto* one = listOf(parts->car); one != nullptr; one = listOf(one->cdr)) {
        auto* symbol = symbolIn(one->car);
        if (symbol->name == "/") {
            local = true;
        } else {
            (local ? out->locals : out->parameters).push_back(symbol);
        }
    }
    return std::shared_ptr<const Function>{std::move(out)};
}

Value Machine::call(const Function& function, Arguments arguments) {
    if (arguments.size() != function.parameters.size()) {
        fail(arguments.size() < function.parameters.size() ? "too few arguments" : "too many arguments");
    }
    const Level level{*this};
    Bindings bindings{function.parameters.size() + function.locals.size()};
    for (std::size_t i = 0; i < arguments.size(); ++i) {
        bindings.bind(function.parameters[i], arguments[i]);
    }
    for (auto* local : function.locals) {
        bindings.bind(local, {});
    }
    try {
        return evaluateAll(function.body);
    } catch (Failure& failure) {
        // Here, as *error* is often a local variable, and it puts back what other local ones hold.
        if (failure.line == 0) {
            failure.line = line_;
        }
        tell(failure);
        throw;
    } catch (const Stopped&) {
        Failure failure{.kind = Failure::Kind::Stopped, .message = "Function cancelled", .line = line_};
        tell(failure);
        throw std::move(failure);
    } catch (const Refused& refused) {
        Failure failure{.kind = Failure::Kind::Refused, .message = refused.message, .line = line_};
        tell(failure);
        throw std::move(failure);
    }
}

void Machine::tell(Failure& failure) {
    if (catching_ > 0 || telling_ || failure.told || isNil(error_->value)) {
        return;
    }
    constexpr std::size_t kMostSteps = 1'000'000;
    telling_ = true;
    counting_ = true;
    stepsLeft_ = kMostSteps;
    failure.told = true;
    try {
        const std::array<Value, 1> message{text(failure.kind == Failure::Kind::Quit ? "quit / exit abort" : failure.message)};
        (void)apply(error_->value, message);
    } catch (const Failure&) { // it must not hide the first one
    } catch (const Stopped&) {
    } catch (const Refused&) {
    }
    counting_ = false;
    telling_ = false;
}

Value Machine::evaluateSource(std::string_view source) {
    Reader reader{source, maker_};
    Value out;
    while (const auto form = reader.next()) {
        out = evaluate(*form);
    }
    return out;
}

bool Machine::areEqual(const Value& a, const Value& b, double fuzz) const {
    const Level level{*this};
    const auto numeric = [](const Value& v) -> std::optional<double> {
        const auto* whole = std::get_if<std::int32_t>(&v);
        const auto* real = std::get_if<double>(&v);
        return whole != nullptr ? std::optional{static_cast<double>(*whole)} : real != nullptr ? std::optional{*real} : std::nullopt;
    };
    Value left = a;
    Value right = b;
    while (true) {
        if (const auto x = numeric(left)) {
            const auto y = numeric(right);
            return y && (*x == *y || std::abs(*x - *y) <= fuzz);
        }
        if (const auto* x = std::get_if<Text>(&left)) {
            const auto* y = std::get_if<Text>(&right);
            return y != nullptr && **x == **y;
        }
        const auto* x = listOf(left);
        const auto* y = listOf(right);
        if (x == nullptr || y == nullptr) {
            return left == right;
        }
        if (x == y) {
            return true;
        }
        if (!areEqual(x->car, y->car, fuzz)) {
            return false;
        }
        Value nextLeft = x->cdr;
        Value nextRight = y->cdr;
        left = std::move(nextLeft);
        right = std::move(nextRight);
    }
}

void Machine::badType(std::string_view wanted, const Value& value) const {
    fail("bad argument type: " + std::string{wanted} + " " + printed(value, true).substr(0, 200));
}

double Machine::number(const Value& value) const {
    if (const auto* whole = std::get_if<std::int32_t>(&value)) {
        return static_cast<double>(*whole);
    }
    if (const auto* real = std::get_if<double>(&value)) {
        return *real;
    }
    badType("numberp:", value);
}

std::int32_t Machine::whole(const Value& value) const {
    if (const auto* whole = std::get_if<std::int32_t>(&value)) {
        return *whole;
    }
    badType("fixnump:", value);
}

const std::string& Machine::string(const Value& value) const {
    if (const auto* text = std::get_if<Text>(&value)) {
        return **text;
    }
    badType("stringp", value);
}

Symbol* Machine::symbolIn(const Value& value) const {
    if (const auto* symbol = std::get_if<Symbol*>(&value)) {
        return *symbol;
    }
    badType("symbolp", value);
}

std::vector<Value> Machine::items(const Value& value) const {
    if (!isNil(value) && listOf(value) == nullptr) {
        badType("listp", value);
    }
    std::vector<Value> out;
    const auto* one = listOf(value);
    const Value* end = nullptr;
    for (; one != nullptr; one = listOf(one->cdr)) {
        out.push_back(one->car);
        end = &one->cdr;
    }
    if (end != nullptr && !isNil(*end)) {
        badType("listp", *end);
    }
    return out;
}

Point Machine::point(const Value& value) const {
    const auto all = listOf(value) != nullptr ? items(value) : std::vector<Value>{};
    const auto isNumber = [](const Value& v) { return std::holds_alternative<double>(v) || std::holds_alternative<std::int32_t>(v); };
    if (all.size() < 2 || all.size() > 3 || !std::ranges::all_of(all, isNumber)) {
        badType("2D/3D point:", value);
    }
    return {number(all[0]), number(all[1]), all.size() == 3 ? number(all[2]) : 0.0};
}

Value Machine::fromPoint(const Point& point) {
    return list({point[0], point[1], point[2]});
}

double Machine::variable(const char* name, double otherwise) {
    const auto value = host_.variable(name);
    const auto* whole = std::get_if<std::int32_t>(&value);
    const auto* real = std::get_if<double>(&value);
    return whole != nullptr ? static_cast<double>(*whole) : real != nullptr ? *real : otherwise;
}

} // namespace pongocad::lisp
