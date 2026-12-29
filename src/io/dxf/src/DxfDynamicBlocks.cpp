#include "DxfDynamicBlocks.hpp"

#include "DxfConstraints.hpp"
#include "DxfObjects.hpp"
#include "WholeNumber.hpp"

#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/model/BlockFormulas.hpp>
#include <pongocad/core/model/ConstraintSolver.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace pongocad::io::dxf {

namespace {

namespace geo = core::geometry;
namespace model = core::model;
using Kind = model::BlockParameterKind;
using Action = model::BlockActionKind;

constexpr std::string_view kGraph = "ACAD_ENHANCEDBLOCK";
constexpr std::string_view kNetwork = "ACAD_ASSOCNETWORK";
constexpr std::string_view kKeeper = "AcDbDynamicBlockRoundTripPurgePreventer";
constexpr std::string_view kRepresentation = "AcDbBlockRepresentation";
constexpr std::string_view kSource = "AcDbRepData";
constexpr std::string_view kCache = "AppDataCache";
constexpr std::string_view kValues = "ACAD_ENHANCEDBLOCKDATA";
constexpr std::string_view kHistory = "ACAD_ENHANCEDBLOCKHISTORY";
constexpr std::string_view kObjectTag = "AcDbBlockRepETag";
constexpr std::string_view kCopyTag = "AcDbBlockRepBTag";
/// The distance of copies along a size that repeats nothing.
constexpr double kNeverRepeated = 1e9;
constexpr std::string_view kTrueName = "AcDbDynamicBlockTrueName";

/// An object of a block: the points a stretch may move, numbered as in AutoCAD.
struct Shape {
    std::string handle;
    std::vector<geo::Vec2> points;
    bool exact{false}; ///< surely those AutoCAD numbers
    std::uint32_t hiddenIn{0}; ///< see kLooksGroup
    std::vector<std::uint32_t> vertices{}; ///< identifiers of the vertices of a polyline
};

using dxf::pointsOf;
std::vector<geo::Vec2> pointsOf(const std::vector<Group>& record, std::string_view code) {
    std::vector<geo::Vec2> out;
    for (std::size_t i = 0; i + 1 < record.size(); ++i) {
        if (record[i].code == code) {
            out.emplace_back(number(record[i].value), number(record[i + 1].value));
        }
    }
    return out;
}

Shape shapeOf(const std::vector<Group>& record) {
    Shape out{std::string{first(record, "5")}, pointsOf(record, "10")};
    if (isRecord(record, "LINE")) {
        std::ranges::copy(pointsOf(record, "11"), std::back_inserter(out.points));
        out.exact = true;
    } else if (isRecord(record, "LWPOLYLINE")) {
        out.exact = true;
        for (const auto& g : record) {
            if (g.code == "91") {
                out.vertices.push_back(wholeOf<std::uint32_t>(number(g.value)));
            }
        }
    } else if (isRecord(record, "ARC") && !out.points.empty()) {
        const auto end = [&](std::string_view code) {
            return out.points[0] + geo::Vec2::fromPolar(number(first(record, "40")), geo::Angle::fromDegrees(number(first(record, code))));
        };
        out.points = {end("50"), end("51")};
    } else if (isRecord(record, "HATCH") && out.points.size() > 1) {
        out.points = {out.points[1]}; // the first one is the elevation
    } else if (isRecord(record, "DIMENSION") || isRecord(record, "SPLINE")) {
        for (const auto* code : {"13", "14"}) {
            std::ranges::copy(pointsOf(record, code), std::back_inserter(out.points));
        }
    } else if (out.points.size() > 1) {
        out.points.resize(1);
    }
    return out;
}

/// Records that only go on with the one before.
bool isPartOfAnother(const std::vector<Group>& record) {
    return isRecord(record, "ATTRIB") || isRecord(record, "SEQEND") || isRecord(record, "VERTEX");
}

/// The objects of every block of a file, by the names of the blocks.
class Shapes {
public:
    void see(const std::vector<Group>& record) {
        if (isRecord(record, "SECTION")) {
            inBlocks_ = first(record, "2") == "BLOCKS";
        } else if (inBlocks_ && isRecord(record, "BLOCK")) {
            current_ = &blocks_[std::string{trimmed(first(record, "2"))}];
        } else if (isRecord(record, "ENDBLK")) {
            current_ = nullptr;
        } else if (inBlocks_ && current_ != nullptr && !isPartOfAnother(record)) {
            current_->push_back(shapeOf(record));
            current_->back().hiddenIn = static_cast<std::uint32_t>(std::strtoul(std::string{first(record, "60")}.c_str(), nullptr, 10));
        }
    }
    [[nodiscard]] const auto& all() const noexcept { return blocks_; }
    [[nodiscard]] const std::vector<Shape>& of(std::string_view block) const {
        static const std::vector<Shape> kNone;
        const auto it = blocks_.find(block);
        return it != blocks_.end() ? it->second : kNone;
    }

private:
    std::map<std::string, std::vector<Shape>, std::less<>> blocks_;
    std::vector<Shape>* current_{nullptr};
    bool inBlocks_{false};
};

// ---------------------------------------------------------------- reading

/// Whether a formula is just a number.
bool isNumber(const std::string& formula) {
    char* end = nullptr;
    static_cast<void>(std::strtod(formula.c_str(), &end));
    return *end == '\0';
}

/// Whether an object can be seen in a look in which something works that is
/// off in the looks `off`. The others need not agree with the file.
bool meets(const model::BlockBehavior& behavior, std::uint32_t off, std::uint32_t hidden) {
    const auto working = behavior.looks.bits() & ~off;
    return behavior.looks.empty() || (working & ~hidden) != 0;
}

struct ReadGraph {
    RawDynamicBlocks::Definition definition;
    std::vector<std::string> nodes; ///< the numbers of the parameters
    std::string looks;              ///< the number of the one with the looks
    std::vector<std::string> rows{}; ///< the numbers of those with the names of the rows, by lists; empty: none
};

/// How many frames of an action a file has, and whether PongoCAD does the same.
struct GraphReader {
    std::vector<const Kept*> nodes;
    const std::vector<Shape>& shapes;
    const std::unordered_map<std::uint64_t, std::string>& variables; ///< names, by handles
    const RawConstraints& ties;
    ReadGraph out{};
    std::vector<double> drawnAs{}; ///< what the file calls the angle that is drawn, by parameters
    bool failed{false};
    std::string visibilityNode{}; ///< the number of the parameter with the looks
    std::string alignmentNode{};
    std::vector<std::set<std::uint64_t>> active{}; ///< handles of the parameters and actions that work, by looks

    [[nodiscard]] static std::string_view kindOf(const Kept& node) { return node.front().second; }

    bool read() {
        for (const auto* node : nodes) {
            if (kindOf(*node).ends_with("PARAMETER") && kindOf(*node) != "BLOCKLOOKUPPARAMETER" && !own(*node) && !parameter(*node)) {
                return false;
            }
        }
        for (std::size_t i = 0; i < out.nodes.size(); ++i) {
            out.definition.behavior.parameters[i].offIn = offIn(*numbered(out.nodes[i]));
        }
        if (auto& line = out.definition.behavior.alignment) {
            line->offIn = offIn(*numbered(alignmentNode));
        }
        if (!tie()) {
            return false;
        }
        for (const auto* node : nodes) {
            const auto kind = kindOf(*node);
            if (kind == "BLOCKLOOKUPACTION" ? !choice(*node) : kind == "BLOCKPROPERTIESTABLE" ? !table(*node) : kind.ends_with("ACTION") && !action(*node)) {
                return false;
            }
            static constexpr std::array<std::string_view, 17> kPassive{
                "BLOCKLINEARGRIP", "BLOCKROTATIONGRIP", "BLOCKFLIPGRIP", "BLOCKXYGRIP", "BLOCKLOOKUPGRIP", "BLOCKGRIPLOCATIONCOMPONENT",
                "BLOCKLOOKUPPARAMETER", "BLOCKVISIBILITYPARAMETER", "BLOCKVISIBILITYGRIP", "BLOCKBASEPOINTPARAMETER",
                "BLOCKALIGNMENTPARAMETER", "BLOCKALIGNMENTGRIP", "BLOCKPOLARGRIP",
                "BLOCKPROPERTIESTABLE", "BLOCKPROPERTIESTABLEGRIP", "BLOCKUSERPARAMETER", "ACDB_DYNAMICBLOCKPROXYNODE"
            };
            if (!kind.ends_with("ACTION") && !std::ranges::contains(out.nodes, firstOf(*node, "90")) && !std::ranges::contains(kPassive, kind)) {
                return false;
            }
        }
        return !failed && !out.definition.behavior.empty();
    }

    /// Reads the looks, the alignment, or a base point that changes nothing.
    bool own(const Kept& node) {
        if (kindOf(node) == "BLOCKALIGNMENTPARAMETER") {
            failed = failed || !alignment(node);
            return true;
        }
        if (kindOf(node) == "BLOCKUSERPARAMETER") {
            return true; // for a table
        }
        const bool looks = kindOf(node) == "BLOCKVISIBILITYPARAMETER";
        if (!looks && kindOf(node) != "BLOCKBASEPOINTPARAMETER") {
            return false;
        }
        const auto at = pointsOf(partOf(node, "AcDbBlock1PtParameter"), "1010");
        if (at.empty() || (looks ? !visibility(partOf(node, "AcDbBlockVisibilityParameter"), at[0]) : at[0].length() > geo::kDefaultEps)) {
            failed = true;
        } else if (looks) {
            visibilityNode = firstOf(node, "90");
        }
        return true;
    }

    /// One that puts the block across its line has 0 at the end.
    bool alignment(const Kept& node) {
        const auto ends = partOf(node, "AcDbBlock2PtParameter");
        const auto from = pointsOf(ends, "1010");
        const auto to = pointsOf(ends, "1011");
        auto& line = out.definition.behavior.alignment;
        if (line || from.empty() || to.empty() || from[0].distanceTo(to[0]) <= geo::kDefaultEps
            || firstOf(partOf(node, "AcDbBlockAlignmentParameter"), "280") != "1") {
            return false;
        }
        line = model::BlockAlignment{from[0], (to[0] - from[0]).normalized()};
        alignmentNode = firstOf(node, "90");
        return true;
    }

    bool visibility(const Kept& part, const geo::Vec2& position) {
        auto& looks = out.definition.behavior.looks;
        if (!looks.empty()) {
            return false;
        }
        looks.name = firstOf(part, "301");
        looks.position = position;
        for (const auto& [code, value] : part) {
            if (code == "331") {
                out.definition.sorted.insert(handleOf(value));
            } else if (code == "303") {
                const auto bit = looks.freeBit();
                if (bit == 0 || value.empty() || std::ranges::contains(looks.all, value, &model::BlockLooks::Look::name)) {
                    return false;
                }
                looks.all.push_back({value, bit});
                out.definition.seen.emplace_back();
                active.emplace_back();
            } else if (code == "332" && !looks.empty()) {
                out.definition.seen.back().insert(handleOf(value));
            } else if (code == "333" && !looks.empty()) {
                active.back().insert(handleOf(value));
            }
        }
        return !looks.empty() && !looks.name.empty();
    }

    [[nodiscard]] const Kept* numbered(std::string_view number) const {
        const auto it = std::ranges::find_if(nodes, [&](const Kept* n) { return firstOf(*n, "90") == number; });
        return it != nodes.end() ? *it : nullptr;
    }

    /// The looks a parameter or an action is turned off in.
    [[nodiscard]] std::uint32_t offIn(const Kept& node) const {
        std::uint32_t off = 0;
        for (std::size_t i = 0; i < active.size(); ++i) {
            off |= active[i].contains(handleOf(firstOf(node, "5"))) ? 0U : out.definition.behavior.looks.all[i].bit;
        }
        return off;
    }

    bool parameter(const Kept& node) {
        const auto kind = kindOf(node);
        model::BlockParameter p;
        double drawn = 0.0;
        if (kind == "BLOCKPOINTPARAMETER") {
            const auto at = pointsOf(partOf(node, "AcDbBlock1PtParameter"), "1010");
            if (at.empty()) {
                return false;
            }
            p.kind = Kind::Place;
            p.start = p.end = at[0];
            p.name = firstOf(partOf(node, "AcDbBlockPointParameter"), "303");
        } else {
            if (kind.ends_with("CONSTRAINTPARAMETER")) {
                return measured(node);
            }
            const auto ends = partOf(node, "AcDbBlock2PtParameter");
            const auto starts = pointsOf(ends, "1010");
            const auto finishes = pointsOf(ends, "1011");
            if (starts.empty() || finishes.empty() || starts[0].distanceTo(finishes[0]) <= geo::kDefaultEps) {
                return false;
            }
            p.start = starts[0];
            p.end = finishes[0];
            if (kind == "BLOCKXYPARAMETER" || kind == "BLOCKPOLARPARAMETER") {
                return pair(node, p, firstOf(ends, "177") == "1");
            }
            const bool turn = kind == "BLOCKROTATIONPARAMETER";
            const auto part = partOf(
                node, turn ? "AcDbBlockRotationParameter" : kind == "BLOCKFLIPPARAMETER" ? "AcDbBlockFlipParameter" : "AcDbBlockLinearParameter"
            );
            p.name = firstOf(part, "305");
            if (kind == "BLOCKFLIPPARAMETER") {
                p.kind = Kind::Flip;
            } else if (turn || kind == "BLOCKLINEARPARAMETER") {
                p.kind = turn ? Kind::Turn : Kind::Length;
                p.bothWays = !turn && firstOf(ends, "177") == "1";
                const auto zero = pointsOf(part, "1011");
                const bool asDrawn = zero.empty() || zero[0].distanceTo(p.start) <= geo::kDefaultEps;
                const auto counted = turn && !asDrawn ? (zero[0] - p.start).angle() : (p.end - p.start).angle();
                if (!limits(p, part, "96", 141, counted)) {
                    return false;
                }
                drawn = turn ? ((p.end - p.start).angle() - counted).radians() : 0.0;
            } else {
                return false;
            }
        }
        return add(node, std::move(p), drawn);
    }

    /// One that shows a dimension of the constraints.
    bool measured(const Kept& node) {
        const auto dimension = std::ranges::find(ties.measures, handleOf(firstOf(node, "5")), &RawMeasure::sign);
        if (dimension == ties.measures.end()) {
            return false;
        }
        auto p = parameterOf(*dimension);
        // One that inserts do not show is only a size of the block itself.
        if (p.formula.empty() || (isNumber(p.formula) && firstOf(partOf(node, "AcDbBlockParameter"), "280") != "0")) {
            p.formula.clear();
        }
        for (const auto* name : {"Linear", "Aligned", "Radial", "Diametric", "Angular"}) {
            if (const auto part = partOf(node, std::format("AcDbBlock{}ConstraintParameter", name)); !firstOf(part, "305").empty()) {
                return limits(p, part, "96", 141, {}) && add(node, std::move(p));
            }
        }
        return false;
    }

    /// Takes over the constraints, and the dimensions that only the block has
    /// as parameters that no insert can change.
    bool tie() {
        auto& definition = out.definition;
        auto& behavior = definition.behavior;
        for (const auto& dimension : ties.measures) {
            if (const auto it = std::ranges::find(behavior.parameters, dimension.name, &model::BlockParameter::name); it != behavior.parameters.end()) {
                continue; // read with the parameters
            }
            if (behavior.has(dimension.name)) {
                return false;
            }
            definition.signs.insert(dimension.sign);
            behavior.parameters.push_back(parameterOf(dimension));
            if (dimension.formula.empty()) {
                behavior.parameters.back().formula = std::format("{}", dimension.value);
            }
            out.nodes.emplace_back();
            drawnAs.push_back(0.0);
        }
        behavior.constraints = ties.constraints;
        behavior.variables = ties.variables;
        for (const auto& p : behavior.parameters) {
            const auto it = std::ranges::find(ties.measures, p.name, &RawMeasure::name);
            definition.told.push_back(p.measure && it != ties.measures.end() ? it->value : 0.0);
        }
        const auto help = [&](const std::vector<model::ConstraintPlace>& places) {
            for (const auto& place : places) {
                const auto shape = std::ranges::find_if(shapes, [&](const Shape& s) { return handleOf(s.handle) == place.object.value; });
                if (shape != shapes.end() && shape->hiddenIn != 0 && !definition.sorted.contains(place.object.value)) {
                    definition.helpers.insert(place.object.value);
                }
            }
        };
        std::ranges::for_each(ties.constraints, help, &model::BlockConstraint::places);
        std::ranges::for_each(ties.measures, [&](const auto& dimension) { help(dimension.measure.places); });
        // Of what each insert has of its own formulas see only dimensions.
        const bool isOwn = std::ranges::any_of(nodes, [&](const Kept* node) {
            const auto variable = variables.find(handleOf(firstOf(partOf(*node, "AcDbBlockUserParameter"), "330")));
            return variable != variables.end() && std::ranges::contains(ties.variables, variable->second, &model::BlockVariable::name);
        });
        return !isOwn && std::ranges::all_of(behavior.constraints, [&](auto& c) { return numberSides(c.places); })
            && std::ranges::all_of(behavior.parameters, [&](auto& p) { return !p.measure || numberSides(p.measure->places); });
    }

    /// Sides of polylines get their numbers instead of identifiers.
    [[nodiscard]] bool numberSides(std::vector<model::ConstraintPlace>& places) const {
        for (auto& place : places) {
            const auto shape = std::ranges::find_if(shapes, [&](const Shape& s) { return handleOf(s.handle) == place.object.value; });
            if (shape == shapes.end()) {
                return false;
            }
            if (!shape->vertices.empty() || place.part != 0) { // only sides have a number
                const auto side = sideOf(shape->vertices, place.part);
                if (!side) {
                    return false;
                }
                place.part = *side;
            }
        }
        return true;
    }

    bool add(const Kept& node, model::BlockParameter p, double drawn = 0.0) {
        if (p.name.empty() || out.definition.behavior.has(p.name)) {
            return false;
        }
        out.definition.behavior.parameters.push_back(std::move(p));
        out.nodes.emplace_back(firstOf(node, "90"));
        drawnAs.push_back(drawn);
        return true;
    }

    /// A width with a height, or a length with an angle: one parameter there, two here.
    bool pair(const Kept& node, model::BlockParameter one, bool bothWays) {
        const bool polar = kindOf(node) == "BLOCKPOLARPARAMETER";
        const auto part = partOf(node, polar ? "AcDbBlockPolarParameter" : "AcDbBlockXYParameter");
        auto other = one;
        one.joined = true;
        if (polar) {
            other.kind = Kind::Turn;
            one.name = firstOf(part, "305");
            other.name = firstOf(part, "307");
        } else {
            if (geo::isZero(one.end.x - one.start.x) || geo::isZero(one.end.y - one.start.y)) {
                return false;
            }
            one.end.y = one.start.y;
            other.end.x = other.start.x;
            one.name = firstOf(part, "306");
            other.name = firstOf(part, "305");
            one.bothWays = other.bothWays = bothWays;
        }
        // Here angles are counted from the X axis.
        const double drawn = polar ? (other.end - other.start).angle().radians() : 0.0;
        return !(polar && bothWays) && limits(one, part, "96", polar ? 141 : 142, {}) && limits(other, part, "97", polar ? 145 : 146, {})
            && add(node, std::move(one)) && add(node, std::move(other), drawn);
    }

    /// The groups of the limits start with `first`; `flags` says which there are.
    /// Angles are counted from `zero`.
    static bool limits(model::BlockParameter& p, const Kept& part, std::string_view flags, int first, geo::Angle zero) {
        const int which = std::atoi(std::string{firstOf(part, flags)}.c_str());
        const auto limit = [&](int bit, int code) { return (which & bit) != 0 ? number(firstOf(part, std::to_string(code))) : 0.0; };
        p.step = std::max(limit(4, first + 2), 0.0);
        p.least = limit(1, first);
        p.most = limit(2, first + 1);
        if (p.kind == Kind::Length) {
            p.least = std::max(p.least, 0.0);
            p.most = std::max(p.most, 0.0);
        }
        if ((which & 8) != 0) {
            for (const auto& [code, value] : part) {
                if (code == std::to_string(first + 3)) {
                    p.sizes.push_back(number(value));
                }
            }
        }
        if (p.kind == Kind::Turn) {
            constexpr double kTurn = 2.0 * std::numbers::pi;
            if (p.most - p.least >= kTurn - 1e-9) {
                p.least = p.most = 0.0;
            }
            // Here they are counted from the line that is drawn.
            const double drawn = std::remainder(((p.end - p.start).angle() - zero).radians(), kTurn);
            if (std::abs(drawn) > 1e-9) {
                if (p.step > 0.0 && std::abs(std::remainder(drawn, p.step)) > 1e-9) {
                    return false;
                }
                if (p.most > p.least) {
                    const double whole = kTurn * std::round(((p.least + p.most) / 2.0 - drawn) / kTurn);
                    p.least -= drawn + whole;
                    p.most -= drawn + whole;
                }
                std::ranges::for_each(p.sizes, [&](double& size) { size -= drawn; });
            }
        }
        return true;
    }

    /// The number of the parameter an action follows.
    [[nodiscard]] std::optional<std::size_t> owner(std::string_view number) const {
        const auto it = std::ranges::find(out.nodes, number);
        return it != out.nodes.end() ? std::optional{static_cast<std::size_t>(it - out.nodes.begin())} : std::nullopt;
    }

    bool action(const Kept& node) {
        const auto kind = kindOf(node);
        const bool stretch = kind == "BLOCKSTRETCHACTION";
        const bool array = kind == "BLOCKARRAYACTION";
        const bool turn = kind == "BLOCKROTATEACTION";
        const bool flip = kind == "BLOCKFLIPACTION";
        const bool scale = kind == "BLOCKSCALEACTION";
        if (kind == "BLOCKPOLARSTRETCHACTION") {
            return polarStretch(node);
        }
        if (!stretch && !array && !turn && !flip && !scale && kind != "BLOCKMOVEACTION") {
            return false;
        }
        const auto part = partOf(
            node, stretch ? "AcDbBlockStretchAction"
                : array   ? "AcDbBlockArrayAction"
                : turn    ? "AcDbBlockRotationAction"
                : flip    ? "AcDbBlockFlipAction"
                : scale   ? "AcDbBlockScaleAction"
                          : "AcDbBlockMoveAction"
        );
        auto at = owner(firstOf(part, turn || scale ? "94" : "92"));
        if (!at) {
            return false;
        }
        auto& behavior = out.definition.behavior;
        const auto turned = behavior.turnOf(*at);
        const auto height = !turned ? behavior.partnerOf(*at) : std::nullopt;
        if ((turned && stretch) || (height && scale)) {
            return false; // does not turn its objects; scales unevenly
        }
        at = turned && turn ? turned : at;
        auto& p = behavior.parameters[*at];
        const auto wanted = turn ? Kind::Turn : flip ? Kind::Flip : p.kind;
        if (p.kind != wanted || ((p.kind == Kind::Turn) != turn) || ((p.kind == Kind::Flip) != flip) || ((array || scale) && p.kind != Kind::Length)) {
            return false;
        }
        model::BlockAction made;
        made.offIn = offIn(node);
        made.kind = stretch ? Action::Stretch : array ? Action::Array : scale ? Action::Scale : Action::Move;
        if (turn || scale) {
            // What stays in place: a point, or the start of the parameter and so far from it.
            const auto base = partOf(node, "AcDbBlockActionWithBasePt");
            const auto point = pointsOf(base, "1011");
            const bool follows = firstOf(base, "280") != "0";
            if (point.empty() || (follows ? point[0].length() : turn ? point[0].distanceTo(p.start) : 0.0) > 1e-6) {
                return false;
            }
            if (!follows && scale) {
                made.base = point[0];
            }
        }
        // Which of a width and a height it follows.
        const auto type = height && (stretch || kind == "BLOCKMOVEACTION") ? firstOf(part, "280") : std::string_view{};
        std::vector<std::pair<std::size_t, double>> followed; // with the spacing
        if (type != "2") {
            followed.emplace_back(*at, 0.0);
        }
        if (height && type != "1") {
            followed.emplace_back(*height, 0.0);
        }
        if (array) {
            for (auto& [which, spacing] : followed) {
                spacing = number(firstOf(part, which == *at ? "141" : "140"));
                if (spacing <= geo::kDefaultEps) {
                    return false;
                }
            }
            std::erase_if(followed, [](const auto& f) { return f.second >= kNeverRepeated; });
        } else if (!turn && !flip && !scale) {
            const auto by = firstOf(part, "301");
            made.atStart = by == "BaseXDelta";
            if (by != "EndXDelta" && by != "XDelta" && !(made.atStart && p.bothWays)) {
                return false; // the start of a length can be pulled alone
            }
            made.factor = number(firstOf(part, "140"));
            const double angle = std::remainder(number(firstOf(part, "141")), 2.0 * std::numbers::pi);
            if (std::abs(std::abs(angle) - std::numbers::pi) < 1e-6) {
                made.factor = -made.factor;
            } else if (std::abs(angle) > 1e-6) {
                made.angle = angle;
            }
        }
        RawDynamicBlocks::Selection selection{*at, 0, {}, {}, stretch};
        if (stretch) {
            if (!stretchFrame(part, made, p.offIn | made.offIn, scaledBy(out.nodes[*at], made.offIn), selection.objects, {"331", "94", "75"})) {
                return false;
            }
        } else {
            for (const auto& [code, value] : partOf(node, "AcDbBlockAction")) {
                if (code == "330") {
                    const auto handle = handleOf(value);
                    const auto other = std::ranges::find_if(nodes, [&](const Kept* n) { return handleOf(firstOf(*n, "5")) == handle; });
                    if (other == nodes.end()) {
                        selection.objects.insert(handle);
                    } else if (kindOf(**other).ends_with("PARAMETER") && *other != nullptr && firstOf(**other, "90") != out.nodes[*at]) {
                        std::ranges::copy(pointsOf(**other, "1010"), std::back_inserter(selection.others));
                        const auto ends = pointsOf(partOf(**other, "AcDbBlock2PtParameter"), "1011");
                        std::ranges::copy(ends, std::back_inserter(selection.others));
                    }
                }
            }
        }
        for (const auto& [which, spacing] : followed) {
            made.spacing = spacing;
            addAction(which, made, selection);
        }
        return true;
    }

    void addAction(std::size_t parameter, const model::BlockAction& made, RawDynamicBlocks::Selection selection) {
        auto& actions = out.definition.behavior.parameters[parameter].actions;
        selection.parameter = parameter;
        selection.action = actions.size();
        if (!selection.isLeft || !selection.objects.empty()) {
            out.definition.selections.push_back(std::move(selection));
        }
        actions.push_back(made);
    }

    /// Moves the points in a frame and turns their objects, and turns some more.
    bool polarStretch(const Kept& node) {
        const auto part = partOf(node, "AcDbBlockPolarStretchAction");
        const auto at = owner(firstOf(part, "92"));
        const auto turned = at ? out.definition.behavior.turnOf(*at) : std::nullopt;
        if (!turned || firstOf(part, "301") != "EndXDelta" || std::abs(number(firstOf(part, "140"))) > 1e-6) {
            return false;
        }
        model::BlockAction made;
        made.offIn = offIn(node);
        made.factor = number(firstOf(part, "141"));
        RawDynamicBlocks::Selection left{*at, 0, {}, {}, true};
        const auto off = out.definition.behavior.parameters[*at].offIn | made.offIn;
        if (!stretchFrame(part, made, off, scaledBy(out.nodes[*at], made.offIn), left.objects, {"332", "76", "78"})) {
            return false;
        }
        addAction(*at, made, std::move(left));
        RawDynamicBlocks::Selection only{*turned, 0, {}, {}, false};
        for (const auto& [code, value] : part) {
            if (code == "331") {
                only.objects.insert(handleOf(value));
            }
        }
        if (!only.objects.empty()) {
            model::BlockAction turns;
            turns.kind = Action::Move;
            turns.offIn = made.offIn;
            addAction(*turned, turns, std::move(only));
        }
        return true;
    }

    /// Handles of the objects a parameter scales wherever an action that is off in `off` works.
    [[nodiscard]] std::set<std::uint64_t> scaledBy(std::string_view parameter, std::uint32_t off) const {
        std::set<std::uint64_t> scaled;
        for (const auto* node : nodes) {
            if (kindOf(*node) == "BLOCKSCALEACTION" && firstOf(partOf(*node, "AcDbBlockScaleAction"), "94") == parameter
                && (offIn(*node) & ~off) == 0) {
                for (const auto& [code, value] : partOf(*node, "AcDbBlockAction")) {
                    if (code == "330") {
                        scaled.insert(handleOf(value));
                    }
                }
            }
        }
        return scaled;
    }

    /// AutoCAD lists the points. Here the frame decides, except for what the same
    /// length scales and for objects that are not listed at all: those go to `left`.
    struct ListCodes { ///< of an object, of its points and of what comes after them
        std::string_view object;
        std::string_view point;
        std::string_view end;
    };
    [[nodiscard]] bool stretchFrame(
        const Kept& part, model::BlockAction& made, std::uint32_t off, const std::set<std::uint64_t>& scaled,
        std::set<std::uint64_t>& left, const ListCodes& codes
    ) const {
        const auto corners = pointsOf(part, "1011");
        if (corners.size() != 2) {
            return false;
        }
        made.frame = geo::BoundingBox::fromTwoPoints(corners[0], corners[1]);
        std::map<std::uint64_t, std::vector<std::size_t>> listed;
        std::uint64_t object = 0;
        for (const auto& [code, value] : part) {
            if (code == codes.object) {
                object = handleOf(value);
                listed[object];
            } else if (code == codes.point && object != 0) {
                listed[object].push_back(static_cast<std::size_t>(std::atoi(value.c_str())));
            } else if (code == codes.end) {
                break;
            }
        }
        return std::ranges::all_of(shapes, [&](const Shape& shape) {
            if (!meets(out.definition.behavior, off, out.definition.hiddenIn(handleOf(shape.handle)))) {
                return true;
            }
            std::vector<std::size_t> inside;
            for (std::size_t i = 0; i < shape.points.size(); ++i) {
                if (made.frame.contains(shape.points[i])) {
                    inside.push_back(i);
                }
            }
            const auto it = listed.find(handleOf(shape.handle));
            if (scaled.contains(handleOf(shape.handle))) {
                return it == listed.end();
            }
            if (it == listed.end()) {
                if (!inside.empty()) {
                    left.insert(handleOf(shape.handle));
                }
                return true;
            }
            return !shape.exact || it->second == inside;
        });
    }

    /// The parameter whose value is called `taken` in the node of that number.
    [[nodiscard]] std::optional<std::size_t> valueOf(std::string_view number, std::string_view taken) const {
        const auto at = owner(number);
        if (!at) {
            return std::nullopt;
        }
        const auto& behavior = out.definition.behavior;
        const auto turned = behavior.turnOf(*at);
        if (const auto height = !turned ? behavior.partnerOf(*at) : std::nullopt) {
            return taken == "UpdatedDistanceX" ? at : taken == "UpdatedDistanceY" ? height : std::nullopt;
        }
        if (taken == "UpdatedAngle") {
            return turned ? turned : behavior.parameters[*at].kind == Kind::Turn ? at : std::nullopt;
        }
        const auto kind = behavior.parameters[*at].kind;
        return (kind == Kind::Length && taken == "UpdatedDistance") || (kind == Kind::Flip && taken == "UpdatedFlip") ? at : std::nullopt;
    }

    struct Column {
        std::string number;               ///< of the node
        std::string taken{};              ///< which of its values
        bool chosen{false};               ///< rows can be chosen by it
        std::optional<std::size_t> at{};  ///< the parameter; none: a text or the look
        bool look{false};
    };

    /// Adds a cell to the row. Lookups have numbers as texts.
    bool cell(model::BlockChoice::Row& row, const Column& column, const std::string& text) const {
        if (column.at) {
            const bool flip = out.definition.behavior.parameters[*column.at].kind == Kind::Flip;
            const auto flipped = flip ? firstOf(partOf(*numbered(column.number), "AcDbBlockFlipParameter"), "308") : std::string_view{};
            row.values.push_back(flip ? (text == "1" || (!text.empty() && text == flipped) ? 1.0 : 0.0) : number(text) - drawnAs[*column.at]);
            return !text.empty();
        }
        if (column.look) {
            const auto& all = out.definition.behavior.looks.all;
            const auto it = std::ranges::find(all, text, &model::BlockLooks::Look::name);
            row.look = it != all.end() ? it->bit : 0U;
            return it != all.end() || text.empty();
        }
        row.texts.push_back(text);
        return true;
    }

    /// Adds the table when its names are free. The texts of its rows have the
    /// name of the row too, at `named`; without it the values name the row.
    bool addChoice(model::BlockChoice made, std::optional<std::size_t> named, const std::string& number) {
        auto& behavior = out.definition.behavior;
        for (auto& row : made.rows) {
            if (named) {
                row.name = row.texts[*named];
                row.texts.erase(row.texts.begin() + static_cast<std::ptrdiff_t>(*named));
            }
            for (std::size_t i = 0; row.name.empty() || (!named && i < row.values.size()); ++i) {
                if (i >= row.values.size()) {
                    return false; // nothing to call it by
                }
                row.name += std::format("{}{:.6g}", row.name.empty() ? "" : " × ", row.values[i]);
            }
        }
        const auto taken = [&](const std::string& text) {
            return text.empty() || text == made.name || behavior.has(text) || std::ranges::count(made.texts, text) > 1;
        };
        if (made.name.empty() || made.rows.empty() || behavior.has(made.name) || std::ranges::any_of(made.texts, taken)) {
            return false;
        }
        behavior.choices.push_back(std::move(made));
        out.rows.push_back(number);
        return true;
    }

    bool choice(const Kept& node) {
        const auto part = partOf(node, "AcDbBlockLookupAction");
        const auto rows = static_cast<std::size_t>(std::max(std::atoi(std::string{firstOf(part, "92")}.c_str()), 0));
        std::vector<std::string> cells;
        std::vector<Column> columns;
        for (const auto& [code, value] : part) {
            if (code == "302") {
                cells.push_back(value);
            } else if (code == "94") {
                columns.push_back({value});
            } else if (code == "304" && !columns.empty()) {
                columns.back().taken = value;
            } else if (code == "281" && !columns.empty()) {
                columns.back().chosen = value == "1";
            }
        }
        const auto isText = [](const Column& c) { return c.taken == "lookupString"; };
        auto main = std::ranges::find_if(columns, [&](const Column& c) { return isText(c) && c.chosen; });
        main = main != columns.end() ? main : std::ranges::find_if(columns, isText);
        if (main == columns.end()) {
            return true; // no grip opens it
        }
        const auto* list = numbered(main->number);
        const auto place = list != nullptr ? pointsOf(partOf(*list, "AcDbBlock1PtParameter"), "1010") : std::vector<geo::Vec2>{};
        if (place.empty() || columns.size() < 2 || cells.size() != rows * columns.size()) {
            return false;
        }
        model::BlockChoice made{std::string{firstOf(partOf(*list, "AcDbBlockLookUpParameter"), "303")}, place[0]};
        made.offIn = offIn(node) | offIn(*list);
        std::size_t named = 0; // which of the texts
        for (auto& column : columns) {
            column.at = valueOf(column.number, column.taken);
            column.look = column.taken == "VisibilityState" && column.number == visibilityNode;
            if (column.at) {
                made.parameters.push_back(out.definition.behavior.parameters[*column.at].name);
            } else if (&column == &*main) {
                named = made.texts.size();
            } else if (isText(column) && numbered(column.number) != nullptr) {
                made.texts.emplace_back(firstOf(partOf(*numbered(column.number), "AcDbBlockLookUpParameter"), "303"));
            } else if (!column.look) {
                return false;
            }
        }
        for (std::size_t r = 0; r < rows; ++r) {
            model::BlockChoice::Row row;
            for (std::size_t c = 0; c < columns.size(); ++c) {
                if (!cell(row, columns[c], cells[r * columns.size() + c])) {
                    return false;
                }
            }
            made.rows.push_back(std::move(row));
        }
        return addChoice(std::move(made), named, main->number);
    }

    /// A table of properties: the same as a lookup, but with typed values.
    bool table(const Kept& node) {
        const auto place = pointsOf(partOf(node, "AcDbBlock1PtParameter"), "1010");
        const auto part = partOf(node, "AcDbBlockPropertiesTable");
        std::vector<Column> columns;
        std::vector<std::vector<std::string>> rows;
        bool inRows = false;
        std::string type; // of the value that comes next
        for (const auto& [code, value] : part) {
            if (!inRows) {
                if (code == "340" && value != "0") {
                    columns.emplace_back();
                } else if (code == "90" && !columns.empty()) {
                    columns.back().number = value;
                } else if (code == "301" && !columns.empty()) {
                    columns.back().taken = value;
                }
                inRows = code == "92";
            } else if (code == "93") {
                break;
            } else if (!type.empty() && code != "90") {
                rows.back().push_back(value);
                type.clear();
            } else if (code == "90") {
                rows.emplace_back();
            } else if (code == "170" && !rows.empty()) {
                if (value == "-9999") {
                    rows.back().emplace_back();
                } else {
                    type = value;
                }
            }
        }
        if (place.empty()) {
            return false;
        }
        model::BlockChoice made{std::string{firstOf(part, "300")}, place[0]};
        made.offIn = offIn(node);
        std::optional<std::size_t> named;
        std::string nameNode;
        for (auto& column : columns) {
            column.at = valueOf(column.number, column.taken);
            if (column.at) {
                made.parameters.push_back(out.definition.behavior.parameters[*column.at].name);
                continue;
            }
            const auto* user = column.taken == "UserVariable" ? numbered(column.number) : nullptr;
            const auto variable = user != nullptr ? variables.find(handleOf(firstOf(partOf(*user, "AcDbBlockUserParameter"), "330"))) : variables.end();
            if (variable == variables.end()) {
                return false;
            }
            if (!named) { // the first one names the rows
                named = 0;
                made.name = variable->second;
                nameNode = column.number;
            } else {
                made.texts.push_back(variable->second);
            }
        }
        for (const auto& cells : rows) {
            model::BlockChoice::Row row;
            if (cells.size() != columns.size()) {
                return false;
            }
            for (std::size_t c = 0; c < columns.size(); ++c) {
                const bool isNumber = !columns[c].at && !cells[c].empty() && cells[c].find_first_not_of("0123456789.") == std::string::npos;
                if (!cell(row, columns[c], isNumber ? std::format("{:.6g}", number(cells[c])) : cells[c])) {
                    return false;
                }
            }
            made.rows.push_back(std::move(row));
        }
        return made.parameters.empty() || addChoice(std::move(made), named, nameNode);
    }
};

} // namespace

RawDynamicBlocks dynamicBlocksIn(const std::string& dxf) {
    RawDynamicBlocks out;
    if (!dxf.contains(kGraph) && !dxf.contains(kNetwork)) {
        return out;
    }
    struct Insert {
        std::uint64_t handle;
        std::uint64_t dictionary;
        std::string name;
    };
    std::vector<Insert> inserts;
    std::vector<std::pair<std::string, std::pair<std::uint64_t, std::uint64_t>>> records; // names, handles, dictionaries
    std::unordered_map<std::uint64_t, std::map<std::string, std::uint64_t, std::less<>>> dictionaries;
    std::unordered_map<std::uint64_t, Kept> objects;
    std::unordered_map<std::uint64_t, std::string> variables;
    std::vector<std::string> spaces; // names of the records of the model and of the layouts
    Shapes shapes;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        shapes.see(record);
        const auto kind = record.front().value;
        if (kind == "INSERT") {
            inserts.push_back({handleIn(record), dictionaryOf(record), std::string{trimmed(first(record, "2"))}});
        } else if (kind == "BLOCK_RECORD") {
            records.push_back({std::string{trimmed(first(record, "2"))}, {handleIn(record), dictionaryOf(record)}});
            if (std::ranges::any_of(record, [](const Group& g) { return g.code == "1001" && trimmed(g.value) == kCopyTag; })) {
                out.copies.emplace(records.back().first); // unless an insert shows it
            }
            if (const auto& name = records.back().first; name.starts_with("*Model_Space") || name.starts_with("*Paper_Space")) {
                spaces.push_back(name);
            }
        } else if (kind == "DIMENSION") {
            const bool hidden = trimmed(first(record, "8")) == kConstraintLayer;
            if (hidden) {
                out.drawing.signs.insert(handleIn(record));
            }
        } else if (kind == "LWPOLYLINE") {
            if (auto shape = shapeOf(record); !shape.vertices.empty()) {
                out.drawing.vertices.emplace(handleIn(record), std::move(shape.vertices));
            }
        } else if (kind == "DICTIONARY") {
            auto& entries = dictionaries[handleIn(record)];
            std::string_view name;
            for (const auto& g : record) {
                if (g.code == "3") {
                    name = g.value;
                } else if ((g.code == "350" || g.code == "360") && !name.empty()) {
                    entries.emplace(name, handleOf(g.value));
                    name = {};
                }
            }
        }
        if (kind == "ACDBASSOCVARIABLE") {
            variables.emplace(handleIn(record), trimmed(first(record, "1")));
        }
        if (kind == "ACAD_EVALUATION_GRAPH" || kind == "ACDB_BLOCKREPRESENTATION_DATA" || kind == "XRECORD"
                   || (kind.starts_with("BLOCK") && kind != "BLOCK") || kind.starts_with("ACDBASSOC") || kind == "ACDB_DYNAMICBLOCKPROXYNODE") {
            auto& kept = objects[handleIn(record)];
            for (const auto& g : record) {
                kept.emplace_back(g.code, trimmed(g.value));
            }
        }
    });
    const auto entry = [&](std::uint64_t dictionary, std::string_view name) -> std::uint64_t {
        const auto known = dictionaries.find(dictionary);
        if (known == dictionaries.end()) {
            return 0;
        }
        const auto it = known->second.find(name);
        return it != known->second.end() ? it->second : 0;
    };
    const auto object = [&](std::uint64_t handle) -> const Kept* {
        const auto it = objects.find(handle);
        return it != objects.end() ? &it->second : nullptr;
    };

    std::unordered_map<std::uint64_t, std::pair<std::string, ReadGraph>> graphs; // by the records of the blocks
    for (const auto& [name, handles] : records) {
        const auto* graph = object(entry(handles.second, kGraph));
        const auto* network = object(entry(entry(handles.second, kNetwork), kNetwork));
        if (graph == nullptr && network == nullptr) {
            continue;
        }
        if (std::ranges::contains(spaces, name)) {
            if (auto ties = network != nullptr ? constraintsIn(*network, object, Unknown::Skip) : std::nullopt) {
                for (const auto& dimension : ties->measures) {
                    if (!out.drawing.signs.contains(dimension.sign)) {
                        out.drawing.named.insert(dimension.sign);
                    }
                }
                out.drawing.spaces.push_back(std::move(*ties));
            }
            continue;
        }
        std::vector<const Kept*> nodes;
        bool whole = true;
        for (const auto& [code, value] : graph != nullptr ? *graph : Kept{}) {
            if (code == "360") {
                nodes.push_back(object(handleOf(value)));
                whole = whole && nodes.back() != nullptr;
            }
        }
        const auto ties = network != nullptr ? constraintsIn(*network, object) : RawConstraints{};
        if (!ties) {
            continue;
        }
        GraphReader reader{nodes, shapes.of(name), variables, *ties};
        if (whole && reader.read()) {
            reader.out.looks = reader.visibilityNode;
            out.blocks.emplace(name, reader.out.definition);
            graphs.emplace(handles.first, std::pair{name, std::move(reader.out)});
        }
    }

    for (const auto& [name, objectsOfIt] : shapes.all()) {
        for (const auto& shape : objectsOfIt) {
            if (shape.hiddenIn != 0) {
                out.hidden.insert(handleOf(shape.handle));
            }
        }
    }

    std::set<std::string, std::less<>> others; // blocks shown by inserts that stay as they are
    for (const auto& insert : inserts) {
        const auto data = entry(insert.dictionary, kRepresentation);
        const auto* source = data != 0 ? object(entry(data, kSource)) : nullptr;
        const auto graph = source != nullptr ? graphs.find(handleOf(firstOf(*source, "340"))) : graphs.end();
        const auto values = entry(entry(data, kCache), kValues);
        if (graph == graphs.end() || !insert.name.starts_with('*')) {
            others.insert(insert.name);
            continue;
        }
        const auto& [name, read] = graph->second;
        const auto& behavior = read.definition.behavior;
        std::vector<model::BlockValue> drawn;
        for (const auto& p : behavior.parameters) {
            drawn.push_back(p.drawnValue());
        }
        auto shown = model::shownParameters(behavior, drawn);
        for (std::size_t i = 0; i < shown.size(); ++i) {
            const auto* state = object(entry(values, read.nodes[i]));
            if (state == nullptr) {
                continue; // as drawn
            }
            const auto points = pointsOf(*state, "10");
            const auto& measure = behavior.parameters[i].measure;
            if (measure && points.size() > 1) { // which may go across what it measures
                const auto across = points[1] - points[0];
                const double size = measure->kind == model::MeasureKind::Horizontal ? std::abs(across.x)
                    : measure->kind == model::MeasureKind::Vertical                 ? std::abs(across.y)
                                                                                    : across.length();
                if (measure->kind != model::MeasureKind::Angle) {
                    shown[i].end = shown[i].start + geo::Vec2{size, 0.0};
                }
                continue;
            }
            const bool place = behavior.parameters[i].kind == Kind::Place;
            if (!points.empty() && (place || points.size() > 1)) {
                shown[i].start = points[0];
                shown[i].end = points[place ? 0 : 1];
            }
            if (behavior.parameters[i].kind == Kind::Flip) {
                const auto last = std::ranges::find(state->rbegin(), state->rend(), std::string_view{"70"}, [](const auto& g) -> std::string_view { return g.first; });
                shown[i].flipped = last != state->rend() && last->second == "1";
            }
        }
        const auto* look = !read.looks.empty() ? object(entry(values, read.looks)) : nullptr;
        RawDynamicBlocks::Own own{name, std::move(shown), look != nullptr ? std::string{firstOf(*look, "1")} : std::string{}, {}};
        for (const auto& number : read.rows) {
            const auto* row = !number.empty() ? object(entry(values, number)) : nullptr;
            own.rows.push_back(row != nullptr ? std::string{firstOf(*row, "1")} : std::string{});
        }
        out.inserts.emplace(insert.handle, std::move(own));
        out.copies.insert(insert.name);
    }
    for (const auto& name : others) {
        out.copies.erase(name);
    }
    return out;
}

std::uint32_t RawDynamicBlocks::Definition::hiddenIn(std::uint64_t handle) const {
    std::uint32_t out = 0;
    if (sorted.contains(handle)) {
        for (std::size_t i = 0; i < seen.size(); ++i) {
            out |= seen[i].contains(handle) ? 0U : behavior.looks.all[i].bit;
        }
    }
    return out;
}

namespace {

/// Puts ids of the entities in the places of constraints. False when some do
/// not fit or a size in the file is not the one that is drawn.
bool tieTo(
    model::BlockBehavior& behavior, const RawDynamicBlocks::Definition& definition, const std::vector<model::Entity>& entities,
    const std::vector<std::uint64_t>& handles
) {
    const auto rename = [&](std::vector<model::ConstraintPlace>& places) {
        for (auto& place : places) {
            const auto it = std::ranges::find(handles, place.object.value);
            if (it == handles.end()) {
                return false;
            }
            place.object = entities[static_cast<std::size_t>(it - handles.begin())].id;
        }
        return true;
    };
    const model::EntityLookup find = [&](model::EntityId id) -> const model::Entity* {
        const auto it = std::ranges::find(entities, id, &model::Entity::id);
        return it != entities.end() ? &*it : nullptr;
    };
    for (auto& constraint : behavior.constraints) {
        if (!rename(constraint.places)) {
            return false;
        }
    }
    std::erase_if(behavior.constraints, [&](const auto& c) { return isOneCorner(c, find); });
    if (!std::ranges::all_of(behavior.constraints, [&](const auto& c) { return model::canHold(c, find); })) {
        return false;
    }
    for (auto& p : behavior.parameters) {
        if (p.measure && !(rename(p.measure->places) && model::canMeasure(*p.measure, find))) {
            return false;
        }
    }
    model::measureAll(behavior, find);
    for (std::size_t i = 0; i < behavior.parameters.size(); ++i) {
        auto& p = behavior.parameters[i];
        if (!p.measure) {
            continue;
        }
        if (!meetsTold(p, definition.told[i])) {
            return false;
        }
    }
    return !behavior.hasFormulas() || model::withFormulas(behavior, {}).has_value();
}

} // namespace

std::optional<model::BlockBehavior> withFrames(
    const RawDynamicBlocks::Definition& definition, const std::vector<model::Entity>& entities, const std::vector<std::uint64_t>& handles
) {
    auto out = definition.behavior;
    if (!tieTo(out, definition, entities, handles)) {
        return std::nullopt;
    }
    for (const auto& selection : definition.selections) {
        const auto& p = out.parameters[selection.parameter];
        const auto off = p.offIn | p.actions[selection.action].offIn;
        const auto counts = [&](std::size_t i) { return meets(out, off, entities[i].hiddenIn); };
        auto& action = out.parameters[selection.parameter].actions[selection.action];
        auto& frame = action.frame;
        // Tells the objects apart by their boxes.
        const auto spare = [&](const auto& isLeft) {
            for (std::size_t i = 0; i < entities.size(); ++i) {
                if (counts(i) && isLeft(i)) {
                    action.spared.push_back(entities[i].boundingBox());
                }
            }
            for (std::size_t i = 0; i < entities.size(); ++i) {
                if (counts(i) && action.spares(entities[i].boundingBox()) != isLeft(i)) {
                    action.spared.clear();
                    return false;
                }
            }
            return true;
        };
        if (selection.isLeft) {
            if (!spare([&](std::size_t i) { return selection.objects.contains(handles[i]); })) {
                return std::nullopt;
            }
            continue;
        }
        geo::BoundingBox box;
        std::size_t taken = 0;
        std::size_t all = 0;
        for (std::size_t i = 0; i < entities.size(); ++i) {
            if (!counts(i)) {
                continue;
            }
            ++all;
            if (selection.objects.contains(handles[i])) {
                const auto own = entities[i].boundingBox();
                box.expandToInclude(own.min);
                box.expandToInclude(own.max);
                ++taken;
            }
        }
        if (taken == all && taken > 0) {
            frame = model::BlockAction::everything();
            continue;
        }
        const auto fits = [&](geo::BoundingBox tried, bool sparing) {
            const double slack = 1e-6 * std::max({1.0, tried.width(), tried.height()});
            frame = {tried.min - geo::Vec2{slack, slack}, tried.max + geo::Vec2{slack, slack}};
            const auto isInside = [&](std::size_t i) { return model::isGeometryInsideWindow(entities[i].geometry, frame); };
            for (std::size_t i = 0; i < entities.size(); ++i) {
                const bool wanted = selection.objects.contains(handles[i]);
                if (counts(i) && isInside(i) != wanted && (wanted || !sparing)) {
                    return false;
                }
            }
            return !sparing || spare([&](std::size_t i) { return isInside(i) && !selection.objects.contains(handles[i]); });
        };
        auto wide = box; // with the parameters it takes along
        for (const auto& other : selection.others) {
            wide.expandToInclude(other);
        }
        if (!wide.isValid()) {
            continue; // an action of nothing
        }
        const bool alone = box.isValid();
        if (!fits(wide, false) && !(alone && fits(box, false)) && !fits(wide, true) && !(alone && fits(box, true))) {
            return std::nullopt;
        }
    }
    return out;
}

// ---------------------------------------------------------------- writing

std::optional<model::Document> withChangedCopies(const model::Document& document, std::vector<ChangedCopy>& copies) {
    copies.clear();
    std::vector<model::BlockPtr> made;
    int last = 0;
    const auto change = [&](std::vector<model::Entity>& entities) {
        bool any = false;
        for (auto& entity : entities) {
            auto* insert = std::get_if<model::Insert>(&entity.geometry);
            if (insert == nullptr || !insert->block || !insert->block->original) {
                continue;
            }
            any = true;
            const auto& shown = *insert->block;
            const auto same = std::ranges::find_if(copies, [&](const auto& c) { return c.of == shown.name && c.values == shown.values && c.look == shown.look; });
            const auto at = static_cast<std::size_t>(same - copies.begin());
            if (same == copies.end()) {
                std::string name;
                do {
                    name = std::format("*U{}", ++last);
                } while (document.findBlock(name));
                auto traits = shown.traits;
                traits.behavior = {};
                copies.push_back({name, shown.name, shown.values, shown.look});
                made.push_back(model::makeBlock(std::move(name), shown.base, shown.entities, std::move(traits)));
            }
            insert->block = made[at];
        }
        return any;
    };

    auto entities = std::vector<model::Entity>{document.entities().begin(), document.entities().end()};
    bool any = change(entities);
    auto blocks = document.blocks();
    for (auto& block : blocks) {
        auto contents = block->entities;
        if (change(contents)) {
            any = true;
            block = model::makeBlock(block->name, block->base, std::move(contents), block->traits);
        }
    }
    if (!any) {
        return std::nullopt;
    }
    for (std::size_t i = 0; i < made.size(); ++i) { // copies of blocks with such inserts inside
        auto contents = made[i]->entities;
        if (change(contents)) {
            made[i] = model::makeBlock(made[i]->name, made[i]->base, std::move(contents), made[i]->traits);
        }
    }
    blocks.insert(blocks.end(), made.begin(), made.end());
    auto out = document;
    out.setBlocks(std::move(blocks));
    for (const auto& entity : entities) {
        if (std::holds_alternative<model::Insert>(entity.geometry)) {
            out.updateEntity(entity);
        }
    }
    return out;
}

namespace {

/// Numbers of the nodes of one graph.
struct ParameterNodes {
    int parameter{0};
    int end{0};   ///< the grip; its place follows in the next two, of a flip its state in one more
    int start{0}; ///< 0: none
    std::vector<int> actions; ///< 0: written with one of the width
};
struct ChoiceNodes {
    int parameter{0};
    int grip{0};
    std::vector<int> texts; ///< parameters without grips
    int action{0};
};
struct Numbers {
    std::vector<ParameterNodes> parameters;
    std::vector<ChoiceNodes> choices;
    int looks{0}; ///< 0: none
    int looksGrip{0};
    int alignment{0}; ///< 0: none
    int alignmentGrip{0};
};

/// Whether the parameter number `at` is the second one of a pair, which AutoCAD has as one.
bool isSecond(const model::BlockBehavior& behavior, std::size_t at) {
    return at > 0 && behavior.partnerOf(at - 1).has_value();
}
bool isSize(const model::BlockBehavior& behavior, std::size_t first) {
    return behavior.partnerOf(first) && !behavior.turnOf(first);
}

/// The action of a width that does the same with the height as number `k` of
/// the height `at`: AutoCAD has one for both.
std::optional<std::size_t> twinOf(const model::BlockBehavior& behavior, std::size_t at, std::size_t k) {
    if (!isSecond(behavior, at) || !isSize(behavior, at - 1)) {
        return std::nullopt;
    }
    const auto& own = behavior.parameters[at].actions;
    const auto isAlike = [&](model::BlockAction other) {
        other.spacing = own[k].spacing;
        return other == own[k];
    };
    auto before = std::count_if(own.begin(), own.begin() + static_cast<std::ptrdiff_t>(k), isAlike);
    const auto& others = behavior.parameters[at - 1].actions;
    for (std::size_t i = 0; i < others.size(); ++i) {
        if (isAlike(others[i]) && before-- == 0) {
            return i;
        }
    }
    return std::nullopt;
}

Numbers numbersOf(const model::BlockBehavior& behavior) {
    Numbers out;
    int last = 0;
    const auto next = [&](int more = 0) {
        const int number = last + 1;
        last = number + more;
        return number;
    };
    for (std::size_t n = 0; n < behavior.parameters.size(); ++n) {
        const auto& p = behavior.parameters[n];
        ParameterNodes nodes;
        if (isSecond(behavior, n)) {
            nodes = out.parameters.back();
            nodes.actions.clear();
        } else {
            nodes.parameter = next();
            // Not all dimensions have grips there.
            const bool pulled = !p.measure || (p.kind == Kind::Length && p.formula.empty() && p.measure->places.size() > 1);
            nodes.end = pulled ? next(p.kind == Kind::Flip ? 3 : 2) : 0;
            nodes.start = p.kind == Kind::Length && !p.measure && p.bothWays && !behavior.partnerOf(n) ? next(2) : 0;
        }
        for (std::size_t i = 0; i < p.actions.size(); ++i) {
            nodes.actions.push_back(twinOf(behavior, n, i) ? 0 : next());
        }
        out.parameters.push_back(std::move(nodes));
    }
    for (std::size_t i = 0; i < behavior.choices.size(); ++i) {
        ChoiceNodes nodes;
        nodes.parameter = next();
        nodes.grip = next(2);
        std::ranges::for_each(behavior.choices[i].texts, [&](const auto&) { nodes.texts.push_back(next()); });
        nodes.action = next();
        out.choices.push_back(std::move(nodes));
    }
    if (!behavior.looks.empty()) {
        out.looks = next();
        out.looksGrip = next(2);
    }
    if (behavior.alignment) {
        out.alignment = next();
        out.alignmentGrip = next(2);
    }
    return out;
}

/// AutoCAD has no negative shares.
double angleOf(const model::BlockAction& action) {
    const double angle = action.angle + (action.factor < 0.0 ? std::numbers::pi : 0.0);
    return angle < 0.0 ? angle + 2.0 * std::numbers::pi : angle;
}

std::string id(int number) {
    return std::to_string(number);
}

/// The others are written as plain ones: each insert keeps its shape, but
/// AutoCAD cannot change it.
bool isDynamic(const model::BlockDefinition& block) {
    return !block.traits.behavior.empty() && (!block.traits.behavior.ties() || canWriteConstraints(block));
}

/// Whether there is more in it than constraints, which need no graph.
bool hasGraph(const model::BlockBehavior& behavior) {
    return !behavior.parameters.empty() || !behavior.choices.empty() || !behavior.looks.empty() || behavior.alignment;
}

std::string_view shownAs(model::MeasureKind kind) {
    switch (kind) {
        case model::MeasureKind::Distance: return "Aligned";
        case model::MeasureKind::Horizontal: return "Horizontal";
        case model::MeasureKind::Vertical: return "Vertical";
        case model::MeasureKind::Radius: return "Radial";
        case model::MeasureKind::Diameter: return "Diametric";
        case model::MeasureKind::Angle: break;
    }
    return "Angular";
}

class DynamicWriter {
public:
    DynamicWriter(const model::Document& document, const std::vector<ChangedCopy>& copies, const std::vector<TiedSpace>& spaces)
        : document_{document}, copies_{copies}, spaces_{spaces} {}

    std::string write(const std::string& dxf);

private:
    std::string next() { return hex(handle_++); }

    [[nodiscard]] model::BlockPtr dynamicBlock(std::string_view name) const {
        auto block = document_.findBlock(name);
        const bool matched = block && (!block->traits.behavior.ties() || shapes_.of(name).size() == block->entities.size());
        return matched && isDynamic(*block) ? block : nullptr;
    }
    [[nodiscard]] const ChangedCopy* copyNamed(std::string_view name) const {
        const auto it = std::ranges::find(copies_, name, &ChangedCopy::name);
        return it != copies_.end() && dynamicBlock(it->of) ? &*it : nullptr;
    }

    /// Adds an entry to the extension dictionary of the record. Returns the
    /// groups the record needs when it has no such dictionary.
    std::string extend(const std::vector<Group>& record, const std::string& entry) {
        if (const auto known = dictionaryOf(record); known != 0) {
            extended_[hex(known)] += entry;
            return {};
        }
        const auto own = next();
        objects_ += dictionary(own, first(record, "5"), true) + entry;
        return dictionaryLink(own);
    }
    static std::string withLink(const std::vector<Group>& record, const std::string& link) {
        std::string out;
        bool pending = true;
        for (const auto& g : record) {
            out += g.source;
            if (g.code == "5" && std::exchange(pending, false)) {
                out += link;
            }
        }
        return out;
    }

    std::string blockRecord(const std::vector<Group>& record);
    std::string insert(const std::vector<Group>& record, const ChangedCopy& copy);
    /// Gives handles of the parameters. `dependencies`: what joins those with a measure with the network.
    std::vector<std::string> graph(
        const std::string& handle, const std::string& owner, const model::BlockDefinition& block, const std::vector<std::string>& dependencies
    );
    void network(
        const std::string& dictionaryHandle, const std::string& owner, const model::BlockDefinition& block, std::vector<std::string> parameters,
        std::vector<std::string> dependencies
    );
    void beginRoot();
    void take(WrittenNetwork written);
    std::string spaceRecord(const std::vector<Group>& record, const TiedSpace& space);
    /// The hidden dimensions of the model or a layout. They come last there.
    [[nodiscard]] std::string dimensionsIn(std::string_view space) const {
        const auto it = dimensions_.find(space);
        return it != dimensions_.end() ? it->second : std::string{};
    }
    [[nodiscard]] std::string blockObject(const std::vector<Group>& record) const;
    std::string node(std::string_view kind, const std::string& handle, const std::string& graph, int number, std::string_view name = {});
    [[nodiscard]] std::string classes() const;

    const model::Document& document_;
    const std::vector<ChangedCopy>& copies_;
    const std::vector<TiedSpace>& spaces_;
    std::map<model::EntityId, std::string> tied_; ///< handles of the objects of the drawing that constraints hold
    std::map<std::string, std::string, std::less<>> dimensions_; ///< records, by spaces
    Shapes shapes_;
    std::map<std::string, std::string, std::less<>> records_; ///< handles of the blocks, by names
    std::uint64_t handle_{0};
    std::map<std::string, std::string, std::less<>> extended_; ///< entries for dictionaries that are there already
    std::map<std::string, int, std::less<>> counts_;
    std::string objects_;
    std::map<std::string, std::string, std::less<>> reactors_; ///< of objects that constraints hold, by handles
    std::vector<std::string> networks_; ///< of the blocks
    std::string rootNetwork_;           ///< of the drawing; empty: none so far
    std::string rootDictionary_;
    std::string named_; ///< the handle of the dictionary of the whole drawing
};

/// The part every node of a graph begins with.
std::string DynamicWriter::node(std::string_view kind, const std::string& handle, const std::string& graph, int number, std::string_view name) {
    ++counts_[std::string{kind}];
    const auto version = group(98, "33") + group(99, "427");
    auto out = group(0, kind) + group(5, handle) + group(330, graph) + group(100, "AcDbEvalExpr") + group(90, std::to_string(number)) + version;
    if (!name.empty()) {
        out += group(100, "AcDbBlockElement") + group(300, name) + version + group(1071, "0");
    }
    return out;
}

std::vector<std::string> DynamicWriter::graph(
    const std::string& handle, const std::string& owner, const model::BlockDefinition& block, const std::vector<std::string>& dependencies
) {
    struct Edge {
        int from;
        int to;
        int values;   ///< how many the second takes from the first
        int pair{-1}; ///< the edge back, of two that depend on each other
    };
    const auto& behavior = block.traits.behavior;
    const auto names = networkNames(behavior);
    const auto numbers = numbersOf(behavior);
    std::vector<std::pair<int, std::string>> nodes; // numbers and handles
    std::vector<Edge> edges;
    std::string objects;
    // Actions name the objects of the graph too, so their handles come first.
    std::map<int, std::string> handles;
    const auto reserve = [&](int number, int more = 0) {
        for (int i = number; i <= number + more; ++i) {
            handles[i] = next();
        }
    };
    for (std::size_t i = 0; i < numbers.parameters.size(); ++i) {
        const auto& own = numbers.parameters[i];
        if (!isSecond(behavior, i)) {
            reserve(own.parameter);
            if (own.end != 0) {
                reserve(own.end, behavior.parameters[i].kind == Kind::Flip ? 3 : 2);
            }
        }
        if (own.start != 0) {
            reserve(own.start, 2);
        }
        std::ranges::for_each(own.actions, [&](int number) {
            if (number != 0) {
                reserve(number);
            }
        });
    }
    for (const auto& own : numbers.choices) {
        reserve(own.parameter);
        reserve(own.grip, 2);
        std::ranges::for_each(own.texts, [&](int number) { reserve(number); });
        reserve(own.action);
    }
    if (numbers.looks != 0) {
        reserve(numbers.looks);
        reserve(numbers.looksGrip, 2);
    }
    if (numbers.alignment != 0) {
        reserve(numbers.alignment);
        reserve(numbers.alignmentGrip, 2);
    }
    const auto place = [&](int number) {
        nodes.emplace_back(number, handles.at(number));
        return nodes.back().second;
    };
    const auto together = [&](int a, int b) {
        const auto count = static_cast<int>(edges.size());
        edges.push_back({a, b, 1, count + 1});
        edges.push_back({b, a, 1, count});
    };
    const auto grip = [&](std::string_view kind, int number, int parameter, const geo::Vec2& at, std::string_view x, std::string_view y,
                          const std::string& rest, std::string_view name = "Grip", int state = 0) {
        objects += node(kind, place(number), handle, number, name) + group(100, "AcDbBlockGrip") + group(91, id(number + 1))
            + group(92, id(number + 2)) + point(1010, at) + group(280, "1") + group(93, "-1") + rest;
        const auto location = [&](int its, std::string_view what) {
            objects += node("BLOCKGRIPLOCATIONCOMPONENT", place(its), handle, its) + group(100, "AcDbBlockGripExpr") + group(91, id(parameter))
                + group(300, what);
            edges.push_back({parameter, its, 1});
        };
        location(number + 1, x);
        location(number + 2, y);
        if (state != 0) {
            location(state, "UpdatedFlip");
        }
        const bool simple = kind == "BLOCKFLIPGRIP" || kind == "BLOCKLOOKUPGRIP" || kind == "BLOCKVISIBILITYGRIP"
            || kind == "BLOCKALIGNMENTGRIP";
        edges.push_back({number, parameter, simple ? 1 : 2});
    };
    const auto& shapes = shapes_.of(block.name);
    const bool matched = shapes.size() == block.entities.size();
    for (std::size_t i = 0; i < behavior.parameters.size(); ++i) {
        const auto& p = behavior.parameters[i];
        const auto& own = numbers.parameters[i];
        const auto name = std::format(
            "{}{}", p.kind == Kind::Length ? "Linear" : p.kind == Kind::Turn ? "Rotation" : p.kind == Kind::Flip ? "Flip" : "Point", i + 1
        );
        const auto follows = [&](int first, int second, int code, int by, int x, int y) {
            return group(first, "1") + group(code, id(by)) + group(x, "DisplacementX") + group(second, "1") + group(code + 1, id(by))
                + group(y, "DisplacementY");
        };
        const auto common = group(100, "AcDbBlockParameter") + group(280, p.formula.empty() ? "1" : "0") + group(281, "0");
        const auto twoPoints = [&](bool pulled) {
            return common + group(100, "AcDbBlock2PtParameter") + point(1010, p.start) + point(1011, behavior.gripOf(i)) + group(170, "4")
                + group(91, id(p.kind == Kind::Flip ? own.end : own.start)) + group(91, id(pulled ? own.end : 0)) + group(91, "0") + group(91, "0")
                + (own.start != 0 ? follows(171, 172, 92, own.start, 301, 302) : group(171, "0") + group(172, "0"))
                + (pulled ? follows(173, 174, 94, own.end, 303, 304) : group(173, "0") + group(174, "0")) + group(177, p.bothWays ? "1" : "0");
        };
        // `first`: the code of the least one, `more`: what the drawn angle is counted as.
        const auto limitsOf = [](const model::BlockParameter& p, int text, int flags, int first, int amount, double more) {
            const bool turn = p.kind == Kind::Turn;
            const bool limited = p.most > p.least;
            int which = !p.sizes.empty() ? 8 : 0;
            if (which == 0) {
                which = ((turn ? limited : p.least > 0.0) ? 1 : 0) | ((turn ? limited : p.most > 0.0) ? 2 : 0) | (p.step > 0.0 ? 4 : 0);
            }
            const double from = turn && limited ? more : 0.0;
            auto out = group(text, "") + group(flags, id(which)) + group(first, p.least + from) + group(first + 1, p.most + from)
                + group(first + 2, p.step) + group(amount, std::to_string(p.sizes.size()));
            for (const double size : p.sizes) {
                out += group(first + 3, size + (turn ? more : 0.0));
            }
            return out;
        };
        const auto limits = [&] { return limitsOf(p, 307, 96, 141, 175, 0.0); };
        if (const auto partner = behavior.partnerOf(i)) {
            const auto& other = behavior.parameters[*partner];
            const auto corner = behavior.gripOf(i);
            if (behavior.turnOf(i)) {
                objects += node("BLOCKPOLARPARAMETER", place(own.parameter), handle, own.parameter, std::format("Polar{}", i + 1)) + twoPoints(true)
                    + group(100, "AcDbBlockPolarParameter") + group(305, p.name) + group(306, "") + group(307, other.name) + group(308, "")
                    + group(140, p.drawn() / 10.0) + limitsOf(p, 309, 96, 141, 175, 0.0)
                    + limitsOf(other, 410, 97, 145, 176, (p.end - p.start).angle().radians());
                grip("BLOCKPOLARGRIP", own.end, own.parameter, corner, "UpdatedEndX", "UpdatedEndY", group(100, "AcDbBlockPolarGrip"), "End Grip");
            } else {
                objects += node("BLOCKXYPARAMETER", place(own.parameter), handle, own.parameter, std::format("XY{}", i + 1)) + twoPoints(true)
                    + group(100, "AcDbBlockXYParameter") + group(305, other.name) + group(306, p.name) + group(307, "") + group(308, "")
                    + group(141, p.drawn() / 10.0) + group(140, other.drawn() / 10.0) + limitsOf(other, 309, 97, 146, 176, 0.0)
                    + limitsOf(p, 410, 96, 142, 175, 0.0);
                grip("BLOCKXYGRIP", own.end, own.parameter, corner, "UpdatedEndX", "UpdatedEndY", group(100, "AcDbBlockXYGrip"), "End Grip");
            }
        }
        const bool single = !behavior.partnerOf(i) && !isSecond(behavior, i) && !p.measure;
        if (p.measure) {
            const bool turn = p.kind == Kind::Turn;
            const auto shown = shownAs(p.measure->kind);
            const auto kind = std::format("BLOCK{}CONSTRAINTPARAMETER", turn ? "ANGULAR" : p.measure->kind == model::MeasureKind::Distance ? "ALIGNED"
                    : p.measure->kind == model::MeasureKind::Horizontal ? "HORIZONTAL" : p.measure->kind == model::MeasureKind::Vertical ? "VERTICAL"
                    : p.measure->kind == model::MeasureKind::Radius ? "RADIAL" : "DIAMETRIC");
            const bool straight = own.end != 0;
            auto begin = node(kind, place(own.parameter), handle, own.parameter, names->parameters[i]);
            const auto after = group(5, handles.at(own.parameter));
            begin.insert(begin.find(after) + after.size(), group(102, "{ACAD_REACTORS") + group(330, dependencies[i]) + group(102, "}"));
            const bool linear = p.measure->kind == model::MeasureKind::Horizontal || p.measure->kind == model::MeasureKind::Vertical
                || p.measure->kind == model::MeasureKind::Distance;
            objects += begin + twoPoints(straight) + group(100, "AcDbBlockConstraintParameter") + group(330, dependencies[i])
                + group(100, std::format("AcDbBlock{}ConstraintParameter", linear ? "Linear" : shown))
                + (turn ? point(1011, p.start) + point(1012, p.end) : std::string{}) + group(305, names->parameters[i]) + group(306, "")
                + group(140, -p.drawn() / 10.0) + (turn ? group(280, "0") : std::string{}) + limits()
                + (linear ? group(100, std::format("AcDbBlock{}ConstraintParameter", shown)) : std::string{});
            if (straight) {
                const auto way = (p.end - p.start).normalized();
                grip("BLOCKLINEARGRIP", own.end, own.parameter, p.end, "UpdatedEndX", "UpdatedEndY",
                     group(100, "AcDbBlockLinearGrip") + group(140, way.x) + group(141, way.y) + group(142, 0.0), "End Grip");
            }
        }
        if (single) switch (p.kind) {
            case Kind::Length: {
                objects += node("BLOCKLINEARPARAMETER", place(own.parameter), handle, own.parameter, name) + twoPoints(true)
                    + group(100, "AcDbBlockLinearParameter") + group(305, p.name) + group(306, "") + group(140, -p.drawn() / 10.0) + limits();
                const auto arrow = [](const geo::Vec2& v) {
                    return group(100, "AcDbBlockLinearGrip") + group(140, v.x) + group(141, v.y) + group(142, 0.0);
                };
                grip("BLOCKLINEARGRIP", own.end, own.parameter, p.end, "UpdatedEndX", "UpdatedEndY", arrow(p.end - p.start), "End Grip");
                if (own.start != 0) {
                    grip("BLOCKLINEARGRIP", own.start, own.parameter, p.start, "UpdatedBaseX", "UpdatedBaseY", arrow(p.start - p.end), "Base Grip");
                }
                break;
            }
            case Kind::Turn:
                objects += node("BLOCKROTATIONPARAMETER", place(own.parameter), handle, own.parameter, name) + twoPoints(true)
                    + group(100, "AcDbBlockRotationParameter") + group(305, p.name) + group(306, "") + point(1011, p.end)
                    + group(140, p.drawn()) + limits();
                grip("BLOCKROTATIONGRIP", own.end, own.parameter, p.end, "UpdatedEndX", "UpdatedEndY", group(100, "AcDbBlockRotationGrip"));
                break;
            case Kind::Flip: {
                const auto axis = p.end - p.start;
                objects += node("BLOCKFLIPPARAMETER", place(own.parameter), handle, own.parameter, name) + twoPoints(false)
                    + group(100, "AcDbBlockFlipParameter") + group(305, p.name) + group(306, "") + group(307, "Not flipped")
                    + group(308, "Flipped") + point(1012, p.start) + group(309, "UpdatedFlip") + group(96, id(own.end));
                grip(
                    "BLOCKFLIPGRIP", own.end, own.parameter, p.start, "UpdatedBaseX", "UpdatedBaseY",
                    group(100, "AcDbBlockFlipGrip") + group(140, axis.x) + group(141, axis.y) + group(142, 0.0) + group(93, id(own.end + 3)),
                    "Grip", own.end + 3
                );
                break;
            }
            case Kind::Place:
                objects += node("BLOCKPOINTPARAMETER", place(own.parameter), handle, own.parameter, name) + common
                    + group(100, "AcDbBlock1PtParameter") + point(1010, p.start) + group(93, id(own.end))
                    + follows(170, 171, 91, own.end, 301, 302) + group(100, "AcDbBlockPointParameter") + group(303, p.name) + group(304, "")
                    + point(1011, p.start);
                grip("BLOCKXYGRIP", own.end, own.parameter, p.start, "UpdatedX", "UpdatedY", group(100, "AcDbBlockXYGrip"));
                break;
        }

        for (std::size_t k = 0; k < p.actions.size(); ++k) {
            const auto& action = p.actions[k];
            const int number = own.actions[k];
            if (number == 0) {
                continue;
            }
            // Of a width and a height it follows both, only the first or only the second.
            const auto first = isSecond(behavior, i) ? i - 1 : i;
            std::optional<std::size_t> twin;
            for (std::size_t n = 0; first == i && isSize(behavior, i) && n < behavior.parameters[i + 1].actions.size(); ++n) {
                twin = twinOf(behavior, i + 1, n) == k ? n : twin;
            }
            const std::string_view type = !isSize(behavior, first) || twin ? "0" : first == i ? "1" : "2";
            const bool stretch = action.kind == Action::Stretch && (p.kind == Kind::Length || p.kind == Kind::Place);
            const bool array = action.kind == Action::Array && p.kind == Kind::Length;
            const bool polar = stretch && behavior.turnOf(i);
            std::string listed;
            std::string moved;
            int count = 0;
            for (std::size_t n = 0; n < shapes.size(); ++n) {
                const auto& shape = shapes[n];
                std::string inside;
                std::size_t points = 0;
                for (std::size_t at = 0; at < shape.points.size(); ++at) {
                    if (action.frame.contains(shape.points[at])) {
                        inside += group(polar ? 76 : 94, std::to_string(at));
                        ++points;
                    }
                }
                const auto isWhole = [&](const model::BlockAction& its) {
                    return matched ? model::isGeometryInsideWindow(block.entities[n].geometry, its.frame) && !its.spares(block.entities[n].boundingBox())
                                   : !shape.points.empty() && std::ranges::all_of(shape.points, [&](const auto& at) { return its.frame.contains(at); });
                };
                const bool grows = p.kind == Kind::Length
                    && std::ranges::any_of(p.actions, [&](const auto& its) { return its.kind == Action::Scale && isWhole(its); });
                const bool spared = matched && action.spares(block.entities[n].boundingBox());
                if (stretch ? points > 0 && !grows && !spared : isWhole(action)) {
                    listed += group(330, shape.handle);
                    moved += group(polar ? 332 : 331, shape.handle) + group(polar ? 75 : 74, std::to_string(points)) + inside;
                    ++count;
                }
            }
            // The parameters it takes along depend on it.
            std::string others;
            std::string pulled;
            int taken = 0;
            const auto take = [&](int parameter, std::initializer_list<int> grips, int points) {
                others += group(91, id(parameter));
                listed += group(330, handles.at(parameter));
                ++count;
                for (const int its : grips) {
                    if (its != 0) {
                        listed += group(330, handles.at(its));
                        ++count;
                    }
                }
                pulled += group(95, id(parameter)) + group(76, id(points)) + group(94, "0") + (points > 1 ? group(94, "1") : std::string{});
                together(number, parameter);
                ++taken;
            };
            const int objectCount = count;
            if (!array) {
                for (std::size_t n = 0; n < behavior.parameters.size(); ++n) {
                    const auto& other = behavior.parameters[n];
                    const bool own = n == i || behavior.partnerOf(n) == i || behavior.partnerOf(i) == n;
                    if (!own && !isSecond(behavior, n) && !other.measure && action.frame.contains(other.start) && action.frame.contains(behavior.gripOf(n))) {
                        take(numbers.parameters[n].parameter, {numbers.parameters[n].end, numbers.parameters[n].start}, other.kind == Kind::Place ? 1 : 2);
                    }
                }
                for (std::size_t n = 0; n < behavior.choices.size(); ++n) {
                    if (action.frame.contains(behavior.choices[n].position)) {
                        take(numbers.choices[n].parameter, {numbers.choices[n].grip}, 1);
                    }
                }
                if (numbers.looks != 0 && action.frame.contains(behavior.looks.position)) {
                    take(numbers.looks, {numbers.looksGrip}, 1);
                }
                if (numbers.alignment != 0 && action.frame.contains(behavior.alignment->point)) {
                    take(numbers.alignment, {numbers.alignmentGrip}, 2);
                }
            }
            const auto middle = action.takesEverything() ? p.start : action.frame.center();
            const auto begin = [&](std::string_view kind, std::string_view what) {
                return node(kind, place(number), handle, number, std::format("{}{}", what, number)) + group(100, "AcDbBlockAction")
                    + group(70, id(taken)) + others + group(71, id(count)) + listed + point(1010, middle);
            };
            const auto by = id(own.parameter);
            const std::string_view which = action.atStart ? "Base" : "End";
            const auto deltas = group(92, by) + group(301, p.kind == Kind::Place ? "XDelta" : std::format("{}XDelta", which)) + group(93, by)
                + group(302, p.kind == Kind::Place ? "YDelta" : std::format("{}YDelta", which));
            const auto share = group(140, std::abs(action.factor)) + group(141, angleOf(action)) + group(280, type);
            int values = 2;
            if (stretch) {
                auto frame = action.frame;
                if (action.takesEverything()) {
                    constexpr double kFar = 1e9;
                    frame = {{-kFar, -kFar}, {kFar, kFar}};
                }
                if (polar) {
                    values = 6;
                    objects += begin("BLOCKPOLARSTRETCHACTION", "Polar Stretch") + group(100, "AcDbBlockPolarStretchAction") + deltas + group(94, by)
                        + group(303, "Base") + group(95, by) + group(304, "End") + group(96, by) + group(305, "UpdatedBase") + group(97, by)
                        + group(306, "UpdatedEnd") + group(73, "2") + group(1011, frame.max.x) + group(1021, frame.max.y)
                        + group(1011, frame.min.x) + group(1021, frame.min.y) + group(72, "0") + group(74, id(objectCount)) + moved
                        + group(78, "0") + group(141, std::abs(action.factor)) + group(140, angleOf(action)) + group(77, "0");
                } else {
                    objects += begin("BLOCKSTRETCHACTION", "Stretch") + group(100, "AcDbBlockStretchAction") + deltas + group(72, "2")
                        + group(1011, frame.max.x) + group(1021, frame.max.y) + group(1011, frame.min.x) + group(1021, frame.min.y)
                        + group(73, id(objectCount)) + moved + group(75, id(taken)) + pulled + share;
                }
            } else if (array) {
                values = 4;
                objects += begin("BLOCKARRAYACTION", "Array") + group(100, "AcDbBlockArrayAction") + group(92, by) + group(93, by) + group(94, by)
                    + group(95, by) + group(301, "Base") + group(302, "End") + group(303, "UpdatedBase") + group(304, "UpdatedEnd")
                    + group(140, twin ? behavior.parameters[i + 1].actions[*twin].spacing : type == "1" ? kNeverRepeated : action.spacing)
                    + group(141, type == "2" ? kNeverRepeated : action.spacing);
            } else if (action.kind == Action::Scale && p.kind == Kind::Length) {
                values = 5;
                objects += begin("BLOCKSCALEACTION", "Scale") + group(100, "AcDbBlockActionWithBasePt") + group(92, by) + group(93, by)
                    + group(301, "UpdatedBaseX") + group(302, "UpdatedBaseY") + point(1011, action.base.value_or(geo::Vec2{}))
                    + group(280, action.base ? "0" : "1") + point(1012, {}) + group(100, "AcDbBlockScaleAction") + group(94, by) + group(95, by)
                    + group(96, by) + group(303, "Scale") + group(304, "XScale") + group(305, "YScale");
            } else if (p.kind == Kind::Turn) {
                values = 3;
                objects += begin("BLOCKROTATEACTION", "Rotate") + group(100, "AcDbBlockActionWithBasePt") + group(92, by) + group(93, by)
                    + group(301, "UpdatedBaseX") + group(302, "UpdatedBaseY") + point(1011, {}) + group(280, "1") + point(1012, {})
                    + group(100, "AcDbBlockRotationAction") + group(94, by) + group(303, "AngleDelta");
            } else if (p.kind == Kind::Flip) {
                values = 4;
                objects += begin("BLOCKFLIPACTION", "Flip") + group(100, "AcDbBlockFlipAction") + group(92, by) + group(93, by) + group(94, by)
                    + group(95, by) + group(301, "Flip") + group(302, "UpdatedFlip") + group(303, "UpdatedBase") + group(304, "UpdatedEnd");
            } else {
                objects += begin("BLOCKMOVEACTION", "Move") + group(100, "AcDbBlockMoveAction") + deltas + share;
            }
            edges.push_back({own.parameter, number, values});
        }
    }
    for (std::size_t i = 0; i < behavior.choices.size(); ++i) {
        const auto& choice = behavior.choices[i];
        const auto& own = numbers.choices[i];
        const auto text = [&](int number, int itsGrip, const std::string& called, const std::string& name) {
            objects += node("BLOCKLOOKUPPARAMETER", place(number), handle, number, called) + group(100, "AcDbBlockParameter") + group(280, "1")
                + group(281, "0") + group(100, "AcDbBlock1PtParameter") + point(1010, choice.position) + group(93, id(itsGrip)) + group(170, "0")
                + group(171, "0") + group(100, "AcDbBlockLookUpParameter") + group(303, name) + group(304, "") + group(94, id(own.action));
        };
        text(own.parameter, own.grip, std::format("Lookup{}", i + 1), choice.name);
        grip("BLOCKLOOKUPGRIP", own.grip, own.parameter, choice.position, "UpdatedX", "UpdatedY", group(100, "AcDbBlockLookUpGrip"));
        objects += node("BLOCKLOOKUPACTION", place(own.action), handle, own.action, std::format("LookupTable{}", i + 1))
            + group(100, "AcDbBlockAction") + group(70, "0") + group(71, "0") + point(1010, choice.position)
            + group(100, "AcDbBlockLookupAction") + group(92, std::to_string(choice.rows.size()))
            + group(93, std::to_string(choice.parameters.size() + (choice.setsLook() ? 1 : 0) + 1 + choice.texts.size())) + group(301, "");
        const auto indexOf = [&](const std::string& name) {
            return static_cast<std::size_t>(std::ranges::find(behavior.parameters, name, &model::BlockParameter::name) - behavior.parameters.begin());
        };
        for (const auto& row : choice.rows) {
            for (std::size_t n = 0; n < row.values.size(); ++n) {
                const auto which = indexOf(choice.parameters[n]);
                const auto& p = behavior.parameters[which];
                const bool ofPair = p.kind == Kind::Turn && isSecond(behavior, which); // counted from the X axis
                objects += group(302, std::format("{}", row.values[n] + (ofPair ? (p.end - p.start).angle().radians() : 0.0)));
            }
            if (choice.setsLook()) {
                const auto look = std::ranges::find(behavior.looks.all, row.look, &model::BlockLooks::Look::bit);
                objects += group(302, look != behavior.looks.all.end() ? look->name : std::string{});
            }
            objects += group(302, row.name);
            std::ranges::for_each(row.texts, [&](const auto& its) { objects += group(302, its); });
        }
        const auto column = [&](int number, std::string_view type, std::string_view unit, bool isText, bool chosen, std::string_view taken) {
            objects += group(303, "") + group(94, id(number)) + group(95, type) + group(96, unit) + group(282, isText ? "1" : "0")
                + group(305, "Custom") + group(281, chosen ? "1" : "0") + group(304, taken);
        };
        for (const auto& name : choice.parameters) {
            const auto which = indexOf(name);
            const auto kind = behavior.parameters[which].kind;
            const int number = numbers.parameters[which].parameter;
            const bool height = isSecond(behavior, which);
            if (kind == Kind::Turn) {
                column(number, "40", "1", false, false, "UpdatedAngle");
            } else if (kind == Kind::Flip) {
                column(number, "70", "0", false, false, "UpdatedFlip");
            } else {
                column(number, "40", "2", false, false, height ? "UpdatedDistanceY" : isSize(behavior, which) ? "UpdatedDistanceX" : "UpdatedDistance");
            }
            together(number, own.action);
        }
        if (choice.setsLook()) {
            column(numbers.looks, "1", "0", false, false, "VisibilityState");
            together(numbers.looks, own.action);
        }
        column(own.parameter, "1", "0", true, true, "lookupString");
        together(own.action, own.parameter);
        for (const int number : own.texts) {
            column(number, "1", "0", true, false, "lookupString");
            together(own.action, number);
        }
        objects += group(280, "1");
        for (std::size_t n = 0; n < own.texts.size(); ++n) {
            text(own.texts[n], 0, std::format("Lookup{}_{}", i + 1, n + 1), choice.texts[n]);
        }
    }
    if (const auto& line = behavior.alignment) {
        // Long enough to be seen in the block editor.
        geo::BoundingBox box{line->point, line->point};
        for (const auto& entity : block.entities) {
            const auto own = entity.boundingBox();
            box.expandToInclude(own.min);
            box.expandToInclude(own.max);
        }
        const auto arm = line->direction * std::max({box.width(), box.height(), 1.0}) * 0.5;
        objects += node("BLOCKALIGNMENTPARAMETER", place(numbers.alignment), handle, numbers.alignment, "Alignment") + group(100, "AcDbBlockParameter")
            + group(280, "1") + group(281, "0") + group(100, "AcDbBlock2PtParameter") + point(1010, line->point) + point(1011, line->point + arm)
            + group(170, "4") + group(91, id(numbers.alignmentGrip)) + group(91, "0") + group(91, "0") + group(91, "0") + group(171, "0")
            + group(172, "0") + group(173, "0") + group(174, "0") + group(177, "0") + group(100, "AcDbBlockAlignmentParameter") + group(280, "1");
        grip(
            "BLOCKALIGNMENTGRIP", numbers.alignmentGrip, numbers.alignment, line->point, "UpdatedBaseX", "UpdatedBaseY",
            group(100, "AcDbBlockAlignmentGrip") + group(140, arm.x) + group(141, arm.y) + group(142, 0.0)
        );
    }
    if (const auto& looks = behavior.looks; !looks.empty()) {
        const auto& objectsOfIt = shapes_.of(block.name);
        const auto listed = [&](int code, std::uint32_t bit) {
            std::string its;
            int count = 0;
            for (const auto& shape : objectsOfIt) {
                if ((shape.hiddenIn & bit) == 0) {
                    its += group(code, shape.handle);
                    ++count;
                }
            }
            return std::pair{count, its};
        };
        const auto [all, everything] = listed(331, 0);
        // The nodes of a parameter or a list follow each other, its actions last.
        std::map<int, std::uint32_t> off; // by numbers
        const auto turnOff = [&](int from, int to, std::uint32_t bits) {
            for (int i = from; i <= to; ++i) {
                off[i] |= bits;
            }
        };
        for (std::size_t i = 0; i < behavior.parameters.size(); ++i) {
            const auto& p = behavior.parameters[i];
            const auto& own = numbers.parameters[i];
            const int grips = own.start != 0 ? own.start + 2 : own.end != 0 ? own.end + (p.kind == Kind::Flip ? 3 : 2) : own.parameter;
            turnOff(own.parameter, grips, p.offIn);
            for (std::size_t k = 0; k < p.actions.size(); ++k) {
                turnOff(own.actions[k], own.actions[k], p.offIn | p.actions[k].offIn);
            }
        }
        for (std::size_t i = 0; i < behavior.choices.size(); ++i) {
            turnOff(numbers.choices[i].parameter, numbers.choices[i].action, behavior.choices[i].offIn);
        }
        if (behavior.alignment) {
            turnOff(numbers.alignment, numbers.alignmentGrip + 2, behavior.alignment->offIn);
        }
        const auto workingIn = [&](std::uint32_t bit) {
            std::string its;
            int count = 0;
            for (const auto& [number, theirs] : handles) {
                if ((off[number] & bit) == 0) {
                    its += group(333, theirs);
                    ++count;
                }
            }
            return std::pair{count, its};
        };
        objects += node("BLOCKVISIBILITYPARAMETER", place(numbers.looks), handle, numbers.looks, "Visibility") + group(100, "AcDbBlockParameter")
            + group(280, "1") + group(281, "0") + group(100, "AcDbBlock1PtParameter") + point(1010, looks.position)
            + group(93, id(numbers.looksGrip)) + group(170, "0") + group(171, "0") + group(100, "AcDbBlockVisibilityParameter")
            + group(281, "1") + group(301, looks.name) + group(302, "") + group(91, "0") + group(93, id(all)) + everything
            + group(92, std::to_string(looks.all.size()));
        for (const auto& look : looks.all) {
            const auto [count, seen] = listed(332, look.bit);
            const auto [works, working] = workingIn(look.bit);
            objects += group(303, look.name) + group(94, id(count)) + seen + group(95, id(works)) + working;
        }
        grip("BLOCKVISIBILITYGRIP", numbers.looksGrip, numbers.looks, looks.position, "UpdatedX", "UpdatedY", group(100, "AcDbBlockVisibilityGrip"));
    }

    const auto at = [&](int number) {
        const auto it = std::ranges::find(nodes, number, &std::pair<int, std::string>::first);
        return static_cast<int>(it - nodes.begin());
    };
    ++counts_["ACAD_EVALUATION_GRAPH"];
    auto out = group(0, "ACAD_EVALUATION_GRAPH") + group(5, handle) + group(102, "{ACAD_REACTORS") + group(330, owner) + group(102, "}")
        + group(330, owner) + group(100, "AcDbEvalGraph") + group(96, std::to_string(nodes.size())) + group(97, std::to_string(nodes.size()));
    // Every node names its first and last edge in and out, every edge its neighbours.
    const auto neighbour = [&](std::size_t edge, int step, int Edge::* end) {
        const auto count = static_cast<int>(edges.size());
        for (int i = static_cast<int>(edge) + step; i >= 0 && i < count; i += step) {
            if (edges[static_cast<std::size_t>(i)].*end == edges[edge].*end) {
                return i;
            }
        }
        return -1;
    };
    const auto link = [](int edge) { return group(92, std::to_string(edge)); };
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        std::array<int, 4> ends{-1, -1, -1, -1};
        for (std::size_t e = 0; e < edges.size(); ++e) {
            const auto edge = static_cast<int>(e);
            if (edges[e].to == nodes[i].first) {
                ends[0] = ends[0] < 0 ? edge : ends[0];
                ends[1] = edge;
            }
            if (edges[e].from == nodes[i].first) {
                ends[2] = ends[2] < 0 ? edge : ends[2];
                ends[3] = edge;
            }
        }
        out += group(91, std::to_string(i)) + group(93, "32") + group(95, std::to_string(nodes[i].first)) + group(360, nodes[i].second)
            + link(ends[0]) + link(ends[1]) + link(ends[2]) + link(ends[3]);
    }
    for (std::size_t e = 0; e < edges.size(); ++e) {
        out += group(92, std::to_string(e)) + group(93, edges[e].pair < 0 ? "0" : "4") + group(94, std::to_string(edges[e].values))
            + group(91, std::to_string(at(edges[e].from))) + group(91, std::to_string(at(edges[e].to))) + link(neighbour(e, -1, &Edge::to))
            + link(neighbour(e, 1, &Edge::to)) + link(neighbour(e, -1, &Edge::from)) + link(neighbour(e, 1, &Edge::from)) + link(edges[e].pair);
    }
    objects_ += out + objects;

    std::vector<std::string> parameters;
    for (const auto& own : numbers.parameters) {
        parameters.push_back(handles.at(own.parameter));
    }
    return parameters;
}

/// What a block with constraints needs: its network, in a dictionary of its own.
void DynamicWriter::network(
    const std::string& dictionaryHandle, const std::string& owner, const model::BlockDefinition& block, std::vector<std::string> parameters,
    std::vector<std::string> dependencies
) {
    beginRoot();
    const auto handle = next();
    networks_.push_back(handle);
    objects_ += dictionary(dictionaryHandle, owner, false) + group(3, kNetwork) + group(350, handle);
    NetworkPlan plan{block, {}, std::move(parameters), std::move(dependencies), handle, dictionaryHandle, rootNetwork_, static_cast<int>(networks_.size()), [&] { return next(); }, false};
    std::ranges::transform(shapes_.of(block.name), std::back_inserter(plan.objects), &Shape::handle);
    take(networkOf(plan));
}

void DynamicWriter::beginRoot() {
    if (rootNetwork_.empty()) {
        rootNetwork_ = next();
        rootDictionary_ = next();
        extended_[named_] += group(3, kNetwork) + group(350, rootDictionary_);
        ++counts_["ACDBASSOCNETWORK"];
    }
}

void DynamicWriter::take(WrittenNetwork written) {
    objects_ += written.records;
    reactors_.merge(written.reactors);
    for (const auto& [kind, count] : written.counts) {
        counts_[kind] += count;
    }
}

/// The record of the model or of a layout with constraints.
std::string DynamicWriter::spaceRecord(const std::vector<Group>& record, const TiedSpace& space) {
    beginRoot();
    const auto ties = next();
    const auto link = extend(record, group(3, kNetwork) + group(360, ties));
    const auto owner = link.empty() ? hex(dictionaryOf(record)) : hex(handle_ - 1);
    const auto handle = next();
    networks_.push_back(handle);
    objects_ += dictionary(ties, owner, false) + group(3, kNetwork) + group(350, handle);
    NetworkPlan plan{*space.contents, {}, {}, {}, handle, ties, rootNetwork_, static_cast<int>(networks_.size()), [&] { return next(); }, true};
    std::ranges::transform(space.objects, std::back_inserter(plan.objects), [&](model::EntityId id) { return tied_.at(id); });
    for (std::size_t i = 0; i < space.contents->traits.behavior.parameters.size(); ++i) {
        plan.parameters.push_back(next());
        plan.dependencies.push_back(next());
    }
    dimensions_[space.record] = dimensionsOf(
        space, plan.parameters, plan.dependencies, first(record, "5"), document_.currentDimensionStyle().name, space.record != "*Model_Space"
    );
    take(networkOf(plan));
    return withLink(record, link);
}

/// An object of a block: with what follows it, and a polyline with numbers of its vertices.
std::string DynamicWriter::blockObject(const std::vector<Group>& record) const {
    const auto it = reactors_.find(first(record, "5"));
    if (it == reactors_.end()) {
        return withLink(record, {});
    }
    if (!isRecord(record, "LWPOLYLINE")) {
        return withLink(record, it->second);
    }
    std::string out;
    int vertex = 0;
    bool open = false;
    for (const auto& g : record) {
        const bool ofVertex = g.code == "20" || g.code == "40" || g.code == "41" || g.code == "42";
        if (open && !ofVertex) {
            out += group(91, std::to_string(++vertex));
            open = false;
        }
        open = open || g.code == "10";
        if (g.code != "91") {
            out += g.source;
        }
        if (g.code == "5") {
            out += it->second;
        }
    }
    return open ? out + group(91, std::to_string(++vertex)) : out;
}

std::string DynamicWriter::blockRecord(const std::vector<Group>& record) {
    const auto name = trimmed(first(record, "2"));
    if (const auto* copy = copyNamed(name)) {
        return withLink(record, {}) + group(1001, kCopyTag) + group(1070, "1") + group(1005, records_[copy->of]);
    }
    if (const auto space = std::ranges::find(spaces_, name, &TiedSpace::record); space != spaces_.end()) {
        return spaceRecord(record, *space);
    }
    const auto block = dynamicBlock(name);
    if (!block) {
        return withLink(record, {});
    }
    const auto& behavior = block->traits.behavior;
    const bool graphed = hasGraph(behavior);
    const auto graphHandle = next();
    const auto keeper = next();
    const auto ties = next();
    const auto link = extend(
        record, (behavior.ties() ? group(3, kNetwork) + group(360, ties) : std::string{})
                    + (graphed ? group(3, kGraph) + group(360, graphHandle) + group(3, kKeeper) + group(360, keeper) : std::string{})
    );
    // The dictionary is the last thing begun in objects_, or was in the file.
    const auto owner = link.empty() ? hex(dictionaryOf(record)) : hex(handle_ - 1);
    std::vector<std::string> dependencies;
    std::ranges::transform(behavior.parameters, std::back_inserter(dependencies), [&](const auto& p) { return p.measure ? next() : std::string{}; });
    const auto parameters = graphed ? graph(graphHandle, owner, *block, dependencies) : std::vector<std::string>{};
    if (behavior.ties()) {
        network(ties, owner, *block, parameters, dependencies);
    }
    if (!graphed) {
        return withLink(record, link);
    }
    ++counts_["ACDB_DYNAMICBLOCKPURGEPREVENTER_VERSION"];
    objects_ += group(0, "ACDB_DYNAMICBLOCKPURGEPREVENTER_VERSION") + group(5, keeper) + group(102, "{ACAD_REACTORS") + group(330, owner)
        + group(102, "}") + group(330, owner) + group(100, "AcDbDynamicBlockPurgePreventer") + group(70, "1");
    return withLink(record, link) + group(1001, kTrueName) + group(1000, name);
}

std::string DynamicWriter::insert(const std::vector<Group>& record, const ChangedCopy& copy) {
    const auto block = dynamicBlock(copy.of);
    const auto representation = next();
    const auto source = next();
    const auto cache = next();
    const auto values = next();
    const auto history = next();
    const auto link = extend(record, group(3, kRepresentation) + group(360, representation));
    const auto owner = link.empty() ? hex(dictionaryOf(record)) : hex(handle_ - 1);
    ++counts_["ACDB_BLOCKREPRESENTATION_DATA"];
    objects_ += dictionary(representation, owner, true) + group(3, kSource) + group(360, source) + group(3, kCache) + group(360, cache)
        + group(0, "ACDB_BLOCKREPRESENTATION_DATA") + group(5, source) + group(330, representation) + group(100, "AcDbBlockRepresentationData")
        + group(70, "1") + group(340, records_[copy.of]) + dictionary(cache, representation, true) + group(3, kValues) + group(360, values)
        + group(3, kHistory) + group(360, history) + dictionary(values, cache, true);
    std::string states;
    auto past = group(0, "XRECORD") + group(5, history) + group(330, cache) + group(100, "AcDbXrecord") + group(280, "1") + group(1070, "2");
    const auto state = [&](int number, const std::string& data, const std::string& mark) {
        const auto handle = next();
        objects_ += group(3, std::to_string(number)) + group(360, handle);
        states += group(0, "XRECORD") + group(5, handle) + group(330, values) + group(100, "AcDbXrecord") + group(280, "1") + mark
            + group(70, "25") + group(70, "104") + data;
    };
    const auto& behavior = block->traits.behavior;
    const auto numbers = numbersOf(behavior);
    const auto names = networkNames(behavior);
    const auto shown = model::shownParameters(
        behavior.workingIn(behavior.looks.empty() ? 0U : behavior.looks.all[copy.look].bit), copy.values
    );
    const auto mark = [](std::string_view a, std::string_view b) { return group(1071, a) + group(1071, b); };
    const auto normal = group(10, 0.0) + group(20, 0.0) + group(30, -1.0);
    for (std::size_t i = 0; i < behavior.parameters.size(); ++i) {
        const auto& p = behavior.parameters[i];
        const auto& own = numbers.parameters[i];
        const auto ends = point(10, shown[i].start) + point(10, shown[i].end);
        const auto label = group(300, names->parameters[i]);
        if (p.measure) {
            static constexpr std::array<std::array<std::string_view, 2>, 3> kMarks{
                {{"105960582", "676247459"}, {"758938381", "1206874891"}, {"517989848", "1481701003"}}
            };
            const auto kind = p.measure->kind;
            const auto& its = kMarks[kind == model::MeasureKind::Horizontal ? 0U : kind == model::MeasureKind::Vertical ? 1U : 2U];
            state(own.parameter, ends + normal, mark(its[0], its[1]));
            past += group(1071, id(own.parameter)) + label + group(40, copy.values[i].x);
            continue;
        }
        const bool polar = behavior.turnOf(i).has_value();
        if (behavior.partnerOf(i) || isSecond(behavior, i)) {
            if (polar) {
                state(own.parameter, ends + normal + point(10, shown[i].start + geo::Vec2{p.drawn(), 0.0}), mark("11323277", "15401870"));
            } else if (behavior.partnerOf(i)) {
                state(own.parameter, ends + normal, mark("2550941", "3467982"));
            }
            const double more = p.kind == Kind::Turn ? (p.end - p.start).angle().radians() : 0.0;
            past += group(1071, id(own.parameter)) + label + group(40, copy.values[i].x + more);
        } else switch (p.kind) {
            case Kind::Length:
                state(own.parameter, ends, mark("18597260", "25303744"));
                past += group(1071, id(own.parameter)) + label + group(40, copy.values[i].x);
                break;
            case Kind::Turn: {
                const auto from = shown[i].start + (p.end - p.start);
                state(own.parameter, ends + normal + point(10, from), mark("50242585", "68333042"));
                past += group(1071, id(own.parameter)) + label + group(40, copy.values[i].x);
                break;
            }
            case Kind::Flip:
                state(own.parameter, ends + normal + group(70, shown[i].flipped ? "1" : "0"), mark("6887019", "9372877"));
                past += group(1071, id(own.end)) + group(300, "GRIPFLIP") + group(70, shown[i].flipped ? "1" : "0");
                break;
            case Kind::Place: state(own.parameter, point(10, shown[i].start), mark("11324608", "15407465")); break;
        }
        for (std::size_t k = 0; k < own.actions.size(); ++k) {
            const auto& action = p.actions[k];
            const auto angle = group(40, angleOf(action));
            if (own.actions[k] == 0) {
                continue;
            }
            if (p.kind == Kind::Turn) {
                state(own.actions[k], point(10, shown[i].start), mark("4195796", "5656503"));
            } else if (p.kind == Kind::Flip || action.kind == Action::Array || action.kind == Action::Scale) {
                continue; // nothing is kept
            } else if (action.kind == Action::Stretch) {
                state(own.actions[k], angle, polar ? mark("82519608", "111249311") : mark("6895636", "9291323"));
            } else {
                state(own.actions[k], angle, mark("1553528", "2094574"));
            }
        }
    }
    auto drawn = *block; // to ask which rows are chosen
    drawn.values = copy.values;
    drawn.look = copy.look;
    for (std::size_t i = 0; i < behavior.choices.size(); ++i) {
        const auto row = model::chosenRow(drawn, behavior.choices[i]);
        const auto text = [&](int number, const std::string& its) {
            state(number, point(10, behavior.choices[i].position) + group(1, row ? its : "Custom"), mark("18605567", "25317787"));
        };
        text(numbers.choices[i].parameter, row ? behavior.choices[i].rows[*row].name : std::string{});
        for (std::size_t n = 0; n < numbers.choices[i].texts.size(); ++n) {
            text(numbers.choices[i].texts[n], row ? behavior.choices[i].rows[*row].texts[n] : std::string{});
        }
    }
    if (const auto& looks = behavior.looks; !looks.empty()) {
        const auto name = group(1, looks.all[copy.look].name);
        state(numbers.looks, point(10, looks.position) + name, mark("135625452", "184556386"));
        past += group(1071, id(numbers.looks)) + group(300, looks.name) + name;
    }
    objects_ += states + past;
    return withLink(record, link);
}

std::string DynamicWriter::classes() const {
    static const std::map<std::string_view, std::string_view> kNames{
        {"ACAD_EVALUATION_GRAPH", "AcDbEvalGraph"},
        {"BLOCKLINEARPARAMETER", "AcDbBlockLinearParameter"},
        {"BLOCKLINEARGRIP", "AcDbBlockLinearGrip"},
        {"BLOCKXYPARAMETER", "AcDbBlockXYParameter"},
        {"BLOCKPOLARPARAMETER", "AcDbBlockPolarParameter"},
        {"BLOCKPOLARGRIP", "AcDbBlockPolarGrip"},
        {"BLOCKPOLARSTRETCHACTION", "AcDbBlockPolarStretchAction"},
        {"BLOCKGRIPLOCATIONCOMPONENT", "AcDbBlockGripExpr"},
        {"BLOCKSTRETCHACTION", "AcDbBlockStretchAction"},
        {"BLOCKROTATIONPARAMETER", "AcDbBlockRotationParameter"},
        {"BLOCKROTATIONGRIP", "AcDbBlockRotationGrip"},
        {"BLOCKROTATEACTION", "AcDbBlockRotateAction"},
        {"BLOCKFLIPPARAMETER", "AcDbBlockFlipParameter"},
        {"BLOCKFLIPGRIP", "AcDbBlockFlipGrip"},
        {"BLOCKFLIPACTION", "AcDbBlockFlipAction"},
        {"BLOCKPOINTPARAMETER", "AcDbBlockPointParameter"},
        {"BLOCKXYGRIP", "AcDbBlockXYGrip"},
        {"BLOCKMOVEACTION", "AcDbBlockMoveAction"},
        {"BLOCKARRAYACTION", "AcDbBlockArrayAction"},
        {"BLOCKSCALEACTION", "AcDbBlockScaleAction"},
        {"BLOCKALIGNMENTPARAMETER", "AcDbBlockAlignmentParameter"},
        {"BLOCKALIGNMENTGRIP", "AcDbBlockAlignmentGrip"},
        {"BLOCKLOOKUPPARAMETER", "AcDbBlockLookupParameter"},
        {"BLOCKLOOKUPGRIP", "AcDbBlockLookupGrip"},
        {"BLOCKLOOKUPACTION", "AcDbBlockLookupAction"},
        {"BLOCKVISIBILITYPARAMETER", "AcDbBlockVisibilityParameter"},
        {"BLOCKVISIBILITYGRIP", "AcDbBlockVisibilityGrip"},
        {"ACDB_DYNAMICBLOCKPURGEPREVENTER_VERSION", "AcDbDynamicBlockPurgePreventer"},
        {"ACDB_BLOCKREPRESENTATION_DATA", "AcDbBlockRepresentationData"},
        {"BLOCKHORIZONTALCONSTRAINTPARAMETER", "AcDbBlockHorizontalConstraintParameter"},
        {"BLOCKVERTICALCONSTRAINTPARAMETER", "AcDbBlockVerticalConstraintParameter"},
        {"BLOCKALIGNEDCONSTRAINTPARAMETER", "AcDbBlockAlignedConstraintParameter"},
        {"BLOCKRADIALCONSTRAINTPARAMETER", "AcDbBlockRadialConstraintParameter"},
        {"BLOCKDIAMETRICCONSTRAINTPARAMETER", "AcDbBlockDiametricConstraintParameter"},
        {"BLOCKANGULARCONSTRAINTPARAMETER", "AcDbBlockAngularConstraintParameter"},
        {"BLOCKPARAMDEPENDENCYBODY", "AcDbBlockParameterDependencyBody"},
        {"ASSOCDIMDEPENDENCYBODY", "AcDbAssocDimDependencyBody"},
        {"ACDBASSOCNETWORK", "AcDbAssocNetwork"},
        {"ACDBASSOCVARIABLE", "AcDbAssocVariable"},
        {"ACDBASSOCDEPENDENCY", "AcDbAssocDependency"},
        {"ACDBASSOCVALUEDEPENDENCY", "AcDbAssocValueDependency"},
        {"ACDBASSOCGEOMDEPENDENCY", "AcDbAssocGeomDependency"},
        {"ACDBASSOC2DCONSTRAINTGROUP", "AcDbAssoc2dConstraintGroup"},
    };
    std::string out;
    for (const auto& [name, count] : counts_) {
        out += group(0, "CLASS") + group(1, name) + group(2, kNames.at(name)) + group(3, "ObjectDBX Classes")
            + group(90, name.starts_with("ACDBASSOC") || name.starts_with("ASSOC") ? "1025" : name == "BLOCKPARAMDEPENDENCYBODY" ? "1" : "1153")
            + group(91, std::to_string(count)) + group(280, "0") + group(281, "0");
    }
    return out;
}

std::string DynamicWriter::write(const std::string& dxf) {
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        shapes_.see(record);
        for (const auto& g : record) {
            if (const auto id = markedTie(g)) {
                tied_.emplace(*id, first(record, "5"));
            }
        }
        if (isRecord(record, "BLOCK_RECORD")) {
            records_.emplace(trimmed(first(record, "2")), first(record, "5"));
        } else if (isRecord(record, "DICTIONARY") && named_.empty()) {
            named_ = first(record, "5");
        }
    });
    std::string out;
    out.reserve(dxf.size() + dxf.size() / 4);
    std::size_t seed = 0; // where the next free handle and the classes go
    std::size_t classesAt = 0;
    std::string_view section;
    std::string_view table;
    std::string_view tableHandle;
    const std::vector<Shape>* originals = nullptr; // of the block being written
    std::size_t object = 0;
    std::uint32_t firstLook = 0; // its bit, of the block being written
    std::string_view written;    // the name of that block
    const bool layered = document_.findLayerByName(kConstraintLayer) != nullptr
        || std::ranges::all_of(spaces_, [](const auto& space) { return space.contents->traits.behavior.parameters.empty(); });
    const auto write = [&](const std::vector<Group>& record) {
        const auto name = trimmed(first(record, "2"));
        if (isRecord(record, "SECTION")) {
            section = first(record, "2");
            bool seedNext = false;
            for (const auto& g : record) {
                if (seedNext && g.code == "5") {
                    handle_ = handleOf(g.value);
                    seed = out.size();
                    seedNext = false;
                    continue; // written at the end
                }
                seedNext = g.code == "9" && g.value == "$HANDSEED";
                out += g.source;
            }
            return;
        }
        if (isRecord(record, "ENDSEC") && section == "CLASSES") {
            classesAt = out.size();
        } else if (isRecord(record, "ENDSEC") && section == "OBJECTS") {
            out += objects_;
            if (!networks_.empty()) {
                out += dictionary(rootDictionary_, named_, false) + group(3, kNetwork) + group(350, rootNetwork_)
                    + dxf::rootNetwork(rootNetwork_, rootDictionary_, networks_);
            }
        } else if (isRecord(record, "TABLE")) {
            table = first(record, "2");
            tableHandle = first(record, "5");
        } else if (isRecord(record, "ENDTAB") && table == "LAYER" && !layered) {
            out += group(0, "LAYER") + group(5, next()) + group(330, tableHandle) + group(100, "AcDbSymbolTableRecord")
                + group(100, "AcDbLayerTableRecord") + group(2, kConstraintLayer) + group(70, "0") + group(62, "7") + group(6, "CONTINUOUS")
                + group(370, "-3") + group(390, "F");
        } else if (isRecord(record, "ENDSEC") && section == "ENTITIES") {
            out += dimensionsIn("*Model_Space") + dimensionsIn("*Paper_Space");
        } else if (isRecord(record, "ENDTAB") && table == "APPID") {
            for (const auto application : {kObjectTag, kCopyTag, kTrueName}) {
                out += group(0, "APPID") + group(5, next()) + group(330, tableHandle) + group(100, "AcDbSymbolTableRecord")
                    + group(100, "AcDbRegAppTableRecord") + group(2, application) + group(70, "0");
            }
        } else if (isRecord(record, "BLOCK_RECORD")) {
            out += blockRecord(record);
            return;
        } else if (isRecord(record, "BLOCK")) {
            written = name;
            const auto* copy = copyNamed(name);
            const auto own = dynamicBlock(name);
            firstLook = own && !own->traits.behavior.looks.empty() ? own->traits.behavior.looks.all.front().bit : 0U;
            originals = copy != nullptr ? &shapes_.of(copy->of) : dynamicBlock(name) ? &shapes_.of(name) : nullptr;
            if (copy != nullptr && shapes_.of(name).size() != originals->size()) {
                originals = nullptr; // repeated objects have none
            }
            object = 0;
        } else if (isRecord(record, "ENDBLK")) {
            originals = nullptr;
            if (written != "*Model_Space" && written != "*Paper_Space") {
                out += dimensionsIn(written);
            }
        } else if (isRecord(record, "DICTIONARY")) {
            out += withLink(record, {});
            if (const auto more = extended_.find(first(record, "5")); more != extended_.end()) {
                out += more->second;
            }
            return;
        }
        const auto* copy = isRecord(record, "INSERT") ? copyNamed(name) : nullptr;
        // Only the objects of blocks with looks have the group so far.
        const auto at = out.size();
        out += copy != nullptr ? insert(record, *copy) : blockObject(record);
        if (originals != nullptr && object < originals->size() && (*originals)[object].hiddenIn != 0 && !isRecord(record, "BLOCK")
            && !isPartOfAnother(record)) {
            const auto written = std::format("{}\n{}\n", kLooksGroup, (*originals)[object].hiddenIn);
            if (const auto its = out.find(written, at); its != std::string::npos) {
                const bool hides = ((*originals)[object].hiddenIn & firstLook) != 0;
                out.replace(its, written.size(), hides ? group(kLooksGroup, "1") : std::string{});
            }
        }
        if (originals != nullptr && !isRecord(record, "BLOCK") && !isPartOfAnother(record)) {
            if (object < originals->size()) { // the object it was made of
                out += group(1001, kObjectTag) + group(1070, "1") + group(1071, std::to_string(object)) + group(1005, (*originals)[object].handle);
            }
            ++object;
        }
    };
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        const auto isMark = [](const Group& g) { return markedTie(g).has_value(); };
        if (std::ranges::any_of(record, isMark)) {
            auto clean = record;
            std::erase_if(clean, isMark);
            write(clean);
        } else {
            write(record);
        }
    });
    out.insert(classesAt, classes());
    out.insert(seed, group(5, hex(handle_)));
    return out;
}

} // namespace

std::string withDynamicBlocks(
    const std::string& dxf, const model::Document& document, const std::vector<ChangedCopy>& copies, const std::vector<TiedSpace>& spaces
) {
    if (spaces.empty() && std::ranges::none_of(document.blocks(), [](const auto& block) { return isDynamic(*block); })) {
        return dxf;
    }
    auto dynamic = copies;
    std::erase_if(dynamic, [&](const ChangedCopy& copy) {
        const auto block = document.findBlock(copy.of);
        return !block || !isDynamic(*block);
    });
    return DynamicWriter{document, dynamic, spaces}.write(dxf);
}

} // namespace pongocad::io::dxf
