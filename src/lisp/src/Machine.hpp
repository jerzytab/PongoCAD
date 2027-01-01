#pragma once

#include "Reader.hpp"

#include <pongocad/lisp/Interpreter.hpp>

#include <array>
#include <atomic>
#include <initializer_list>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace pongocad::lisp {

class Machine;
using Arguments = std::span<const Value>;

/// A function of AutoLISP written in C++. A special form gets its list as it is, others the values of the arguments.
struct Builtin {
    using Plain = Value (*)(Machine&, Arguments);
    using Special = Value (*)(Machine&, const Value& rest);

    std::string_view name;
    std::size_t least{0};
    std::size_t most{0};
    Plain plain{nullptr};
    Special special{nullptr};
};

inline constexpr std::size_t kAny = static_cast<std::size_t>(-1);
inline constexpr std::size_t kLongestText = 10'000'000;

/// The state of the interpreter and what its functions need.
class Machine {
public:
    Machine(Host& host, Limits limits);
    ~Machine();
    Machine(const Machine&) = delete;
    Machine& operator=(const Machine&) = delete;

    [[nodiscard]] Value evaluate(const Value& form);
    /// Of a list of expressions; the value of the last one.
    [[nodiscard]] Value evaluateAll(const Value& forms);
    [[nodiscard]] Value apply(const Value& function, Arguments arguments);
    /// What *error* gets does not come from here: it runs when a function of the user fails.
    [[nodiscard]] Value evaluateSource(std::string_view source);

    [[nodiscard]] Symbol* symbol(std::string_view name);
    [[nodiscard]] Value truth(bool is) noexcept { return is ? Value{t_} : Value{}; }
    [[nodiscard]] Value silence() noexcept { return Value{silent_}; } ///< prints as nothing
    [[nodiscard]] ConsPtr cons(Value car, Value cdr);
    [[nodiscard]] Value list(std::span<const Value> items);
    [[nodiscard]] Value list(std::initializer_list<Value> items) { return list(std::span{items.begin(), items.size()}); }
    [[nodiscard]] static Value text(std::string value);
    [[nodiscard]] Value makeFunction(std::string name, const Value& parametersAndBody);

    /// `quoted`: as it would be written in a program (prin1).
    [[nodiscard]] std::string printed(const Value& value, bool quoted) const;
    [[nodiscard]] bool areEqual(const Value& a, const Value& b, double fuzz) const;

    // The value as what it should be, or an error as AutoLISP words it.
    [[nodiscard]] double number(const Value& value) const;
    [[nodiscard]] std::int32_t whole(const Value& value) const;
    [[nodiscard]] const std::string& string(const Value& value) const;
    [[nodiscard]] Symbol* symbolIn(const Value& value) const;
    [[nodiscard]] std::vector<Value> items(const Value& value) const; ///< of a proper list
    [[nodiscard]] Point point(const Value& value) const;
    [[nodiscard]] Value fromPoint(const Point& point);
    [[noreturn]] void badType(std::string_view wanted, const Value& value) const;
    [[noreturn]] static void fail(std::string message);

    /// Fails when the program was stopped; for loops that evaluate nothing.
    void checkStop() const;
    [[nodiscard]] Host& host() noexcept { return host_; }
    [[nodiscard]] std::atomic<bool>& stopFlag() noexcept { return stop_; }
    [[nodiscard]] int line() const noexcept { return line_; } ///< that is or was evaluated
    [[nodiscard]] double variable(const char* name, double otherwise);

    /// Errors within do not reach *error*.
    class Catching {
    public:
        explicit Catching(Machine& machine) noexcept : machine_{machine} { ++machine_.catching_; }
        ~Catching() { --machine_.catching_; }
        Catching(const Catching&) = delete;
        Catching& operator=(const Catching&) = delete;

    private:
        Machine& machine_;
    };

    /// From (initget) to the next question.
    struct Conditions {
        int bits{0};
        std::vector<std::string> keywords{};
    };
    Conditions conditions{};
    int loading{0}; ///< files loaded by files
    int errorNumber{0};
    std::map<Table, std::size_t> placeInTable{}; ///< of (tblnext)
    /// With the conditions of (initget), which it uses up.
    [[nodiscard]] Answer ask(Question question);

private:
    class Level;
    void define(std::span<const Builtin> functions);
    [[nodiscard]] Value call(const Function& function, Arguments arguments);
    void tell(Failure& failure);

    Host& host_;
    Limits limits_;
    std::atomic<bool> stop_{false};
    std::atomic<std::size_t> cells_{0};
    mutable int depth_{0};
    int catching_{0};
    bool telling_{false};
    std::size_t stepsLeft_{0}; ///< while *error* runs after a stop
    bool counting_{false};
    int line_{0};
    std::unordered_map<std::string, std::unique_ptr<Symbol>> symbols_{};
    Symbol* t_{nullptr};
    Symbol* silent_{nullptr};
    Symbol* error_{nullptr};
    Symbol* lambda_{nullptr};
    Maker maker_{};
};

[[nodiscard]] std::span<const Builtin> specialForms();
[[nodiscard]] std::span<const Builtin> numberFunctions();
[[nodiscard]] std::span<const Builtin> listFunctions();
[[nodiscard]] std::span<const Builtin> textFunctions();
[[nodiscard]] std::span<const Builtin> conversions();
[[nodiscard]] std::span<const Builtin> fileFunctions();
[[nodiscard]] std::span<const Builtin> drawingFunctions();
[[nodiscard]] std::span<const Builtin> objectFunctions();
[[nodiscard]] std::span<const Builtin> systemFunctions();
[[nodiscard]] std::span<const Builtin> curveFunctions();
[[nodiscard]] std::array<std::span<const Builtin>, 10> allFunctions();

/// A list of pairs as (entget) gives it.
[[nodiscard]] Record recordFrom(Machine& m, const Value& list);

} // namespace pongocad::lisp
