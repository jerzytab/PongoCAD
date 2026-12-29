#include "DxfConstraints.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/BlockFormulas.hpp>
#include <pongocad/core/model/Calculator.hpp>
#include <pongocad/core/model/ConstraintSolver.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numbers>
#include <set>
#include <tuple>
#include <utility>

namespace pongocad::io::dxf {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Constraint = model::ConstraintKind;
using Measure = model::MeasureKind;
using Spot = model::ConstraintSpot;
using Find = std::function<const Kept*(std::uint64_t)>;

/// Thrown away with the whole group: AutoCAD has more than PongoCAD can do.
struct NotKnown {};

void need(bool holds) {
    if (!holds) {
        throw NotKnown{};
    }
}

/// Goes through the groups of a record one by one.
class Cursor {
public:
    explicit Cursor(const Kept& record) : record_{record} {}

    [[nodiscard]] std::size_t place() const noexcept { return at_; }
    /// Goes on from `from` to where `isNext` says that something else begins, or to the end.
    void moveOn(std::size_t from, const std::function<bool(const Kept&, std::size_t)>& isNext) {
        at_ = from;
        while (at_ < record_.size() && !isNext(record_, at_)) {
            ++at_;
        }
    }
    [[nodiscard]] bool isAt(std::string_view code) const { return at_ < record_.size() && record_[at_].first == code; }
    const std::string& take(std::string_view code) {
        need(isAt(code));
        return record_[at_++].second;
    }
    void next() {
        need(at_ < record_.size());
        ++at_;
    }
    void skip(std::string_view code) { static_cast<void>(take(code)); }
    int count(std::string_view code) { return std::atoi(take(code).c_str()); }
    std::uint64_t handle(std::string_view code) { return handleOf(take(code)); }
    geo::Vec2 point(std::string_view x = "10") {
        need(isAt(x) && at_ + 2 < record_.size());
        const geo::Vec2 out{number(record_[at_].second), number(record_[at_ + 1].second)};
        at_ += 3;
        return out;
    }

private:
    const Kept& record_;
    std::size_t at_{0};
};

/// One of what constraints tie, or a constraint.
struct Node {
    std::string kind;
    std::vector<int> ties{};     ///< the nodes it is joined with
    std::uint64_t geometry{0};   ///< the dependency on the object
    int spot{-1};                ///< of a point: which one of `of`
    int of{0};
    geo::Vec2 direction{};       ///< of a line of reference, or in which a distance goes
    int line{0};                 ///< the line of reference
    int way{0};                  ///< how a distance goes; whether it is a diameter
    std::uint64_t value{0};      ///< dependencies
    std::uint64_t dimension{0};
};

void readTies(Cursor& at, Node& node) {
    for (int left = at.count("90"); left > 0; --left) {
        node.ties.push_back(at.count("90"));
    }
}

void readData(Cursor& at, Node& node) {
    const auto& kind = node.kind;
    const auto isOne = [&](std::initializer_list<std::string_view> kinds) { return std::ranges::contains(kinds, std::string_view{kind}); };
    if (isOne({"AcConstrainedBoundedLine", "AcConstrainedDatumLine", "AcConstrained2PointsConstructionLine", "AcConstrainedImplicitPoint",
               "AcConstrainedCircle", "AcConstrainedArc"})) {
        node.geometry = at.handle("330");
        at.skip("90");
        if (kind == "AcConstrainedImplicitPoint") {
            node.spot = at.count("280");
            at.skip("90");
            node.of = at.count("90");
            return;
        }
        at.point();
        node.direction = at.point();
        if (kind == "AcConstrainedBoundedLine") {
            at.skip("290");
            at.point();
            at.point("11");
        } else if (isOne({"AcConstrainedCircle", "AcConstrainedArc"})) {
            at.point();
            while (at.isAt("40")) { // three or four, by the format
                at.skip("40");
            }
            if (kind == "AcConstrainedArc") {
                at.point();
                at.point("11");
            }
        }
        return;
    }
    at.skip("90");
    at.skip("290");
    at.skip("290");
    if (isOne({"AcHorizontalConstraint", "AcVerticalConstraint"})) {
        node.line = at.count("90");
    } else if (isOne({"AcDistanceConstraint", "AcAngleConstraint", "Ac3PointAngleConstraint", "AcRadiusDiameterConstraint"})) {
        node.value = at.handle("340");
        node.dimension = at.handle("340");
        node.way = at.count("280");
        if (kind == "AcDistanceConstraint" && node.way == 1) {
            node.direction = at.point();
        } else if (kind == "AcDistanceConstraint" && node.way > 1) {
            node.line = at.count("90");
        }
    } else {
        need(isOne({"AcPointCurveConstraint", "AcPointCoincidenceConstraint", "AcMidPointConstraint", "AcCenterPointConstraint",
                    "AcConcentricConstraint", "AcFixedConstraint", "AcParallelConstraint", "AcPerpendicularConstraint", "AcColinearConstraint",
                    "AcTangentConstraint", "AcEqualLengthConstraint", "AcEqualRadiusConstraint"}));
    }
}

/// Names of formulas there have no spaces and may be in letters of any size.
std::string withNames(const std::string& formula, const std::function<std::string(const std::string&)>& nameFor) {
    const auto isLetter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || static_cast<unsigned char>(c) >= 0x80; };
    const auto isDigit = [](char c) { return (c >= '0' && c <= '9') || c == '.'; };
    std::string out;
    for (std::size_t i = 0; i < formula.size();) {
        auto end = i + 1;
        if (isLetter(formula[i])) {
            while (end < formula.size() && (isLetter(formula[end]) || isDigit(formula[end]))) {
                ++end;
            }
            out += nameFor(formula.substr(i, end - i));
        } else if (isDigit(formula[i])) {
            const auto rest = formula.substr(i);
            char* after = nullptr;
            const double value = std::strtod(rest.c_str(), &after);
            end = std::max(end, i + static_cast<std::size_t>(after - rest.c_str()));
            out += std::format("{}", value);
        } else {
            out += formula[i];
        }
        i = end;
    }
    return out;
}

std::string lower(std::string text) {
    std::ranges::transform(text, text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; });
    return text;
}

struct Variable {
    std::string name;
    std::string formula;
    double value{0.0};
    bool isText{false};
};
using Variables = std::map<std::uint64_t, Variable>; ///< by handles

Variable variableIn(const Kept& record) {
    const auto part = partOf(record, "AcDbAssocVariable");
    Cursor at{part};
    at.skip("90");
    Variable out;
    out.name = at.take("1");
    out.formula = at.take("1");
    at.skip("1"); // what counts it
    at.skip("1");
    out.isText = !at.isAt("40") && !at.isAt("90") && !at.isAt("70");
    if (!out.isText) {
        out.value = number(at.take(at.isAt("40") ? "40" : at.isAt("90") ? "90" : "70"));
    }
    return out;
}

class GroupReader {
public:
    GroupReader(const Kept& group, const Variables& variables, const Find& find, Unknown unknown) : variables_{variables}, find_{find}, unknown_{unknown} {
        const auto part = partOf(group, "AcDbAssocAction"); // it has no marker of its own
        Cursor at{part};
        while (!at.isAt("70")) {
            at.next();
        }
        at.skip("70");
        for (int i = 0; i < 3; ++i) {
            at.point();
        }
        at.skip("360");
        for (int left = at.count("90"); left > 0; --left) {
            at.skip("360");
        }
        at.skip("90"); // the next free number
        const int first = at.count("90");
        if (!at.isAt("90")) { // up to the format of 2010
            for (int left = first; left > 0; --left) {
                const auto kind = at.take("1");
                at.skip("330");
                auto& node = nodes_[at.count("90")];
                node.kind = kind;
                at.skip("70");
                readTies(at, node);
                data(at, node, [](const Kept& all, std::size_t i) { return all[i].first == "1"; });
            }
            return;
        }
        at.skip("90");
        at.skip("290");
        std::vector<int> order;
        for (int left = at.count("90"); left > 0; --left) {
            const auto kind = at.take("1");
            order.push_back(at.count("90"));
            nodes_[order.back()].kind = kind;
        }
        for (std::size_t i = 0; i < order.size(); ++i) {
            auto& node = nodes_[order[i]];
            need(at.count("90") == order[i]);
            readTies(at, node);
            at.skip("70");
            const auto following = i + 1 < order.size() ? std::to_string(order[i + 1]) : std::string{};
            data(at, node, [&](const Kept& all, std::size_t j) { return all[j].second == following && isHead(all, j); });
        }
    }

    void read(RawConstraints& out) {
        for (const auto& [id, node] : nodes_) {
            if (!node.kind.ends_with("Constraint")) {
                continue;
            }
            try {
                constraint(node, out);
            } catch (const NotKnown&) {
                need(unknown_ == Unknown::Skip);
            }
        }
    }

private:
    const Variables& variables_;
    const Find& find_;
    Unknown unknown_;
    std::map<int, Node> nodes_;

    /// Whether a number, a list of numbers and 70 are there: a node of the newer format.
    [[nodiscard]] static bool isHead(const Kept& all, std::size_t i) {
        if (i + 2 >= all.size() || all[i].first != "90" || all[i + 1].first != "90") {
            return false;
        }
        const auto end = i + 2 + static_cast<std::size_t>(std::max(0, std::atoi(all[i + 1].second.c_str())));
        return end < all.size() && all[end].first == "70";
    }
    void data(Cursor& at, Node& node, const std::function<bool(const Kept&, std::size_t)>& isNext) const {
        const auto from = at.place();
        try {
            readData(at, node);
        } catch (const NotKnown&) {
            need(unknown_ == Unknown::Skip);
            at.moveOn(from, isNext);
        }
    }

    [[nodiscard]] const Kept& object(std::uint64_t handle) const {
        const auto* found = find_(handle);
        need(found != nullptr);
        return *found;
    }
    [[nodiscard]] const Node& node(int id) const {
        const auto it = nodes_.find(id);
        need(it != nodes_.end());
        return it->second;
    }
    /// What a dependency is on.
    [[nodiscard]] std::uint64_t target(std::uint64_t dependency) const {
        return handleOf(firstOf(partOf(object(dependency), "AcDbAssocDependency"), "330"));
    }

    [[nodiscard]] model::ConstraintPlace place(int id) const {
        const auto& its = node(id);
        if (its.kind == "AcConstrainedImplicitPoint") {
            need(node(its.of).kind != its.kind); // damaged files have points of points, even of themselves
            auto out = place(its.of);
            static constexpr std::array kSpots{Spot::Start, Spot::End, Spot::Middle, Spot::Centre};
            need(its.spot >= 0 && static_cast<std::size_t>(its.spot) < kSpots.size() && out.spot == Spot::Curve);
            out.spot = kSpots[static_cast<std::size_t>(its.spot)];
            return out;
        }
        need(its.geometry != 0); // a line of reference is no object
        model::ConstraintPlace out{model::EntityId{target(its.geometry)}};
        const auto part = partOf(object(its.geometry), "AcDbAssocGeomDependency");
        const auto sub = firstOf(part, "1");
        if (sub == "AcDbAssocEdgePersSubentId") { // which has 0 and both vertices of a side
            const auto from = std::ranges::find(part, "1", [](const auto& g) { return std::string_view{g.first}; });
            need(part.end() - from > 2);
            out.part = static_cast<std::uint32_t>(std::atoi((from + 2)->second.c_str()));
        } else {
            need(sub == "AcDbAssocSingleEdgePersSubentId");
        }
        return out;
    }

    [[nodiscard]] bool isOwn(const Node& constraint) const {
        const auto& point = node(constraint.ties[0]);
        return point.kind == "AcConstrainedImplicitPoint" && point.of == constraint.ties[1];
    }

    void constraint(const Node& it, RawConstraints& out) const {
        const auto two = [&] { need(it.ties.size() == 2); };
        const auto add = [&](Constraint kind, std::vector<model::ConstraintPlace> places) {
            out.constraints.push_back({kind, std::move(places)});
        };
        const auto both = [&](Constraint kind) {
            two();
            add(kind, {place(it.ties[0]), place(it.ties[1])});
        };
        const auto& kind = it.kind;
        if (kind == "AcPointCurveConstraint" || kind == "AcMidPointConstraint" || kind == "AcCenterPointConstraint") {
            two();
            if (isOwn(it) || node(it.ties[1]).kind == "AcConstrained2PointsConstructionLine") {
                return; // says what the point or the line is
            }
            auto on = place(it.ties[1]);
            on.spot = kind == "AcMidPointConstraint" ? Spot::Middle : kind == "AcCenterPointConstraint" ? Spot::Centre : Spot::Curve;
            add(Constraint::Coincident, {place(it.ties[0]), on});
        } else if (kind == "AcPointCoincidenceConstraint") {
            both(Constraint::Coincident);
        } else if (kind == "AcConcentricConstraint") {
            both(Constraint::Concentric);
        } else if (kind == "AcParallelConstraint") {
            both(Constraint::Parallel);
        } else if (kind == "AcPerpendicularConstraint") {
            both(Constraint::Perpendicular);
        } else if (kind == "AcColinearConstraint") {
            both(Constraint::Collinear);
        } else if (kind == "AcTangentConstraint") {
            both(Constraint::Tangent);
        } else if (kind == "AcEqualLengthConstraint" || kind == "AcEqualRadiusConstraint") {
            both(Constraint::Equal);
        } else if (kind == "AcHorizontalConstraint" || kind == "AcVerticalConstraint") {
            const bool level = kind == "AcHorizontalConstraint";
            need(it.ties.size() == 1);
            const auto way = node(it.line).direction;
            need(std::abs(level ? way.y : way.x) < 1e-9 * way.length() + 1e-12);
            add(level ? Constraint::Horizontal : Constraint::Vertical, lineOrPoints(it.ties[0]));
        } else if (kind == "AcFixedConstraint") {
            need(it.ties.size() == 1);
            const auto what = place(it.ties[0]);
            if (what.spot != Spot::Curve) {
                add(Constraint::Fixed, {what});
            } else {
                need(node(it.ties[0]).kind == "AcConstrainedBoundedLine");
                add(Constraint::Fixed, {{what.object, what.part, Spot::Start}});
                add(Constraint::Fixed, {{what.object, what.part, Spot::End}});
            }
        } else {
            measure(it, out);
        }
    }

    /// The line, or the points that a construction line goes through.
    [[nodiscard]] std::vector<model::ConstraintPlace> lineOrPoints(int id) const {
        const auto& line = node(id);
        if (line.kind != "AcConstrained2PointsConstructionLine") {
            return {place(id)};
        }
        std::vector<model::ConstraintPlace> out;
        for (const int tie : line.ties) {
            if (const auto& its = node(tie); its.kind == "AcPointCurveConstraint" && its.ties.size() == 2 && its.ties[1] == id) {
                out.push_back(place(its.ties[0]));
            }
        }
        need(out.size() == 2);
        return out;
    }

    void measure(const Node& it, RawConstraints& out) const {
        const auto variable = variables_.find(target(it.value));
        need(variable != variables_.end() && !variable->second.isText);
        const auto& its = variable->second;
        RawMeasure made{{}, its.name, its.formula, its.value, target(it.dimension)};
        for (const int tie : it.ties) {
            made.measure.places.push_back(place(tie));
        }
        if (it.kind == "AcDistanceConstraint") {
            const auto length = it.direction.length();
            const auto isAlong = [&](double across) { return it.way == 1 && std::abs(across) < 1e-9 * length; };
            need(it.way == 0 || it.way == 2 || isAlong(it.direction.y) || isAlong(it.direction.x));
            made.measure.kind = isAlong(it.direction.y) ? Measure::Horizontal : isAlong(it.direction.x) ? Measure::Vertical : Measure::Distance;
            need(it.way != 2 || std::ranges::contains(it.ties, it.line)); // across one of the two
        } else if (it.kind == "AcRadiusDiameterConstraint") {
            made.measure.kind = it.way == 0 ? Measure::Radius : Measure::Diameter;
        } else {
            need(it.kind == "AcAngleConstraint");
            made.measure.kind = Measure::Angle;
        }
        const auto places = made.measure.places;
        char* after = nullptr;
        static_cast<void>(std::strtod(made.formula.c_str(), &after));
        if (std::abs(made.value) > geo::kDefaultEps || *after != '\0') {
            out.measures.push_back(std::move(made));
        } else if (made.measure.kind == Measure::Angle) { // here a size is never 0
            out.constraints.push_back({Constraint::Parallel, places});
        } else {
            need(made.measure.kind != Measure::Radius && made.measure.kind != Measure::Diameter);
            const auto same = made.measure.kind == Measure::Horizontal ? Constraint::Vertical
                : made.measure.kind == Measure::Vertical               ? Constraint::Horizontal
                                                                       : Constraint::Coincident;
            out.constraints.push_back({same, places});
        }
    }
};

} // namespace

std::optional<RawConstraints> constraintsIn(const Kept& network, const Find& find, Unknown unknown) {
    const bool skips = unknown == Unknown::Skip;
    // Runs what may meet something not known; false when it did and that is skipped.
    const auto attempt = [&](const auto& run) {
        try {
            run();
            return true;
        } catch (const NotKnown&) {
            need(skips);
            return false;
        }
    };
    try {
        const auto part = partOf(network, "AcDbAssocNetwork");
        RawConstraints out;
        Variables variables;
        std::vector<const Kept*> groups;
        for (const auto& [code, value] : part) {
            if (code != "360") {
                continue;
            }
            attempt([&] {
                const auto* record = find(handleOf(value));
                need(record != nullptr);
                const auto& kind = record->front().second;
                if (kind == "ACDBASSOCVARIABLE") {
                    variables.emplace(handleOf(value), variableIn(*record));
                } else {
                    need(kind == "ACDBASSOC2DCONSTRAINTGROUP");
                    groups.push_back(record);
                }
            });
        }
        for (const auto* group : groups) {
            attempt([&] { GroupReader{*group, variables, find, unknown}.read(out); });
        }

        std::set<std::string> known;
        for (const auto& measure : out.measures) {
            known.insert(measure.name);
        }
        const std::function<std::string(const std::string&)> nameFor = [&](const std::string& used) {
            const auto it = std::ranges::find_if(variables, [&](const auto& v) { return lower(v.second.name) == lower(used); });
            if (it == variables.end()) {
                return lower(used); // a function
            }
            const auto& its = it->second;
            if (known.insert(its.name).second) {
                need(!its.isText);
                auto counted = its.formula.empty() ? std::format("{}", its.value) : withNames(its.formula, nameFor);
                out.variables.push_back({its.name, std::move(counted)});
            }
            return its.name;
        };
        for (auto& measure : out.measures) {
            if (!attempt([&] { measure.formula = withNames(measure.formula, nameFor); })) {
                measure.formula.clear();
            }
        }
        if (skips) { // the user may have made some that nothing needs
            for (const auto& [handle, variable] : variables) {
                attempt([&] { static_cast<void>(nameFor(variable.name)); });
            }
        }
        return out;
    } catch (const NotKnown&) {
        return std::nullopt;
    }
}

std::optional<std::uint32_t> sideOf(const std::vector<std::uint32_t>& identifiers, std::uint32_t vertex) {
    if (identifiers.empty()) {
        return vertex > 0 ? std::optional{vertex - 1} : std::nullopt;
    }
    const auto it = std::ranges::find(identifiers, vertex);
    return it != identifiers.end() ? std::optional{static_cast<std::uint32_t>(it - identifiers.begin())} : std::nullopt;
}

model::BlockParameter parameterOf(const RawMeasure& dimension) {
    model::BlockParameter p;
    p.name = dimension.name;
    p.measure = dimension.measure;
    p.kind = p.measure->kind == Measure::Angle ? model::BlockParameterKind::Turn : model::BlockParameterKind::Length;
    p.formula = dimension.formula;
    return p;
}

bool isOneCorner(const model::BlockConstraint& c, const model::EntityLookup& find) {
    if (c.kind != Constraint::Coincident || c.places[0].object != c.places[1].object) {
        return false;
    }
    const auto* object = find(c.places[0].object);
    const auto* polyline = object != nullptr ? std::get_if<geo::Polyline>(&object->geometry) : nullptr;
    const auto corner = [&](const model::ConstraintPlace& p) { return (p.part + (p.spot == Spot::End ? 1U : 0U)) % polyline->vertices.size(); };
    const auto isEnd = [](const model::ConstraintPlace& p) { return p.spot == Spot::Start || p.spot == Spot::End; };
    return polyline != nullptr && std::ranges::all_of(c.places, isEnd) && corner(c.places[0]) == corner(c.places[1]);
}

bool meetsTold(model::BlockParameter& p, double told) {
    if (p.kind != model::BlockParameterKind::Turn) {
        return std::abs(p.drawnValue().x - told) <= 1e-3 * std::max(1.0, told);
    }
    // An angle may be another one of the four between two lines.
    constexpr double kSlack = 0.01;
    const double drawn = geo::Angle::fromRadians(p.drawnValue().x).degrees();
    if (std::abs(drawn - told) <= kSlack) {
        return true;
    }
    const double whole = std::abs(180.0 - drawn - told) < kSlack ? 180.0 : 360.0;
    if (std::abs(whole - drawn - told) > kSlack || p.formula.empty()) {
        return false;
    }
    p.formula = std::format("{} - ({})", whole, p.formula);
    return true;
}

// ---------------------------------------------------------------- writing

namespace {

/// The formula with other names and with every "*" written.
std::optional<std::string> formulaFor(const std::string& formula, const std::vector<model::CalcName>& names, const std::vector<std::string>& theirs) {
    static constexpr std::array<std::string_view, 18> kKnown{
        "sin", "cos", "tan", "asin", "acos", "atan", "sqrt", "abs", "round", "trunc", "ln", "log", "exp", "exp10", "d2r", "r2d", "min", "max"
    };
    const auto uses = model::namesUsed(formula, names);
    const auto isDigit = [](char c) { return (c >= '0' && c <= '9') || c == '.'; };
    const auto isLetter = [](char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); };
    std::string out;
    bool ended = false; // whether a value has just been written
    const auto value = [&](std::string_view text) {
        out += ended ? "*" : "";
        out += text;
    };
    for (std::size_t i = 0; i < formula.size();) {
        const char c = formula[i];
        const auto use = std::ranges::find(uses, i, &model::NameUse::at);
        if (use != uses.end()) {
            value(theirs[use->name]);
            ended = true;
            i += names[use->name].name.size();
        } else if (isDigit(c)) {
            const char* from = formula.c_str() + i;
            char* to = nullptr;
            static_cast<void>(std::strtod(from, &to));
            const auto size = std::max<std::size_t>(static_cast<std::size_t>(to - from), 1);
            value(std::string_view{formula}.substr(i, size));
            ended = true;
            i += size;
        } else if (isLetter(c)) {
            auto end = i;
            while (end < formula.size() && (isLetter(formula[end]) || isDigit(formula[end]))) {
                ++end;
            }
            const auto word = lower(formula.substr(i, end - i));
            if (word != "pi" && !std::ranges::contains(kKnown, word)) {
                return std::nullopt;
            }
            value(word);
            ended = word == "pi";
            i = end;
        } else {
            if (c == '(') {
                value("(");
                ended = false;
            } else if (c == ')') {
                out += c;
                ended = true;
            } else if (std::string_view{"+-*/^,;"}.contains(c)) {
                out += c == ';' ? ',' : c;
                ended = false;
            } else if (c != ' ') {
                return std::nullopt;
            }
            ++i;
        }
    }
    return out;
}

std::string nameFor(const std::string& name, std::set<std::string>& taken) {
    std::string out;
    for (const char c : name) {
        const bool fits = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || static_cast<unsigned char>(c) >= 0x80;
        out += fits ? c : '_';
    }
    if (out.empty() || (out[0] >= '0' && out[0] <= '9') || out[0] == '_') {
        out = "d" + out;
    }
    const auto base = out;
    for (int i = 2; !taken.insert(lower(out)).second; ++i) {
        out = std::format("{}_{}", base, i);
    }
    return out;
}

} // namespace

std::optional<NetworkNames> networkNames(const model::BlockBehavior& behavior) {
    NetworkNames out;
    std::set<std::string> taken;
    std::vector<model::CalcName> names;
    std::vector<std::string> theirs;
    for (const auto& p : behavior.parameters) {
        out.parameters.push_back(p.measure ? nameFor(p.name, taken) : p.name);
        // Formulas see lengths and turns, but AutoCAD's only those with a measure.
        const bool isSeen = p.kind == model::BlockParameterKind::Length || p.kind == model::BlockParameterKind::Turn;
        names.push_back({isSeen ? p.name : std::string{}, 0.0});
        theirs.push_back(p.measure ? out.parameters.back() : std::string{});
    }
    for (const auto& v : behavior.variables) {
        out.variables.push_back(nameFor(v.name, taken));
        names.push_back({v.name, 0.0});
        theirs.push_back(out.variables.back());
    }
    const auto add = [&](const std::string& formula, std::vector<std::string>& to) {
        const auto uses = model::namesUsed(formula, names);
        if (std::ranges::any_of(uses, [&](const auto& use) { return theirs[use.name].empty(); })) {
            return false;
        }
        const auto made = formulaFor(formula, names, theirs);
        to.push_back(made.value_or(std::string{}));
        return made.has_value();
    };
    if (std::ranges::all_of(behavior.parameters, [&](const auto& p) { return add(p.formula, out.formulas); })
        && std::ranges::all_of(behavior.variables, [&](const auto& v) { return add(v.formula, out.variableFormulas); })) {
        return out;
    }
    return std::nullopt;
}

bool canBeTied(const model::EntityGeometry& geometry) {
    const auto* polyline = std::get_if<geo::Polyline>(&geometry);
    return std::holds_alternative<geo::LineSegment>(geometry) || std::holds_alternative<geo::Circle>(geometry)
        || std::holds_alternative<geo::Arc>(geometry)
        || (polyline != nullptr && std::ranges::all_of(polyline->vertices, [](const auto& v) { return geo::isZero(v.bulge); }));
}

namespace {

/// The value a file has: angles in degrees.
double valueIn(const model::BlockParameter& p) {
    const double value = p.drawnValue().x;
    return p.kind == model::BlockParameterKind::Turn ? geo::Angle::fromRadians(value).degrees() : value;
}

} // namespace

std::string shownDimension(const NetworkNames& names, const model::BlockBehavior& behavior, std::size_t parameter) {
    const auto& formula = names.formulas[parameter];
    return names.parameters[parameter] + "=" + (formula.empty() ? std::format("{:.6g}", valueIn(behavior.parameters[parameter])) : formula);
}

bool canWriteConstraints(const model::BlockDefinition& block) {
    const auto& behavior = block.traits.behavior;
    const auto known = [&](const std::vector<model::ConstraintPlace>& places) {
        return std::ranges::all_of(places, [&](const model::ConstraintPlace& place) {
            if (place.object.value < 1 || place.object.value > block.entities.size()) {
                return false;
            }
            return canBeTied(block.entities[place.object.value - 1].geometry);
        });
    };
    return std::ranges::all_of(behavior.constraints, known, &model::BlockConstraint::places)
        && std::ranges::all_of(behavior.parameters, [&](const auto& p) { return !p.measure || (p.actions.empty() && !p.joined && known(p.measure->places)); })
        && networkNames(behavior).has_value();
}

namespace {

/// One place in a list of what depends on the same thing.
struct Dependency {
    std::string handle;
    std::string on; ///< the handle of that thing
};

class NetworkWriter {
public:
    explicit NetworkWriter(const NetworkPlan& plan) : plan_{plan}, behavior_{plan.block.traits.behavior}, names_{*networkNames(behavior_)} {}

    WrittenNetwork write() {
        const auto its = plan_.next();
        for (std::size_t i = 0; i < behavior_.parameters.size(); ++i) {
            variables_.push_back(behavior_.parameters[i].measure ? plan_.next() : std::string{});
        }
        for (std::size_t i = 0; i < behavior_.variables.size(); ++i) {
            variables_.push_back(plan_.next());
        }
        objects();
        std::ranges::for_each(behavior_.constraints, [&](const auto& c) { constraint(c); });
        for (std::size_t i = 0; i < behavior_.parameters.size(); ++i) {
            if (behavior_.parameters[i].measure) {
                measure(i);
            }
        }
        const bool ties = !nodes_.empty(); // a drawing may have just variables
        const auto text = ties ? groupRecord(its) : std::string{};
        variables();

        const auto count = std::ranges::count_if(variables_, [](const auto& v) { return !v.empty(); }) + (ties ? 1 : 0);
        std::string listed;
        for (const auto& variable : variables_) {
            listed += variable.empty() ? std::string{} : group(360, variable);
        }
        out_.records += action("ACDBASSOCNETWORK", plan_.handle, plan_.owner, plan_.parent, plan_.index, 0, plan_.owner)
            + group(100, "AcDbAssocNetwork") + number(90, 0) + number(90, static_cast<int>(count)) + number(90, static_cast<int>(count))
            + listed + (ties ? group(360, its) : std::string{}) + number(90, 0) + text;
        writeDependencies();
        return std::move(out_);
    }

private:
    struct Written {
        std::string kind;
        std::vector<int> ties{};
        std::string data{};
    };
    /// Those of the group and of the variables, all but the last lines, which come after the links.
    struct Record {
        std::string kind;
        Dependency its;
        std::string owner;
        std::string flags;
        std::string rest;
    };

    const NetworkPlan& plan_;
    const model::BlockBehavior& behavior_;
    NetworkNames names_;
    WrittenNetwork out_;
    std::vector<std::string> variables_; ///< handles: of the parameters by their places, then of the rest
    std::map<int, Written> nodes_;
    int last_{0};
    std::map<std::tuple<std::uint64_t, std::uint32_t, Spot>, int> known_; ///< nodes of places
    std::array<int, 2> axes_{0, 0};
    std::vector<Record> dependencies_;
    std::vector<std::string> ofGroup_; ///< handles of the dependencies of the group

    static std::string number(int code, int value) { return group(code, std::to_string(value)); }

    std::string action(
        std::string_view kind, const std::string& handle, const std::string& owner, const std::string& network, int index, int dependencies,
        const std::string& reactor = {}
    ) {
        ++out_.counts[std::string{kind}];
        auto text = group(0, kind) + group(5, handle);
        if (!reactor.empty()) {
            text += group(102, "{ACAD_REACTORS") + group(330, reactor) + group(102, "}");
        }
        return text + group(330, owner) + group(100, "AcDbAssocAction") + number(90, 1) + number(90, 0) + group(330, network) + group(360, "0")
            + number(90, index) + number(90, dependencies) + number(90, 0);
    }

    int add(std::string kind, const std::vector<int>& ties, std::string data) {
        const int id = ++last_;
        for (const int tie : ties) {
            nodes_[tie].ties.push_back(id);
        }
        nodes_[id] = {std::move(kind), ties, std::move(data)};
        return id;
    }
    int tie(std::string kind, const std::vector<int>& ties, bool isImplied, const std::string& more = {}) {
        return add(std::move(kind), ties, number(90, 0) + group(290, isImplied ? "1" : "0") + group(290, "1") + more);
    }

    std::string depend(std::string kind, std::string on, std::string_view flags, std::string rest) {
        const auto handle = plan_.next();
        dependencies_.push_back({std::move(kind), {handle, std::move(on)}, {}, std::string{flags}, std::move(rest)});
        ofGroup_.push_back(handle);
        return handle;
    }

    [[nodiscard]] const model::Entity& entity(std::uint64_t id) const { return plan_.block.entities[id - 1]; }

    /// The curves that constraints name, with their ends and centres. Of a
    /// polyline all the sides, which are joined.
    void objects() {
        std::set<std::uint64_t> used;
        const auto use = [&](const std::vector<model::ConstraintPlace>& places) {
            std::ranges::for_each(places, [&](const auto& place) { used.insert(place.object.value); });
        };
        std::ranges::for_each(behavior_.constraints, use, &model::BlockConstraint::places);
        for (const auto& p : behavior_.parameters) {
            if (p.measure) {
                use(p.measure->places);
            }
        }
        for (const auto id : used) {
            const auto& geometry = entity(id).geometry;
            if (const auto* polyline = std::get_if<geo::Polyline>(&geometry)) {
                const auto count = static_cast<std::uint32_t>(polyline->segmentCount());
                const auto corners = static_cast<std::uint32_t>(polyline->vertices.size());
                for (std::uint32_t part = 0; part < count; ++part) {
                    const auto& from = polyline->vertices[part].position;
                    const auto& to = polyline->vertices[(part + 1) % corners].position;
                    line(id, part, from, to, group(1, "AcDbAssocEdgePersSubentId") + number(90, 0) + number(90, static_cast<int>(part) + 1)
                                                 + number(90, static_cast<int>((part + 1) % corners) + 1));
                    if (part > 0) {
                        tie("AcPointCoincidenceConstraint", {point({{id}, part - 1, Spot::End}), point({{id}, part, Spot::Start})}, true);
                    }
                }
                if (count == corners && count > 1) {
                    tie("AcPointCoincidenceConstraint", {point({{id}, count - 1, Spot::End}), point({{id}, 0, Spot::Start})}, true);
                }
            } else if (const auto* segment = std::get_if<geo::LineSegment>(&geometry)) {
                line(id, 0, segment->start, segment->end, single());
            } else {
                const auto* arc = std::get_if<geo::Arc>(&geometry);
                const auto* circle = std::get_if<geo::Circle>(&geometry);
                const auto centre = arc != nullptr ? arc->center : circle->center;
                auto data = curve(id, single()) + dxf::point(10, centre) + group(10, 0.0) + group(20, 0.0) + group(30, 1.0)
                    + dxf::point(10, {1.0, 0.0}) + group(40, arc != nullptr ? arc->radius : circle->radius) + group(40, 0.0)
                    + group(40, 2.0 * std::numbers::pi);
                if (arc != nullptr) {
                    data += dxf::point(10, arc->startPoint()) + dxf::point(11, arc->endPoint());
                }
                known_[{id, 0U, Spot::Curve}] = add(arc != nullptr ? "AcConstrainedArc" : "AcConstrainedCircle", {}, std::move(data));
                point({{id}, 0, Spot::Centre});
                if (arc != nullptr) {
                    point({{id}, 0, Spot::Start});
                    point({{id}, 0, Spot::End});
                }
            }
        }
    }

    static std::string single() { return group(1, "AcDbAssocSingleEdgePersSubentId"); }
    std::string curve(std::uint64_t id, const std::string& which) {
        const auto handle = depend(
            "ACDBASSOCGEOMDEPENDENCY", plan_.objects[id - 1], "1111",
            group(100, "AcDbAssocGeomDependency") + number(90, 0) + group(290, "1") + which + group(290, "0")
        );
        return group(330, handle) + number(90, 0);
    }
    void line(std::uint64_t id, std::uint32_t part, const geo::Vec2& from, const geo::Vec2& to, const std::string& which) {
        known_[{id, part, Spot::Curve}] = add(
            "AcConstrainedBoundedLine", {},
            curve(id, which) + dxf::point(10, from) + dxf::point(10, (to - from).normalized()) + group(290, "0") + dxf::point(10, from)
                + dxf::point(11, to)
        );
        point({{id}, part, Spot::Start});
        point({{id}, part, Spot::End});
    }

    int point(const model::ConstraintPlace& place) {
        const auto key = std::tuple{place.object.value, place.part, place.spot};
        if (const auto it = known_.find(key); it != known_.end()) {
            return it->second;
        }
        const int of = known_.at({place.object.value, place.part, Spot::Curve});
        const int which = place.spot == Spot::Start ? 0 : place.spot == Spot::End ? 1 : place.spot == Spot::Middle ? 2 : 3;
        const int id = add("AcConstrainedImplicitPoint", {}, group(330, "0") + number(90, 0) + number(280, which) + number(90, -1) + number(90, of));
        known_[key] = id;
        tie(which == 2 ? "AcMidPointConstraint" : which == 3 ? "AcCenterPointConstraint" : "AcPointCurveConstraint", {id, of}, true);
        return id;
    }
    int node(const model::ConstraintPlace& place) { return point(place); }

    int axis(bool level) {
        int& known = axes_[level ? 0 : 1];
        if (known == 0) {
            const auto way = level ? geo::Vec2{1.0, 0.0} : geo::Vec2{0.0, 1.0};
            known = add("AcConstrainedDatumLine", {}, group(330, "0") + number(90, 0) + dxf::point(10, {}) + dxf::point(10, way));
        }
        return known;
    }

    void constraint(const model::BlockConstraint& it) {
        std::vector<int> ties;
        std::ranges::transform(it.places, std::back_inserter(ties), [&](const auto& place) { return node(place); });
        const bool lines = it.places[0].spot == Spot::Curve && model::isLine(entity(it.places[0].object.value), it.places[0]);
        switch (it.kind) {
            case Constraint::Coincident:
                if (it.places[0].spot == Spot::Curve) {
                    std::swap(ties[0], ties[1]);
                }
                tie(it.places[0].spot == Spot::Curve || it.places[1].spot == Spot::Curve ? "AcPointCurveConstraint" : "AcPointCoincidenceConstraint", ties, false);
                break;
            case Constraint::Collinear: tie("AcColinearConstraint", ties, false); break;
            case Constraint::Parallel: tie("AcParallelConstraint", ties, false); break;
            case Constraint::Perpendicular: tie("AcPerpendicularConstraint", ties, false); break;
            case Constraint::Tangent: tie("AcTangentConstraint", ties, false); break;
            case Constraint::Concentric: tie("AcConcentricConstraint", ties, false); break;
            case Constraint::Equal: tie(lines ? "AcEqualLengthConstraint" : "AcEqualRadiusConstraint", ties, false); break;
            case Constraint::Fixed: tie("AcFixedConstraint", ties, false); break;
            case Constraint::Horizontal:
            case Constraint::Vertical: {
                const bool level = it.kind == Constraint::Horizontal;
                const int along = axis(level);
                tie(level ? "AcHorizontalConstraint" : "AcVerticalConstraint", {ties.size() == 2 ? through(it.places, ties) : ties[0]}, false, number(90, along));
                break;
            }
        }
    }

    /// A line that is not drawn.
    int through(const std::vector<model::ConstraintPlace>& places, const std::vector<int>& points) {
        const auto from = *model::pointAt(entity(places[0].object.value), places[0]);
        const auto to = *model::pointAt(entity(places[1].object.value), places[1]);
        const int id = add(
            "AcConstrained2PointsConstructionLine", {}, group(330, "0") + number(90, 0) + dxf::point(10, from) + dxf::point(10, to - from)
        );
        std::ranges::for_each(points, [&](int point) { tie("AcPointCurveConstraint", {point, id}, true); });
        return id;
    }

    [[nodiscard]] double valueOf(std::size_t parameter) const {
        return valueIn(behavior_.parameters[parameter]);
    }

    void measure(std::size_t at) {
        const auto& its = *behavior_.parameters[at].measure;
        std::vector<int> ties;
        std::ranges::transform(its.places, std::back_inserter(ties), [&](const auto& place) { return node(place); });
        const auto value = depend(
            "ACDBASSOCVALUEDEPENDENCY", variables_[at], "1011",
            group(100, "AcDbAssocValueDependency") + number(90, 0) + group(1, "") + group(40, valueOf(at))
        );
        // The parameter that shows it.
        const auto& handle = plan_.dependencies[at];
        const auto body = plan_.next();
        dependencies_.push_back({"ACDBASSOCDEPENDENCY", {handle, plan_.parameters[at]}, {}, plan_.ofDrawing ? "0111" : "0101", body});
        ofGroup_.push_back(handle);
        const std::string bodyKind = plan_.ofDrawing ? "ASSOCDIMDEPENDENCYBODY" : "BLOCKPARAMDEPENDENCYBODY";
        ++out_.counts[bodyKind];
        out_.records += group(0, bodyKind) + group(5, body) + group(330, handle)
            + group(100, "AcDbAssocDependencyBody") + number(90, 1) + group(100, "AcDbImpAssocDimDependencyBodyBase") + number(90, 1)
            + (plan_.ofDrawing ? group(1, shownDimension(names_, behavior_, at)) + group(100, "AcDbAssocDimDependencyBody") + number(90, 1)
                               : group(1, std::format("{}={:.6g}", names_.parameters[at], valueOf(at)))
                       + group(100, "AcDbBlockParameterDependencyBody") + number(90, 0));
        const auto shown = group(340, value) + group(340, handle);
        const auto fixed = [&](const geo::Vec2& way) { return shown + number(280, 1) + dxf::point(10, way); };
        switch (its.kind) {
            case Measure::Horizontal: tie("AcDistanceConstraint", ties, false, fixed({1.0, 0.0})); break;
            case Measure::Vertical: tie("AcDistanceConstraint", ties, false, fixed({0.0, 1.0})); break;
            case Measure::Distance: tie("AcDistanceConstraint", ties, false, shown + number(280, 0)); break;
            case Measure::Radius: tie("AcRadiusDiameterConstraint", ties, false, shown + number(280, 0)); break;
            case Measure::Diameter: tie("AcRadiusDiameterConstraint", ties, false, shown + number(280, 1)); break;
            case Measure::Angle: tie("AcAngleConstraint", ties, false, shown + number(280, sector(its))); break;
        }
    }

    /// Which of the angles between two lines it is: counted from the first
    /// line or from its other end, one way round or the other.
    [[nodiscard]] int sector(const model::BlockMeasure& its) const {
        const auto way = [&](const model::ConstraintPlace& place) {
            const auto end = [&](Spot spot) { return *model::pointAt(entity(place.object.value), {place.object, place.part, spot}); };
            return end(Spot::End) - end(Spot::Start);
        };
        const auto a = way(its.places[0]);
        const auto b = way(its.places[1]);
        const double whole = std::numbers::pi;
        const double turned = std::remainder(std::atan2(a.cross(b), a.dot(b)) - its.angle, 2.0 * whole);
        const bool isBack = std::abs(turned) > whole / 2.0;
        return its.angle > 0.0 ? (isBack ? 3 : 0) : (isBack ? 1 : 2);
    }

    std::string groupRecord(const std::string& handle) {
        const auto count = static_cast<int>(ofGroup_.size());
        auto text = action("ACDBASSOC2DCONSTRAINTGROUP", handle, plan_.handle, plan_.handle, 1, count) + number(90, 2) + group(70, "0")
            + dxf::point(10, {}) + dxf::point(10, {1.0, 0.0}) + dxf::point(10, {0.0, 1.0}) + group(360, "0") + number(90, count);
        std::ranges::for_each(ofGroup_, [&](const auto& its) { text += group(360, its); });
        text += number(90, last_ + 1) + number(90, static_cast<int>(nodes_.size()));
        for (const auto& [id, node] : nodes_) {
            text += group(1, node.kind) + group(330, handle) + number(90, id) + group(70, node.kind.ends_with("Constraint") ? "0" : "1")
                + number(90, static_cast<int>(node.ties.size()));
            std::ranges::for_each(node.ties, [&](int its) { text += number(90, its); });
            text += node.data;
        }
        for (auto& dependency : dependencies_) {
            dependency.owner = handle;
        }
        return text;
    }

    void variables() {
        const auto counted = model::withFormulas(behavior_, {});
        const auto count = behavior_.parameters.size();
        std::vector<model::CalcName> names;
        const auto nameOf = [&](std::size_t i) -> const std::string& { return i < count ? names_.parameters[i] : names_.variables[i - count]; };
        const auto valueAt = [&](std::size_t i) { return i < count ? valueOf(i) : counted ? counted->variables[i - count] : 0.0; };
        for (std::size_t i = 0; i < variables_.size(); ++i) {
            names.push_back({variables_[i].empty() ? std::string{} : nameOf(i), 0.0});
        }
        int index = 1; // the group has the first one
        for (std::size_t i = 0; i < variables_.size(); ++i) {
            if (variables_[i].empty()) {
                continue;
            }
            const auto& written = i < count ? names_.formulas[i] : names_.variableFormulas[i - count];
            const auto formula = written.empty() ? model::calcText({valueAt(i), 0.0, false}) : written;
            std::vector<std::size_t> needs; // AutoCAD wants them as the formula has them
            for (const auto& use : model::namesUsed(formula, names)) {
                if (!std::ranges::contains(needs, use.name)) {
                    needs.push_back(use.name);
                }
            }
            std::string listed;
            int which = 0;
            for (const auto need : needs) {
                const auto handle = plan_.next();
                ++which;
                dependencies_.push_back({
                    "ACDBASSOCVALUEDEPENDENCY", {handle, variables_[need]}, variables_[i], "1011",
                    group(100, "AcDbAssocValueDependency") + number(90, 0) + group(1, "") + group(40, valueAt(need))
                });
                listed += group(360, handle) + number(90, which - 1);
            }
            variableRecords_.emplace_back(
                variables_[i], action("ACDBASSOCVARIABLE", variables_[i], plan_.handle, plan_.handle, ++index, which) + group(100, "AcDbAssocVariable")
                    + number(90, 2) + group(1, nameOf(i)) + group(1, formula) + group(1, "AcDbCalc:1.0") + group(1, "")
                    + group(40, valueAt(i)) + group(290, "0") + group(290, "0") + number(90, which) + listed
            );
        }
    }

    /// Everything that depends on one thing is a chain, which the thing names whole.
    void writeDependencies() {
        std::map<std::string, std::vector<std::string>, std::less<>> chains;
        for (const auto& dependency : dependencies_) {
            chains[dependency.its.on].push_back(dependency.its.handle);
        }
        const auto reactors = [&](const std::vector<std::string>& chain) {
            auto text = group(102, "{ACAD_REACTORS");
            std::ranges::for_each(chain, [&](const auto& handle) { text += group(330, handle); });
            return text + group(102, "}");
        };
        for (auto& [handle, text] : variableRecords_) {
            if (const auto chain = chains.find(handle); chain != chains.end()) {
                const auto own = group(5, handle);
                text.insert(text.find(own) + own.size(), reactors(chain->second));
            }
            out_.records += text;
        }
        for (const auto& handle : plan_.objects) {
            if (const auto chain = chains.find(handle); chain != chains.end()) {
                out_.reactors.emplace(handle, reactors(chain->second));
            }
        }
        std::map<std::string, int, std::less<>> places; // in their owners
        for (const auto& [kind, its, owner, flags, rest] : dependencies_) {
            const auto& chain = chains.at(its.on);
            const auto at = std::ranges::find(chain, its.handle);
            ++out_.counts[kind];
            out_.records += group(0, kind) + group(5, its.handle) + group(330, owner) + group(100, "AcDbAssocDependency")
                + number(90, 2) + number(90, 0);
            std::ranges::for_each(flags, [&](char flag) { out_.records += group(290, std::string_view{&flag, 1}); });
            const bool ofObject = kind == "ACDBASSOCGEOMDEPENDENCY";
            const bool isShown = kind == "ACDBASSOCDEPENDENCY";
            out_.records += number(90, ofObject ? -10000 : 0) + group(330, its.on) + group(290, "0")
                + group(330, at != chain.begin() ? *(at - 1) : std::string{"0"})
                + group(330, at + 1 != chain.end() ? *(at + 1) : std::string{"0"}) + group(360, isShown ? rest : std::string{"0"})
                + number(90, ++places[owner]) + (isShown ? std::string{} : rest);
        }
    }

    std::vector<std::pair<std::string, std::string>> variableRecords_; ///< handles and the text
};

} // namespace

WrittenNetwork networkOf(const NetworkPlan& plan) {
    return NetworkWriter{plan}.write();
}

std::string rootNetwork(const std::string& handle, const std::string& owner, const std::vector<std::string>& networks) {
    const auto count = std::to_string(networks.size());
    auto out = group(0, "ACDBASSOCNETWORK") + group(5, handle) + group(102, "{ACAD_REACTORS") + group(330, owner) + group(102, "}") + group(330, owner)
        + group(100, "AcDbAssocAction") + group(90, "1") + group(90, "0") + group(330, "0") + group(360, "0");
    for (int i = 0; i < 3; ++i) {
        out += group(90, "0");
    }
    out += group(100, "AcDbAssocNetwork") + group(90, "0") + group(90, count) + group(90, count);
    std::ranges::for_each(networks, [&](const auto& its) { out += group(330, its); });
    return out + group(90, "0");
}

} // namespace pongocad::io::dxf
