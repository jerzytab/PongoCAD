// Files, names and the other small things that programs ask the computer for.

#include "Machine.hpp"
#include "Utf8.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <numbers>
#include <numeric>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>

namespace pongocad::lisp {

namespace {

namespace fs = std::filesystem;

fs::path pathOf(const std::string& name) { return fs::path{std::u8string{name.begin(), name.end()}}; }
std::string textOf(const fs::path& path) {
    const auto text = path.u8string();
    return {text.begin(), text.end()};
}

// Names of files: only texts, whether there is such a file or not

/// With * and ?, as in names of files.
bool matchesFileName(std::string_view name, std::string_view pattern) {
    std::size_t n = 0;
    std::size_t p = 0;
    std::size_t star = std::string_view::npos;
    std::size_t retry = 0;
    while (n < name.size()) {
        if (p < pattern.size() && pattern[p] == '*') {
            star = p++;
            retry = n;
        } else if (p < pattern.size() && (pattern[p] == '?' || pattern[p] == name[n])) {
            ++p;
            ++n;
        } else if (star != std::string_view::npos) {
            p = star + 1;
            n = ++retry;
        } else {
            return false;
        }
    }
    return pattern.find_first_not_of('*', p) == std::string_view::npos;
}

/// Where the last part of the path begins.
std::size_t nameStart(const std::string& path) {
    const auto at = path.find_last_of("/\\:");
    return at == std::string::npos ? 0 : at + 1;
}
std::size_t extensionStart(const std::string& path) {
    const auto dot = path.rfind('.');
    return dot == std::string::npos || dot < nameStart(path) ? path.size() : dot;
}
Value fileBase(Machine& m, Arguments a) {
    const auto& path = m.string(a[0]);
    const auto from = nameStart(path);
    return m.text(path.substr(from, extensionStart(path) - from));
}
Value fileExtension(Machine& m, Arguments a) {
    const auto& path = m.string(a[0]);
    const auto from = extensionStart(path);
    return from < path.size() ? m.text(path.substr(from)) : Value{};
}
Value fileFolder(Machine& m, Arguments a) {
    const auto& path = m.string(a[0]);
    auto end = nameStart(path);
    const bool isRoot = end <= 1 || path[end - 1] == ':' || path[end - 2] == ':';
    end -= isRoot ? 0 : 1;
    return m.text(path.substr(0, end));
}

// Files

Value folderFiles(Machine& m, Arguments a) {
    const auto given = [&](std::size_t i) { return a.size() > i && !isNil(a[i]); };
    const auto folder = given(0) ? pathOf(m.string(a[0])) : fs::path{"."};
    const auto pattern = given(1) ? upperCase(m.string(a[1])) : std::string{"*"};
    const auto kind = given(2) ? m.whole(a[2]) : 0; // -1 folders, 1 files, 0 both
    std::vector<std::string> names;
    std::error_code trouble;
    for (auto at = fs::directory_iterator{folder, trouble}; !trouble && at != fs::directory_iterator{}; at.increment(trouble)) {
        m.checkStop();
        std::error_code unknown;
        const bool isFolder = at->is_directory(unknown);
        const auto name = textOf(at->path().filename());
        if ((kind == 0 || (kind < 0) == isFolder) && matchesFileName(upperCase(name), pattern == "*.*" ? "*" : pattern)) {
            names.push_back(name);
        }
    }
    std::ranges::sort(names);
    std::vector<Value> out;
    std::ranges::transform(names, std::back_inserter(out), [&](auto& name) { return m.text(std::move(name)); });
    return m.list(out);
}
Value isFolder(Machine& m, Arguments a) {
    std::error_code trouble;
    return m.truth(fs::is_directory(pathOf(m.string(a[0])), trouble));
}
Value fileSize(Machine& m, Arguments a) {
    std::error_code trouble;
    const auto path = pathOf(m.string(a[0]));
    if (fs::is_directory(path, trouble)) {
        return std::int32_t{0};
    }
    const auto size = fs::file_size(path, trouble);
    constexpr std::uintmax_t kLargestWhole = 2147483647;
    return trouble ? Value{} : size <= kLargestWhole ? Value{static_cast<std::int32_t>(size)} : Value{static_cast<double>(size)};
}
Value deleteFile(Machine& m, Arguments a) {
    std::error_code trouble;
    const auto path = pathOf(m.string(a[0]));
    return m.truth(!fs::is_directory(path, trouble) && fs::remove(path, trouble));
}
Value renameFile(Machine& m, Arguments a) {
    std::error_code trouble;
    const auto to = pathOf(m.string(a[1]));
    if (fs::exists(to, trouble)) {
        return {};
    }
    fs::rename(pathOf(m.string(a[0])), to, trouble);
    return m.truth(!trouble);
}
/// Gives the number of bytes; an existing file only grows, when the third argument says so.
Value copyFile(Machine& m, Arguments a) {
    std::error_code trouble;
    const auto from = pathOf(m.string(a[0]));
    const auto to = pathOf(m.string(a[1]));
    const auto size = fs::file_size(from, trouble);
    if (trouble) {
        return {};
    }
    if (!fs::exists(to, trouble)) {
        fs::copy_file(from, to, trouble);
        return trouble ? Value{} : Value{static_cast<std::int32_t>(std::min<std::uintmax_t>(size, 2147483647))};
    }
    if (a.size() < 3 || isNil(a[2]) || fs::equivalent(from, to, trouble)) {
        return {};
    }
    std::ifstream in{from, std::ios::binary};
    std::ofstream out{to, std::ios::binary | std::ios::app};
    if (size > 0) {
        out << in.rdbuf();
    }
    return in && out ? Value{static_cast<std::int32_t>(std::min<std::uintmax_t>(size, 2147483647))} : Value{};
}
Value makeFolder(Machine& m, Arguments a) {
    std::error_code trouble;
    return m.truth(fs::create_directory(pathOf(m.string(a[0])), trouble));
}

Value getfiled(Machine& m, Arguments a) {
    constexpr int kNew = 1;
    const auto flags = m.whole(a[3]);
    const auto path = m.host().chooseFile({
        .title = m.string(a[0]), .name = m.string(a[1]), .extensions = m.string(a[2]), .isNew = (flags & kNew) != 0,
    });
    return path ? m.text(*path) : Value{};
}
Value getenv(Machine& m, Arguments a) {
    const auto value = m.host().environment(m.string(a[0]));
    return value ? m.text(*value) : Value{};
}

/// The corners of a text, from its insertion point and as if it was not turned.
Value textbox(Machine& m, Arguments a) {
    const auto record = recordFrom(m, a[0]);
    std::optional<std::array<Point, 2>> box;
    m.host().withDrawing([&](Drawing& drawing) { box = drawing.textBox(record); });
    return box ? m.list({m.fromPoint((*box)[0]), m.fromPoint((*box)[1])}) : Value{};
}

// Lists and texts

Value sortTexts(Machine& m, Arguments a) {
    auto items = m.items(a[0]);
    std::ranges::for_each(items, [&](const auto& item) { (void)m.string(item); });
    std::ranges::stable_sort(items, {}, [&](const Value& item) { return upperCase(m.string(item)); });
    return m.list(items);
}
/// The places of the items in order. Merging by hand, as the comparison is the user's and may contradict itself.
Value sortedPlaces(Machine& m, Arguments a) {
    const auto items = m.items(a[0]);
    std::vector<std::size_t> order(items.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::vector<std::size_t> next(order.size());
    for (std::size_t width = 1; width < order.size(); width *= 2) {
        for (std::size_t from = 0; from < order.size(); from += 2 * width) {
            const auto middle = std::min(from + width, order.size());
            const auto end = std::min(from + 2 * width, order.size());
            for (std::size_t left = from, right = middle, out = from; out < end; ++out) {
                const auto isRightFirst = [&] { return !isNil(m.apply(a[1], std::array{items[order[right]], items[order[left]]})); };
                next[out] = left == middle || (right < end && isRightFirst()) ? order[right++] : order[left++];
            }
        }
        order.swap(next);
    }
    std::vector<Value> out;
    std::ranges::transform(order, std::back_inserter(out), [](auto place) { return Value{static_cast<std::int32_t>(place)}; });
    return m.list(out);
}
Value listLength(Machine& m, Arguments a) {
    std::int32_t count = 0;
    Value rest = a[0];
    for (const auto* cell = listOf(rest); cell != nullptr; cell = listOf(rest)) {
        ++count;
        Value next = cell->cdr;
        rest = std::move(next);
    }
    if (!isNil(rest) && count == 0) {
        m.badType("listp", a[0]);
    }
    return isNil(rest) ? Value{count} : Value{};
}
Value letterAt(Machine& m, Arguments a) {
    const auto text = fromUtf8(m.string(a[0]));
    const auto at = m.whole(a[1]);
    if (at < 0 || static_cast<std::size_t>(at) >= text.size()) {
        Machine::fail("bad argument value: position in a string");
    }
    return static_cast<std::int32_t>(text[static_cast<std::size_t>(at)]);
}
Value isGoodName(Machine& m, Arguments a) {
    const auto& name = m.string(a[0]);
    constexpr std::size_t kLongest = 255;
    const bool controls = std::ranges::any_of(name, [](char c) { return static_cast<unsigned char>(c) < ' '; });
    return m.truth(!name.empty() && name.size() <= kLongest && !controls && name.find_first_of("<>/\\\":;?*|,=`") == std::string::npos
        && name.front() != ' ' && name.back() != ' ');
}

struct Unit {
    std::string_view name;
    int kind; ///< only units of one kind go into each other
    double size;
};
constexpr std::array kUnits{
    Unit{"MM", 0, 0.001},      Unit{"MILLIMETER", 0, 0.001}, Unit{"MILLIMETERS", 0, 0.001}, Unit{"CM", 0, 0.01},
    Unit{"CENTIMETER", 0, 0.01}, Unit{"CENTIMETERS", 0, 0.01}, Unit{"M", 0, 1.0},            Unit{"METER", 0, 1.0},
    Unit{"METERS", 0, 1.0},    Unit{"KM", 0, 1000.0},        Unit{"KILOMETER", 0, 1000.0},  Unit{"KILOMETERS", 0, 1000.0},
    Unit{"IN", 0, 0.0254},     Unit{"INCH", 0, 0.0254},      Unit{"INCHES", 0, 0.0254},     Unit{"FT", 0, 0.3048},
    Unit{"FOOT", 0, 0.3048},   Unit{"FEET", 0, 0.3048},      Unit{"YD", 0, 0.9144},         Unit{"YARD", 0, 0.9144},
    Unit{"YARDS", 0, 0.9144},  Unit{"MILE", 0, 1609.344},    Unit{"MILES", 0, 1609.344},    Unit{"RADIAN", 1, 1.0},
    Unit{"RADIANS", 1, 1.0},   Unit{"DEGREE", 1, std::numbers::pi / 180.0}, Unit{"DEGREES", 1, std::numbers::pi / 180.0},
    Unit{"GRAD", 1, std::numbers::pi / 200.0}, Unit{"GRADS", 1, std::numbers::pi / 200.0},
    Unit{"SQ MM", 2, 1e-6},    Unit{"SQ CM", 2, 1e-4},       Unit{"SQ M", 2, 1.0},          Unit{"ARE", 2, 100.0},
    Unit{"HECTARE", 2, 1e4},   Unit{"HECTARES", 2, 1e4},     Unit{"SQ KM", 2, 1e6},         Unit{"SQ IN", 2, 0.00064516},
    Unit{"SQ FT", 2, 0.09290304}, Unit{"ACRE", 2, 4046.8564224}, Unit{"ACRES", 2, 4046.8564224},
};
Value convertUnits(Machine& m, Arguments a) {
    const auto find = [&](const Value& value) { return std::ranges::find(kUnits, upperCase(m.string(value)), &Unit::name); };
    const auto* from = find(a[1]);
    const auto* to = find(a[2]);
    if (from == kUnits.end() || to == kUnits.end() || from->kind != to->kind) {
        return {};
    }
    const double factor = from->size / to->size;
    if (listOf(a[0]) != nullptr) {
        auto point = m.point(a[0]);
        std::ranges::for_each(point, [&](double& one) { one *= factor; });
        return m.fromPoint(point);
    }
    return m.number(a[0]) * factor;
}

Value version(Machine& m, Arguments) { return m.text("PongoCAD AutoLISP"); }
Value nothing(Machine&, Arguments) { return {}; }
Value yes(Machine& m, Arguments) { return m.truth(true); }
/// There are no dictionaries in the drawing: the root of them is empty.
Value dictionaries(Machine&, Arguments) { return ObjectName{}; }

constexpr std::array kFunctions{
    Builtin{"VL-FILENAME-BASE", 1, 1, fileBase},
    Builtin{"VL-FILENAME-EXTENSION", 1, 1, fileExtension},
    Builtin{"VL-FILENAME-DIRECTORY", 1, 1, fileFolder},
    Builtin{"VL-DIRECTORY-FILES", 0, 3, folderFiles},
    Builtin{"VL-FILE-DIRECTORY-P", 1, 1, isFolder},
    Builtin{"VL-FILE-SIZE", 1, 1, fileSize},
    Builtin{"VL-FILE-DELETE", 1, 1, deleteFile},
    Builtin{"VL-FILE-RENAME", 2, 2, renameFile},
    Builtin{"VL-FILE-COPY", 2, 3, copyFile},
    Builtin{"VL-MKDIR", 1, 1, makeFolder},
    Builtin{"GETFILED", 4, 4, getfiled},
    Builtin{"TEXTBOX", 1, 1, textbox},
    Builtin{"GETENV", 1, 1, getenv},
    Builtin{"ACAD_STRLSORT", 1, 1, sortTexts},
    Builtin{"VL-SORT-I", 2, 2, sortedPlaces},
    Builtin{"VL-LIST-LENGTH", 1, 1, listLength},
    Builtin{"VL-STRING-ELT", 2, 2, letterAt},
    Builtin{"SNVALID", 1, 2, isGoodName},
    Builtin{"CVUNIT", 3, 3, convertUnits},
    Builtin{"VER", 0, 0, version},
    Builtin{"NAMEDOBJDICT", 0, 0, dictionaries},
    Builtin{"DICTSEARCH", 2, 3, nothing},
    Builtin{"DICTNEXT", 1, 2, nothing},
    Builtin{"SETFUNHELP", 1, 4, nothing},
    Builtin{"INITDIA", 0, 1, nothing},
    Builtin{"*PUSH-ERROR-USING-COMMAND*", 0, 0, yes},
    Builtin{"*PUSH-ERROR-USING-STACK*", 0, 0, yes},
    Builtin{"*POP-ERROR-MODE*", 0, 0, yes},
};

} // namespace

std::span<const Builtin> systemFunctions() { return kFunctions; }

} // namespace pongocad::lisp
