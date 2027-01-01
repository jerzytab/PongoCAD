#include <pongocad/lisp/Interpreter.hpp>

#include "Machine.hpp"
#include "Utf8.hpp"

#include <algorithm>
#include <utility>

namespace pongocad::lisp {

class Interpreter::Impl {
public:
    Impl(Host& host, Limits limits) : machine{host, limits} {}
    Machine machine;
};

Interpreter::Interpreter(Host& host, Limits limits) : impl_{std::make_unique<Impl>(host, limits)} {}
Interpreter::~Interpreter() = default;

void Interpreter::stop() noexcept { impl_->machine.stopFlag() = true; }
void Interpreter::ready() noexcept { impl_->machine.stopFlag() = false; }

namespace {

template <typename Work>
std::expected<std::string, Failure> guarded(Machine& machine, Work work) {
    machine.conditions = {};
    try {
        return machine.printed(work(), true);
    } catch (Failure& failure) {
        return std::unexpected{std::move(failure)};
    } catch (const Stopped&) {
        return std::unexpected{Failure{.kind = Failure::Kind::Stopped, .message = "Function cancelled"}};
    } catch (const Refused& refused) {
        return std::unexpected{Failure{.kind = Failure::Kind::Refused, .message = refused.message}};
    }
}

} // namespace

std::expected<std::string, Failure> Interpreter::run(std::string_view source) {
    auto out = guarded(impl_->machine, [&] { return impl_->machine.evaluateSource(source); });
    // An error outside of every function; in a single line its number says nothing.
    if (!out && out.error().kind == Failure::Kind::Wrong && out.error().line == 0 && source.contains('\n')) {
        out.error().line = impl_->machine.line();
    }
    return out;
}

std::expected<std::string, Failure> Interpreter::runCommand(std::string_view name) {
    auto& machine = impl_->machine;
    return guarded(machine, [&] { return machine.apply(machine.symbol("C:" + std::string{name}), {}); });
}

bool Interpreter::hasCommand(std::string_view name) const {
    return std::holds_alternative<std::shared_ptr<const Function>>(impl_->machine.symbol("C:" + std::string{name})->value);
}

std::vector<std::string_view> functionNames() {
    std::vector<std::string_view> out;
    for (const auto functions : allFunctions()) {
        std::ranges::transform(functions, std::back_inserter(out), &Builtin::name);
    }
    return out;
}

std::expected<std::vector<CommandFound>, Failure> commandsIn(std::string_view source) {
    std::vector<std::unique_ptr<Symbol>> symbols;
    std::atomic<std::size_t> cells{0};
    const Maker maker{
        [&](std::string_view name) { return symbols.emplace_back(std::make_unique<Symbol>(upperCase(name))).get(); },
        [&](Value car, Value cdr) {
            auto out = std::make_shared<Cons>();
            out->car = std::move(car);
            out->cdr = std::move(cdr);
            out->live = &cells;
            ++cells;
            return out;
        },
    };
    Reader reader{source, maker};
    std::vector<CommandFound> out;
    const auto nameOf = [](const Value& value) {
        const auto* symbol = std::get_if<Symbol*>(&value);
        return symbol != nullptr ? (*symbol)->name : std::string{};
    };
    try {
        while (true) {
            const std::string title{reader.commentBefore()};
            const auto form = reader.next();
            if (!form) {
                return out;
            }
            const auto* list = listOf(*form);
            const auto* second = list != nullptr ? listOf(list->cdr) : nullptr;
            const auto* third = second != nullptr ? listOf(second->cdr) : nullptr;
            const auto defines = list != nullptr ? nameOf(list->car) : std::string{};
            const auto* arguments = third != nullptr ? listOf(third->car) : nullptr;
            const auto name = second != nullptr ? nameOf(second->car) : std::string{};
            const bool takesNothing = arguments == nullptr || nameOf(arguments->car) == "/";
            if ((defines == "DEFUN" || defines == "DEFUN-Q") && name.starts_with("C:") && name.size() > 2 && takesNothing
                && !std::ranges::contains(out, name.substr(2), &CommandFound::name)) {
                out.push_back({name.substr(2), title});
            }
        }
    } catch (Failure& failure) {
        return std::unexpected{std::move(failure)};
    }
}

} // namespace pongocad::lisp
