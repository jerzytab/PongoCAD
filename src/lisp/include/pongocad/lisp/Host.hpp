#pragma once

#include <pongocad/lisp/Drawing.hpp>
#include <pongocad/lisp/Value.hpp>

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace pongocad::lisp {

/// A question of (getpoint) and its companions. Points are in the coordinate system of the user.
struct Question {
    enum class Kind { Point, Corner, Distance, Angle, Real, Integer, Text, Keyword, Object, Objects };
    Kind kind{Kind::Point};
    std::string prompt{};
    std::optional<Point> base{};
    std::vector<std::string> keywords{}; ///< as in (initget): capitals are what has to be typed
    bool needsAnswer{false};             ///< Enter alone is not taken
    bool notZero{false};
    bool notNegative{false};
    bool anyText{false}; ///< what is not understood is an answer too
    bool oneObject{false}; ///< of Objects: the first ones selected are all
};

/// An object, perhaps with the place where it was pointed at.
struct Pointed {
    ObjectName object{};
    std::optional<Point> at{};
};
/// Nothing for Enter; a text is a keyword, or the answer to a question for one. A point where no object is answers a
/// question for one.
using Answer = std::variant<std::monostate, Point, double, std::string, Pointed, std::vector<ObjectName>>;

/// A question of (getfiled).
struct FileQuestion {
    std::string title{};
    std::string name{};       ///< proposed, maybe with its folder
    std::string extensions{}; ///< "txt;csv"
    bool isNew{false};        ///< to be written
};

struct Pause {};
/// What (command) gives to a command, as if it was typed or pointed at.
using CommandInput = std::variant<std::string, double, Point, Pointed, Pause, std::vector<ObjectName>>;

using Variable = std::variant<std::monostate, std::int32_t, double, std::string, Point>;

/// The user stopped the program.
struct Stopped {};
/// The host could not do it; `message` is for the user, in their language.
struct Refused {
    std::string message;
};

/// The program that the interpreter works in. Every call may wait for the user, and may throw Stopped or Refused.
class Host {
public:
    Host() = default;
    virtual ~Host() = default;
    Host(const Host&) = delete;
    Host& operator=(const Host&) = delete;

    virtual void print(std::string_view text) = 0;
    [[nodiscard]] virtual Answer ask(const Question& question) = 0;
    /// No inputs: gives up the running command.
    virtual void command(const std::vector<CommandInput>& inputs) = 0;
    [[nodiscard]] virtual Variable variable(const std::string& name) = 0;
    /// False when there is no such variable or it cannot be set so.
    [[nodiscard]] virtual bool setVariable(const std::string& name, const Variable& value) = 0;
    [[nodiscard]] virtual std::optional<ObjectName> lastObject() = 0;
    /// Works on the drawing, at once.
    virtual void withDrawing(const std::function<void(Drawing&)>& work) = 0;
    /// Nothing when the user gives up.
    [[nodiscard]] virtual std::optional<std::string> chooseFile(const FileQuestion& question) = 0;
    /// A variable of the system.
    [[nodiscard]] virtual std::optional<std::string> environment(const std::string& name) = 0;
    virtual void alert(std::string_view text) = 0;
    /// The full path of a file, sought beside the file that is running too.
    [[nodiscard]] virtual std::optional<std::string> findFile(const std::string& name) = 0;
    /// The text of another file with functions, in UTF-8.
    [[nodiscard]] virtual std::optional<std::string> sourceOf(const std::string& name) = 0;
};

} // namespace pongocad::lisp
