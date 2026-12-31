// Reading, selecting and changing the objects of the drawing.

#include "Machine.hpp"
#include "Utf8.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace pongocad::lisp {

namespace {

constexpr int kNothingPicked = 7;  ///< values of ERRNO
constexpr int kOnlyEnter = 52;

using Set = std::shared_ptr<Selection>;

template <typename Out, typename Work>
Out inDrawing(Machine& m, Work work) {
    Out out{};
    m.host().withDrawing([&](Drawing& drawing) { out = work(drawing); });
    return out;
}

/// The value, or the reason of the drawing as an error.
template <typename Out, typename Work>
Out tried(Machine& m, Work work) {
    auto out = inDrawing<std::expected<Out, std::string>>(m, work);
    if (!out) {
        throw Refused{out.error()};
    }
    return *out;
}

ObjectName objectIn(Machine& m, const Value& value) {
    const auto* name = std::get_if<ObjectName>(&value);
    if (name == nullptr) {
        m.badType("lentityp", value);
    }
    return *name;
}
const Set& setIn(Machine& m, const Value& value) {
    const auto* set = std::get_if<Set>(&value);
    if (set == nullptr) {
        m.badType("lselsetp", value);
    }
    return *set;
}
Value nameOrNothing(const std::optional<ObjectName>& name) { return name ? Value{*name} : Value{}; }
Value setOrNothing(std::vector<ObjectName> objects) {
    return objects.empty() ? Value{} : Value{std::make_shared<Selection>(Selection{std::move(objects)})};
}

// Lists of pairs

Value listFrom(Machine& m, const Record& record) {
    std::vector<Value> out;
    out.reserve(record.size());
    for (const auto& [code, value] : record) {
        const Value key{std::int32_t{code}};
        const auto pair = [&](Value last) { out.emplace_back(m.cons(key, std::move(last))); };
        if (const auto* point = std::get_if<Point>(&value)) {
            pair(m.fromPoint(*point));
        } else if (const auto* flat = std::get_if<FlatPoint>(&value)) {
            pair(m.list({Value{(*flat)[0]}, Value{(*flat)[1]}}));
        } else if (const auto* text = std::get_if<std::string>(&value)) {
            pair(m.text(*text));
        } else if (const auto* name = std::get_if<ObjectName>(&value)) {
            pair(*name);
        } else if (const auto* real = std::get_if<double>(&value)) {
            pair(*real);
        } else {
            pair(std::get<std::int32_t>(value));
        }
    }
    return m.list(out);
}

Record recordFrom(Machine& m, const Value& list) {
    Record out;
    for (const auto& item : m.items(list)) {
        const auto* pair = listOf(item);
        if (pair == nullptr) {
            m.badType("consp", item);
        }
        Group group{.code = m.whole(pair->car)};
        const auto& value = pair->cdr;
        if (const auto* text = std::get_if<Text>(&value)) {
            group.value = **text;
        } else if (const auto* name = std::get_if<ObjectName>(&value)) {
            group.value = *name;
        } else if (const auto* whole = std::get_if<std::int32_t>(&value)) {
            group.value = *whole;
        } else if (const auto* real = std::get_if<double>(&value)) {
            group.value = *real;
        } else if (listOf(value) != nullptr && group.code != -3) {
            group.value = m.point(value);
        } else if (group.code != -3) {
            m.badType("value of a DXF group", item);
        }
        out.push_back(std::move(group));
    }
    return out;
}

// One object

Value entget(Machine& m, Arguments a) {
    const auto name = objectIn(m, a[0]);
    const auto record = inDrawing<std::optional<Record>>(m, [&](Drawing& d) { return d.record(name); });
    return record ? listFrom(m, *record) : Value{};
}
Value entnext(Machine& m, Arguments a) {
    const auto from = a.empty() || isNil(a[0]) ? std::nullopt : std::optional{objectIn(m, a[0])};
    return nameOrNothing(inDrawing<std::optional<ObjectName>>(m, [&](Drawing& d) { return d.next(from); }));
}
Value entlast(Machine& m, Arguments) { return nameOrNothing(m.host().lastObject()); }
Value handent(Machine& m, Arguments a) {
    const auto handle = m.string(a[0]);
    return nameOrNothing(inDrawing<std::optional<ObjectName>>(m, [&](Drawing& d) { return d.withHandle(handle); }));
}
Value entdel(Machine& m, Arguments a) {
    const auto name = objectIn(m, a[0]);
    return inDrawing<bool>(m, [&](Drawing& d) { return d.eraseOrRestore(name); }) ? a[0] : Value{};
}
Value entupd(Machine& m, Arguments a) { return objectIn(m, a[0]); }
Value entmod(Machine& m, Arguments a) {
    const auto record = recordFrom(m, a[0]);
    return tried<bool>(m, [&](Drawing& d) { return d.change(record); }) ? a[0] : Value{};
}
template <bool wantsName>
Value entmake(Machine& m, Arguments a) {
    if (a.empty() || isNil(a[0])) {
        return {};
    }
    const auto record = recordFrom(m, a[0]);
    const auto made = tried<Drawing::Made>(m, [&](Drawing& d) { return d.make(record); });
    if (!made.good) {
        return {};
    }
    return wantsName ? nameOrNothing(made.made) : a[0];
}

template <bool deep>
Value entsel(Machine& m, Arguments a) {
    Question question{.kind = Question::Kind::Object, .prompt = a.empty() || isNil(a[0]) ? std::string{} : m.string(a[0])};
    const auto answer = m.ask(std::move(question));
    if (const auto* word = std::get_if<std::string>(&answer)) {
        return m.text(*word);
    }
    const auto* picked = std::get_if<Pointed>(&answer);
    if (picked == nullptr) {
        m.errorNumber = std::holds_alternative<Point>(answer) ? kNothingPicked : kOnlyEnter;
        return {};
    }
    const auto at = m.fromPoint(picked->at.value_or(Point{}));
    if constexpr (deep) {
        const auto part = inDrawing<std::optional<PointedPart>>(m, [&](Drawing& d) { return d.partAt(picked->object, picked->at.value_or(Point{})); });
        if (part && part->attribute) {
            return m.list({Value{part->part}, at});
        }
        if (part) {
            std::vector<Value> rows;
            for (const auto& row : part->matrix) {
                rows.push_back(m.fromPoint(row));
            }
            return m.list({Value{part->part}, at, m.list(rows), m.list({Value{picked->object}})});
        }
    }
    return m.list({Value{picked->object}, at});
}

// Selection sets

std::vector<Point> pointsIn(Machine& m, const Value& list) {
    std::vector<Point> out;
    for (const auto& one : m.items(list)) {
        out.push_back(m.point(one));
    }
    return out;
}

/// "_+.:E:S" and "_X:L" to the way of selecting and whether one object is enough.
struct Mode {
    std::string way{};
    bool single{false};
};
Mode modeOf(std::string text) {
    text = upperCase(text);
    Mode out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] == ':' && i + 1 < text.size()) {
            ++i;
            out.single = out.single || text[i] == 'S';
        } else if (text[i] != '_' && text[i] != '+' && text[i] != '.') {
            out.way += text[i];
        }
    }
    return out;
}

Value selectByUser(Machine& m, bool single, const Record& filter) {
    const auto answer = m.host().ask(Question{.kind = Question::Kind::Objects, .oneObject = single});
    const auto* chosen = std::get_if<std::vector<ObjectName>>(&answer);
    if (chosen == nullptr) {
        m.errorNumber = kOnlyEnter;
        return {};
    }
    return setOrNothing(inDrawing<std::vector<ObjectName>>(m, [&](Drawing& d) {
        std::vector<ObjectName> out;
        std::ranges::copy_if(*chosen, std::back_inserter(out), [&](const auto& one) {
            const auto record = filter.empty() ? std::nullopt : d.record(one);
            return filter.empty() || (record && passes(*record, filter));
        });
        return out;
    }));
}

Value ssget(Machine& m, Arguments a) {
    using How = Selecting::How;
    std::size_t at = 0;
    Mode mode;
    if (!a.empty() && std::holds_alternative<Text>(a[0])) {
        mode = modeOf(m.string(a[0]));
        at = 1;
    }
    Selecting what;
    const auto takeFilter = [&] {
        if (at < a.size() && !isNil(a[at])) {
            what.filter = recordFrom(m, a[at]);
        }
    };
    const auto takePoints = [&](How how, bool list) {
        const std::size_t count = list ? 1 : 2;
        if (a.size() < at + count) {
            Machine::fail("too few arguments");
        }
        what.how = how;
        what.points = list ? pointsIn(m, a[at]) : std::vector{m.point(a[at]), m.point(a[at + 1])};
        at += count;
    };
    const auto& way = mode.way;
    if (way.empty() || way == "E") {
        const auto* first = at < a.size() ? listOf(a[at]) : nullptr;
        if (first == nullptr || listOf(first->car) != nullptr) { // no point: a filter at most
            takeFilter();
            return selectByUser(m, mode.single, what.filter);
        }
        what.how = How::At;
        what.points = {m.point(a[at++])};
    } else if (way == "X" || way == "A" || way == "ALL") {
        what.how = How::All;
        what.editable = way != "X";
    } else if (way == "W" || way == "C") {
        takePoints(way == "W" ? How::Window : How::Crossing, false);
    } else if (way == "WP" || way == "CP") {
        takePoints(way == "WP" ? How::InPolygon : How::CrossingPolygon, true);
    } else if (way == "F") {
        takePoints(How::Fence, true);
    } else if (way == "L" || way == "P" || way == "I") {
        what.how = way == "L" ? How::Last : way == "P" ? How::Previous : How::Implied;
    } else {
        Machine::fail("bad SSGET mode string");
    }
    takeFilter();
    return setOrNothing(inDrawing<std::vector<ObjectName>>(m, [&](Drawing& d) { return d.select(what); }));
}

Value sslength(Machine& m, Arguments a) { return static_cast<std::int32_t>(setIn(m, a[0])->objects.size()); }
Value ssname(Machine& m, Arguments a) {
    const auto& objects = setIn(m, a[0])->objects;
    const double index = m.number(a[1]);
    return index >= 0.0 && index < static_cast<double>(objects.size()) ? Value{objects[static_cast<std::size_t>(index)]} : Value{};
}
Value ssmemb(Machine& m, Arguments a) { return std::ranges::contains(setIn(m, a[1])->objects, objectIn(m, a[0])) ? a[0] : Value{}; }
Value ssadd(Machine& m, Arguments a) {
    if (a.size() < 2 || isNil(a[1])) {
        auto set = std::make_shared<Selection>();
        if (!a.empty() && !isNil(a[0])) {
            set->objects.push_back(objectIn(m, a[0]));
        }
        return set;
    }
    const auto& set = setIn(m, a[1]);
    const auto name = objectIn(m, a[0]);
    if (!std::ranges::contains(set->objects, name)) {
        set->objects.push_back(name);
    }
    return a[1];
}
Value ssdel(Machine& m, Arguments a) { return std::erase(setIn(m, a[1])->objects, objectIn(m, a[0])) > 0 ? a[1] : Value{}; }
Value sssetfirst(Machine& m, Arguments a) {
    const auto& set = a.back();
    const auto objects = isNil(set) ? std::vector<ObjectName>{} : setIn(m, set)->objects;
    m.host().withDrawing([&](Drawing& d) { d.setSelected(objects); });
    return m.list({Value{}, set});
}
Value ssgetfirst(Machine& m, Arguments) {
    auto now = inDrawing<std::vector<ObjectName>>(m, [](Drawing& d) { return d.select({.how = Selecting::How::Implied}); });
    return m.list({Value{}, setOrNothing(std::move(now))});
}

// Tables

Table tableIn(Machine& m, const Value& value) {
    constexpr std::array<std::pair<std::string_view, Table>, 9> kTables{{
        {"LAYER", Table::Layers}, {"LTYPE", Table::Linetypes}, {"STYLE", Table::TextStyles}, {"DIMSTYLE", Table::DimensionStyles},
        {"BLOCK", Table::Blocks}, {"VIEW", Table::Views}, {"UCS", Table::Other}, {"APPID", Table::Other}, {"VPORT", Table::Other},
    }};
    const auto name = upperCase(m.string(value));
    const auto* at = std::ranges::find(kTables, name, &std::pair<std::string_view, Table>::first);
    if (at == kTables.end()) {
        Machine::fail("bad table name: " + name);
    }
    return at->second;
}

Value entryValue(Machine& m, Table table, const std::string& name) {
    const auto record = inDrawing<std::optional<Record>>(m, [&](Drawing& d) { return d.entry(table, name); });
    return record ? listFrom(m, *record) : Value{};
}
Value tblsearch(Machine& m, Arguments a) {
    const auto table = tableIn(m, a[0]);
    const auto name = m.string(a[1]);
    if (a.size() == 3 && !isNil(a[2])) { // (tblnext) goes on from it
        const auto names = inDrawing<std::vector<std::string>>(m, [&](Drawing& d) { return d.namesIn(table); });
        const auto at = std::ranges::find(names, upperCase(name), [](const auto& one) { return upperCase(one); });
        m.placeInTable[table] = static_cast<std::size_t>(at - names.begin()) + 1;
    }
    return entryValue(m, table, name);
}
Value tblnext(Machine& m, Arguments a) {
    const auto table = tableIn(m, a[0]);
    auto& place = m.placeInTable[table];
    place = a.size() == 2 && !isNil(a[1]) ? 0 : place;
    const auto names = inDrawing<std::vector<std::string>>(m, [&](Drawing& d) { return d.namesIn(table); });
    return place < names.size() ? entryValue(m, table, names[place++]) : Value{};
}
Value tblobjname(Machine& m, Arguments a) {
    const auto table = tableIn(m, a[0]);
    const auto name = m.string(a[1]);
    return nameOrNothing(inDrawing<std::optional<ObjectName>>(m, [&](Drawing& d) { return d.entryObject(table, name); }));
}
/// From one coordinate system to another: 0 the world, 1 the user's. Those of objects and of the screen are the world's.
Value trans(Machine& m, Arguments a) {
    const auto isUser = [](const Value& system) {
        const auto* number = std::get_if<std::int32_t>(&system);
        return number != nullptr && *number == 1;
    };
    auto point = m.point(a[0]);
    const bool from = isUser(a[1]);
    if (from == isUser(a[2])) {
        return m.fromPoint(point);
    }
    const auto read = [&](const char* name) {
        const auto value = m.host().variable(name);
        const auto* found = std::get_if<Point>(&value);
        return found != nullptr ? *found : Point{};
    };
    const auto axis = read("UCSXDIR");
    const auto origin = a.size() == 4 && !isNil(a[3]) ? Point{} : read("UCSORG"); // a displacement has no place
    const double x = from ? point[0] : point[0] - origin[0];
    const double y = from ? point[1] : point[1] - origin[1];
    point[0] = from ? x * axis[0] - y * axis[1] + origin[0] : x * axis[0] + y * axis[1];
    point[1] = from ? x * axis[1] + y * axis[0] + origin[1] : y * axis[0] - x * axis[1];
    return m.fromPoint(point);
}
/// Names of programs that keep extended data, which there is none of.
Value regapp(Machine&, Arguments a) { return a[0]; }

constexpr std::array kFunctions{
    Builtin{"ENTGET", 1, 2, entget},
    Builtin{"ENTNEXT", 0, 1, entnext},
    Builtin{"ENTLAST", 0, 0, entlast},
    Builtin{"HANDENT", 1, 1, handent},
    Builtin{"ENTDEL", 1, 1, entdel},
    Builtin{"ENTUPD", 1, 1, entupd},
    Builtin{"ENTMOD", 1, 1, entmod},
    Builtin{"ENTMAKE", 0, 1, entmake<false>},
    Builtin{"ENTMAKEX", 0, 1, entmake<true>},
    Builtin{"ENTSEL", 0, 1, entsel<false>},
    Builtin{"NENTSEL", 0, 1, entsel<true>},
    Builtin{"SSGET", 0, 4, ssget},
    Builtin{"SSLENGTH", 1, 1, sslength},
    Builtin{"SSNAME", 2, 2, ssname},
    Builtin{"SSMEMB", 2, 2, ssmemb},
    Builtin{"SSADD", 0, 2, ssadd},
    Builtin{"SSDEL", 2, 2, ssdel},
    Builtin{"SSSETFIRST", 1, 2, sssetfirst},
    Builtin{"SSGETFIRST", 0, 0, ssgetfirst},
    Builtin{"TBLSEARCH", 2, 3, tblsearch},
    Builtin{"TBLNEXT", 1, 2, tblnext},
    Builtin{"TBLOBJNAME", 2, 2, tblobjname},
    Builtin{"REGAPP", 1, 1, regapp},
    Builtin{"TRANS", 3, 4, trans},
};

} // namespace

std::span<const Builtin> objectFunctions() { return kFunctions; }

} // namespace pongocad::lisp
