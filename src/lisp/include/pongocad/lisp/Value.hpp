#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <memory>
#include <string>
#include <variant>
#include <vector>

namespace pongocad::lisp {

struct Cons;
struct Symbol;
struct Function;
struct Builtin;
struct File;
struct Caught;

/// The name of an object of the drawing (ENAME).
struct ObjectName {
    std::uint64_t id{0};
    std::uint32_t part{0}; ///< of an insert: its attributes from 1, then the end of them
    /// Where the id counts: 0 the drawing, 1 the layers, from 2 the objects of blocks by the place of the block.
    std::uint32_t where{0};

    static constexpr std::uint32_t kLayers = 1;
    static constexpr std::uint32_t kBlocks = 2;
    [[nodiscard]] bool operator==(const ObjectName&) const = default;
};

/// What (ssget) gives; (ssadd) and (ssdel) change it.
struct Selection {
    std::vector<ObjectName> objects{};
};

using ConsPtr = std::shared_ptr<Cons>;
using Text = std::shared_ptr<const std::string>;

/// What AutoLISP works with. The empty alternative is nil. Lists are never changed once made, so they cannot run in circles.
using Value = std::variant<
    std::monostate, std::int32_t, double, Text, Symbol*, ConsPtr, std::shared_ptr<const Function>, const Builtin*, ObjectName, std::shared_ptr<File>,
    std::shared_ptr<const Caught>, std::shared_ptr<Selection>>;

struct Cons {
    Value car{};
    Value cdr{};
    int line{0};                             ///< where it is in the file; 0 for one that was computed
    std::atomic<std::size_t>* live{nullptr}; ///< how many there are, to be counted down

    Cons() = default;
    ~Cons(); ///< not one within another: a long list would need too much of the stack
    Cons(const Cons&) = delete;
    Cons& operator=(const Cons&) = delete;
};

/// Variables and functions share their names. Those of a function hide the ones of its callers while it runs.
struct Symbol {
    std::string name{}; ///< upper case
    Value value{};
};

struct Function {
    std::string name{}; ///< empty for a lambda
    std::vector<Symbol*> parameters{};
    std::vector<Symbol*> locals{};
    Value body{};
};

struct File {
    std::fstream stream{};
};

/// What vl-catch-all-apply gives back in place of a value.
struct Caught {
    std::string message{};
};

[[nodiscard]] inline bool isNil(const Value& value) noexcept { return std::holds_alternative<std::monostate>(value); }
/// The list, or null when it is something else.
[[nodiscard]] inline const Cons* listOf(const Value& value) noexcept {
    const auto* list = std::get_if<ConsPtr>(&value);
    return list != nullptr ? list->get() : nullptr;
}

} // namespace pongocad::lisp
