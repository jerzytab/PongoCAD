// What needs the drawing or the user.

#include "Machine.hpp"
#include "Utf8.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace pongocad::lisp {

namespace {

enum InitgetBit : int { kNotEmpty = 1, kNotZero = 2, kNotNegative = 4, kAnyText = 128 };

Value initget(Machine& m, Arguments a) {
    Machine::Conditions out;
    for (const auto& one : a) {
        if (std::holds_alternative<std::int32_t>(one)) {
            out.bits = m.whole(one);
            continue;
        }
        const auto& words = m.string(one);
        for (std::size_t at = 0; at < words.size();) {
            const auto end = std::min(words.find(' ', at), words.size());
            if (end > at) {
                out.keywords.push_back(words.substr(at, end - at));
            }
            at = end + 1;
        }
    }
    m.conditions = std::move(out);
    return {};
}

/// What stands before a point and what after it: ([base] [prompt]).
void readArguments(Machine& m, Arguments a, Question& question) {
    for (const auto& one : a) {
        if (std::holds_alternative<Text>(one)) {
            question.prompt = m.string(one);
        } else if (!isNil(one)) {
            question.base = m.point(one);
        }
    }
}

/// (initget "Tak Nie _Yes No"): what follows the underline is what the program gets.
struct Keywords {
    std::vector<std::string> shown{};
    std::vector<std::string> meant{};
};
Keywords keywordsOf(std::vector<std::string> words) {
    const auto global = std::ranges::find_if(words, [](const auto& word) { return word.starts_with('_') && word.size() > 1; });
    if (global == words.begin() || std::distance(words.begin(), global) != std::distance(global, words.end())) {
        for (auto& word : words) {
            word.erase(0, word.starts_with('_') ? 1 : 0);
        }
        return {words, words};
    }
    Keywords out{{words.begin(), global}, {global, words.end()}};
    out.meant.front().erase(0, 1);
    return out;
}

Answer ask(Machine& m, Question question) {
    const auto conditions = std::exchange(m.conditions, {});
    const auto keywords = keywordsOf(conditions.keywords);
    question.keywords = keywords.shown;
    question.needsAnswer = (conditions.bits & kNotEmpty) != 0;
    question.notZero = (conditions.bits & kNotZero) != 0;
    question.notNegative = (conditions.bits & kNotNegative) != 0;
    question.anyText = (conditions.bits & kAnyText) != 0;
    if (question.kind == Question::Kind::Keyword && question.keywords.empty()) {
        Machine::fail("no keywords for GETKWORD");
    }
    auto out = m.host().ask(question);
    if (auto* text = std::get_if<std::string>(&out); text != nullptr && question.kind != Question::Kind::Text) {
        if (const auto at = std::ranges::find(keywords.shown, *text); at != keywords.shown.end()) {
            *text = keywords.meant[static_cast<std::size_t>(at - keywords.shown.begin())];
        }
        *text = text->substr(0, text->find(','));
    }
    return out;
}

Value valueOf(Machine& m, const Answer& answer) {
    if (const auto* point = std::get_if<Point>(&answer)) {
        return m.fromPoint(*point);
    }
    if (const auto* number = std::get_if<double>(&answer)) {
        return *number;
    }
    const auto* text = std::get_if<std::string>(&answer);
    return text != nullptr ? m.text(*text) : Value{};
}

template <Question::Kind kind>
Value get(Machine& m, Arguments a) {
    Question question{.kind = kind};
    readArguments(m, a, question);
    return valueOf(m, ask(m, std::move(question)));
}
Value getInteger(Machine& m, Arguments a) {
    Question question{.kind = Question::Kind::Integer};
    readArguments(m, a, question);
    const auto answer = ask(m, std::move(question));
    const auto* number = std::get_if<double>(&answer);
    return number != nullptr ? Value{static_cast<std::int32_t>(std::clamp(std::round(*number), -2147483648.0, 2147483647.0))} : valueOf(m, answer);
}
/// ([may have spaces] [prompt]); Enter gives an empty text.
Value getString(Machine& m, Arguments a) {
    Question question{.kind = Question::Kind::Text};
    if (!a.empty() && std::holds_alternative<Text>(a.back())) {
        question.prompt = m.string(a.back());
    }
    const auto answer = m.host().ask(question);
    const auto* text = std::get_if<std::string>(&answer);
    return m.text(text != nullptr ? *text : std::string{});
}

CommandInput inputOf(Machine& m, const Value& value) {
    if (const auto* text = std::get_if<Text>(&value)) {
        return **text == "\\" ? CommandInput{Pause{}} : CommandInput{**text};
    }
    if (const auto* name = std::get_if<ObjectName>(&value)) {
        return Pointed{*name};
    }
    if (const auto* list = listOf(value)) {
        // (list object point), as (entsel) gives it, points at the object there.
        if (const auto* name = std::get_if<ObjectName>(&list->car)) {
            const auto* at = listOf(list->cdr);
            return Pointed{*name, at != nullptr ? std::optional{m.point(at->car)} : std::nullopt};
        }
        return m.point(value);
    }
    return m.number(value);
}

Value command(Machine& m, Arguments a) {
    std::vector<CommandInput> inputs;
    for (const auto& one : a) {
        if (isNil(one)) { // gives up what runs
            m.host().command(inputs);
            if (!inputs.empty()) {
                m.host().command({});
            }
            inputs.clear();
            if (&one == &a.back()) {
                return {};
            }
            continue;
        }
        inputs.push_back(inputOf(m, one));
    }
    m.host().command(inputs);
    return {};
}
Value commandDone(Machine& m, Arguments a) {
    (void)command(m, a);
    return m.truth(true);
}

Value getvar(Machine& m, Arguments a) {
    const auto name = std::holds_alternative<Symbol*>(a[0]) ? m.symbolIn(a[0])->name : upperCase(m.string(a[0]));
    if (name == "ERRNO") {
        return std::int32_t{m.errorNumber};
    }
    const auto value = m.host().variable(name);
    if (const auto* whole = std::get_if<std::int32_t>(&value)) {
        return *whole;
    }
    if (const auto* real = std::get_if<double>(&value)) {
        return *real;
    }
    if (const auto* text = std::get_if<std::string>(&value)) {
        return m.text(*text);
    }
    const auto* point = std::get_if<Point>(&value);
    return point != nullptr ? m.fromPoint(*point) : Value{};
}
Value setvar(Machine& m, Arguments a) {
    const auto name = std::holds_alternative<Symbol*>(a[0]) ? m.symbolIn(a[0])->name : upperCase(m.string(a[0]));
    Variable value;
    if (const auto* whole = std::get_if<std::int32_t>(&a[1])) {
        value = *whole;
    } else if (const auto* text = std::get_if<Text>(&a[1])) {
        value = **text;
    } else if (listOf(a[1]) != nullptr) {
        value = m.point(a[1]);
    } else {
        value = m.number(a[1]);
    }
    if (name == "ERRNO") {
        m.errorNumber = m.whole(a[1]);
    } else if (!m.host().setVariable(name, value)) {
        Machine::fail("AutoCAD variable setting rejected: \"" + name + "\" " + m.printed(a[1], true));
    }
    return a[1];
}

Value entlast(Machine& m, Arguments) {
    const auto last = m.host().lastObject();
    return last ? Value{*last} : Value{};
}
Value alert(Machine& m, Arguments a) {
    m.host().alert(m.string(a[0]));
    return {};
}
Value quit(Machine&, Arguments) { throw Failure{.kind = Failure::Kind::Quit, .message = "quit / exit abort"}; }
/// Old windows and the preparing of Visual LISP: there is nothing to do.
Value nothing(Machine&, Arguments) { return {}; }

constexpr std::array kFunctions{
    Builtin{"INITGET", 0, 2, initget},
    Builtin{"GETPOINT", 0, 2, get<Question::Kind::Point>},
    Builtin{"GETCORNER", 1, 2, get<Question::Kind::Corner>},
    Builtin{"GETDIST", 0, 2, get<Question::Kind::Distance>},
    Builtin{"GETANGLE", 0, 2, get<Question::Kind::Angle>},
    Builtin{"GETORIENT", 0, 2, get<Question::Kind::Angle>},
    Builtin{"GETREAL", 0, 1, get<Question::Kind::Real>},
    Builtin{"GETKWORD", 0, 1, get<Question::Kind::Keyword>},
    Builtin{"GETINT", 0, 1, getInteger},
    Builtin{"GETSTRING", 0, 2, getString},
    Builtin{"COMMAND", 0, kAny, command},
    Builtin{"COMMAND-S", 0, kAny, command},
    Builtin{"VL-CMDF", 0, kAny, commandDone},
    Builtin{"GETVAR", 1, 1, getvar},
    Builtin{"SETVAR", 2, 2, setvar},
    Builtin{"ENTLAST", 0, 0, entlast},
    Builtin{"ALERT", 1, 1, alert},
    Builtin{"EXIT", 0, 0, quit},
    Builtin{"QUIT", 0, 0, quit},
    Builtin{"TEXTSCR", 0, 0, nothing},
    Builtin{"GRAPHSCR", 0, 0, nothing},
    Builtin{"TEXTPAGE", 0, 0, nothing},
    Builtin{"REDRAW", 0, 2, nothing},
    Builtin{"VL-LOAD-COM", 0, 0, nothing},
};

} // namespace

std::span<const Builtin> drawingFunctions() { return kFunctions; }

} // namespace pongocad::lisp
