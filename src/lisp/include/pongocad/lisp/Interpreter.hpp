#pragma once

#include <pongocad/lisp/Host.hpp>

#include <atomic>
#include <cstddef>
#include <expected>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::lisp {

struct Limits {
    int depth{600};                ///< of expressions within expressions, for the stack of the thread
    std::size_t cells{10'000'000}; ///< of all lists together
};

struct Failure {
    enum class Kind { Syntax, NoFunction, Wrong, Refused, Stopped, Quit };
    Kind kind{Kind::Wrong};
    std::string message{}; ///< as AutoLISP words it, so that programs can compare it; for Refused as the host did
    std::string subject{}; ///< the name of the missing function
    int line{0};           ///< in the file; 0 when it is not known
    bool told{false};      ///< the program has its own *error* function, which has run
};

/// A command that a file would add with (defun C:NAME …).
struct CommandFound {
    std::string name{};
    std::string title{}; ///< the comment right above, or empty
};

/// AutoLISP, as far as it concerns a flat drawing (ADR 0156). Functions and variables stay from one call to the next. It is used by
/// one thread at a time; only stop() may come from another.
class Interpreter {
public:
    explicit Interpreter(Host& host, Limits limits = {});
    ~Interpreter();
    Interpreter(const Interpreter&) = delete;
    Interpreter& operator=(const Interpreter&) = delete;

    /// Evaluates everything in the text and gives the last value as it would be printed.
    [[nodiscard]] std::expected<std::string, Failure> run(std::string_view source);
    /// Calls the function C:NAME.
    [[nodiscard]] std::expected<std::string, Failure> runCommand(std::string_view name);
    [[nodiscard]] bool hasCommand(std::string_view name) const;
    /// Ends what is running with Failure::Kind::Stopped, also when it has not begun yet. ready() lets it run again.
    void stop() noexcept;
    void ready() noexcept;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

/// Of all functions that are built in, in upper case.
[[nodiscard]] std::vector<std::string_view> functionNames();

/// Without running anything.
[[nodiscard]] std::expected<std::vector<CommandFound>, Failure> commandsIn(std::string_view source);

} // namespace pongocad::lisp
