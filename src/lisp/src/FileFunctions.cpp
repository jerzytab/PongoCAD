#include "Machine.hpp"
#include "Utf8.hpp"

#include <array>
#include <filesystem>
#include <string>

namespace pongocad::lisp {

namespace {

File& fileIn(Machine& m, const Value& value) {
    const auto* file = std::get_if<std::shared_ptr<File>>(&value);
    if (file == nullptr) {
        m.badType("streamp", value);
    }
    if (!(*file)->stream.is_open()) {
        Machine::fail("file not open");
    }
    return **file;
}

/// Where printing goes: into the file given after the value, or to the user.
void write(Machine& m, Arguments a, std::size_t file, const std::string& text) {
    if (a.size() > file && !isNil(a[file])) {
        fileIn(m, a[file]).stream.write(text.data(), static_cast<std::streamsize>(text.size()));
    } else {
        m.host().print(text);
    }
}

Value open(Machine& m, Arguments a) {
    const auto& mode = m.string(a[1]);
    const auto how = mode == "r" || mode == "R"   ? std::ios::in
                     : mode == "w" || mode == "W" ? std::ios::out | std::ios::trunc
                     : mode == "a" || mode == "A" ? std::ios::out | std::ios::app
                                                  : std::ios::openmode{};
    if (how == std::ios::openmode{}) {
        Machine::fail("bad argument value: open mode");
    }
    const auto& name = m.string(a[0]);
    auto out = std::make_shared<File>();
    out->stream.open(std::filesystem::path{std::u8string{name.begin(), name.end()}}, how);
    return out->stream.is_open() ? Value{std::move(out)} : Value{};
}
Value close(Machine& m, Arguments a) {
    fileIn(m, a[0]).stream.close();
    return {};
}

Value readLine(Machine& m, Arguments a) {
    if (a.empty()) {
        Machine::fail("too few arguments"); // from the keyboard: (getstring) is for that
    }
    auto& stream = fileIn(m, a[0]).stream;
    std::string line;
    // By hand, as a damaged file may be one enormous line.
    for (int c = stream.get(); c != std::char_traits<char>::eof(); c = stream.get()) {
        if (c == '\n') {
            return m.text(std::move(line));
        }
        if (c != '\r') {
            line += static_cast<char>(c);
        }
        if (line.size() > kLongestText) {
            Machine::fail("string too long");
        }
    }
    return line.empty() ? Value{} : m.text(std::move(line));
}
Value readChar(Machine& m, Arguments a) {
    const int c = a.empty() ? std::char_traits<char>::eof() : fileIn(m, a[0]).stream.get();
    return c == std::char_traits<char>::eof() ? Value{} : Value{std::int32_t{c}};
}
Value writeLine(Machine& m, Arguments a) {
    write(m, a, 1, m.string(a[0]) + '\n');
    return a[0];
}
Value writeChar(Machine& m, Arguments a) {
    std::string out;
    appendUtf8(out, static_cast<char32_t>(m.whole(a[0])));
    write(m, a, 1, out);
    return a[0];
}

Value princ(Machine& m, Arguments a) {
    if (a.empty()) {
        return m.silence();
    }
    write(m, a, 1, m.printed(a[0], false));
    return a[0];
}
Value prin1(Machine& m, Arguments a) {
    if (a.empty()) {
        return m.silence();
    }
    write(m, a, 1, m.printed(a[0], true));
    return a[0];
}
Value print(Machine& m, Arguments a) {
    if (a.empty()) {
        return m.silence();
    }
    write(m, a, 1, '\n' + m.printed(a[0], true) + ' ');
    return a[0];
}
Value prompt(Machine& m, Arguments a) {
    m.host().print(m.string(a[0]));
    return {};
}
Value newLine(Machine& m, Arguments) {
    m.host().print("\n");
    return {};
}

Value findFile(Machine& m, Arguments a) {
    const auto found = m.host().findFile(m.string(a[0]));
    return found ? m.text(*found) : Value{};
}

class Loading {
public:
    explicit Loading(int& count) : count_{count} { ++count_; }
    ~Loading() { --count_; }
    Loading(const Loading&) = delete;
    Loading& operator=(const Loading&) = delete;

private:
    int& count_;
};

/// The second argument is the answer when it does not work out.
Value load(Machine& m, Arguments a) {
    constexpr int kDeepest = 20;
    const auto& name = m.string(a[0]);
    const auto source = m.loading < kDeepest ? m.host().sourceOf(name) : std::nullopt;
    if (!source) {
        if (a.size() == 2) {
            return listOf(a[1]) != nullptr ? m.evaluate(a[1]) : a[1];
        }
        Machine::fail("LOAD failed: \"" + name + '"');
    }
    const Loading loading{m.loading};
    return m.evaluateSource(*source);
}

constexpr std::array kFunctions{
    Builtin{"OPEN", 2, 3, open},           Builtin{"CLOSE", 1, 1, close},           Builtin{"READ-LINE", 0, 1, readLine},
    Builtin{"READ-CHAR", 0, 1, readChar},  Builtin{"WRITE-LINE", 1, 2, writeLine},  Builtin{"WRITE-CHAR", 1, 2, writeChar},
    Builtin{"PRINC", 0, 2, princ},         Builtin{"PRIN1", 0, 2, prin1},           Builtin{"PRINT", 0, 2, print},
    Builtin{"PROMPT", 1, 1, prompt},       Builtin{"TERPRI", 0, 0, newLine},        Builtin{"FINDFILE", 1, 1, findFile},
    Builtin{"LOAD", 1, 2, load},
};

} // namespace

std::span<const Builtin> fileFunctions() { return kFunctions; }

} // namespace pongocad::lisp
