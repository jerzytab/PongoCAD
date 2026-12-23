#include "DxfBlockLengths.hpp"

#include "DxfObjects.hpp"

#include <microcad/core/geometry/Tolerance.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>

namespace microcad::io::dxf {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

constexpr std::string_view kGraph = "ACAD_ENHANCEDBLOCK";
constexpr std::string_view kKeeper = "AcDbDynamicBlockRoundTripPurgePreventer";
constexpr std::string_view kRepresentation = "AcDbBlockRepresentation";
constexpr std::string_view kSource = "AcDbRepData";
constexpr std::string_view kCache = "AppDataCache";
constexpr std::string_view kValues = "ACAD_ENHANCEDBLOCKDATA";
constexpr std::string_view kHistory = "ACAD_ENHANCEDBLOCKHISTORY";
constexpr std::string_view kObjectTag = "AcDbBlockRepETag";
constexpr std::string_view kCopyTag = "AcDbBlockRepBTag";
constexpr std::string_view kTrueName = "AcDbDynamicBlockTrueName";

/// An object of a block: the points a stretch may move, numbered as in AutoCAD.
struct Shape {
    std::string handle;
    std::vector<geo::Vec2> points;
    bool exact{false}; ///< surely those AutoCAD numbers
};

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
    Shape out{std::string{first(record, "5")}, pointsOf(record, "10"), false};
    if (isRecord(record, "LINE")) {
        std::ranges::copy(pointsOf(record, "11"), std::back_inserter(out.points));
        out.exact = true;
    } else if (isRecord(record, "LWPOLYLINE")) {
        out.exact = true;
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
        }
    }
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

/// A record kept after the file has been gone through.
using Kept = std::vector<std::pair<std::string, std::string>>;

std::string_view firstOf(const Kept& record, std::string_view code) {
    const auto it = std::ranges::find(record, code, [](const auto& g) -> std::string_view { return g.first; });
    return it != record.end() ? std::string_view{it->second} : std::string_view{};
}

/// The groups after the marker of the class `name`, up to the next one.
Kept partOf(const Kept& record, std::string_view name) {
    auto from = std::ranges::find_if(record, [&](const auto& g) { return g.first == "100" && g.second == name; });
    if (from != record.end()) {
        ++from;
    }
    const auto to = std::find_if(from, record.end(), [](const auto& g) { return g.first == "100"; });
    return {from, to};
}

std::vector<geo::Vec2> pointsOf(const Kept& record, std::string_view x) {
    std::vector<geo::Vec2> out;
    for (std::size_t i = 0; i + 1 < record.size(); ++i) {
        if (record[i].first == x) {
            out.emplace_back(number(record[i].second), number(record[i + 1].second));
        }
    }
    return out;
}

struct ReadGraph {
    model::BlockLengths lengths;
    std::vector<std::string> nodes; ///< the numbers of the parameters
};

/// The stretch of a BLOCKSTRETCHACTION, with the parameter it belongs to;
/// nullopt when MicroCAD cannot do the same.
std::optional<std::pair<std::string, model::BlockStretch>> stretchOf(const Kept& action, const std::vector<Shape>& shapes) {
    const auto part = partOf(action, "AcDbBlockStretchAction");
    const auto corners = pointsOf(part, "1011");
    const auto by = firstOf(part, "301");
    if (corners.size() != 2 || (by != "EndXDelta" && by != "BaseXDelta")) {
        return std::nullopt;
    }
    model::BlockStretch out{geo::BoundingBox::fromTwoPoints(corners[0], corners[1]), number(firstOf(part, "140")), by == "BaseXDelta"};
    const double turn = std::abs(number(firstOf(part, "141")));
    if (std::abs(turn - std::numbers::pi) < 1e-6) {
        out.factor = -out.factor;
    } else if (turn > 1e-6) {
        return std::nullopt;
    }
    // AutoCAD lists the objects, here the frame alone decides.
    std::map<std::uint64_t, std::vector<std::size_t>> listed;
    std::uint64_t object = 0;
    for (const auto& [code, value] : part) {
        if (code == "331") {
            object = handleOf(value);
            listed[object];
        } else if (code == "94" && object != 0) {
            listed[object].push_back(static_cast<std::size_t>(std::atoi(value.c_str())));
        } else if (code == "75") {
            break;
        }
    }
    for (const auto& shape : shapes) {
        std::vector<std::size_t> inside;
        for (std::size_t i = 0; i < shape.points.size(); ++i) {
            if (out.frame.contains(shape.points[i])) {
                inside.push_back(i);
            }
        }
        const auto it = listed.find(handleOf(shape.handle));
        if (it == listed.end() ? !inside.empty() : shape.exact && it->second != inside) {
            return std::nullopt;
        }
    }
    return std::pair{std::string{firstOf(part, "92")}, out};
}

std::optional<ReadGraph> lengthsOf(const std::vector<const Kept*>& nodes, const std::vector<Shape>& shapes) {
    ReadGraph out;
    for (const auto* node : nodes) {
        const std::string_view kind = node->front().second;
        if (kind == "BLOCKSTRETCHACTION" || kind == "BLOCKLINEARGRIP" || kind == "BLOCKGRIPLOCATIONCOMPONENT") {
            continue;
        }
        if (kind != "BLOCKLINEARPARAMETER") {
            return std::nullopt;
        }
        const auto ends = partOf(*node, "AcDbBlock2PtParameter");
        const auto part = partOf(*node, "AcDbBlockLinearParameter");
        const auto starts = pointsOf(ends, "1010");
        const auto finishes = pointsOf(ends, "1011");
        if (starts.empty() || finishes.empty() || starts[0].distanceTo(finishes[0]) <= geo::kDefaultEps) {
            return std::nullopt;
        }
        model::BlockLength length{std::string{firstOf(part, "305")}, starts[0], finishes[0]};
        if (length.name.empty() || std::ranges::contains(out.lengths, length.name, &model::BlockLength::name)) {
            return std::nullopt;
        }
        length.bothWays = firstOf(ends, "177") == "1";
        const int limits = std::atoi(std::string{firstOf(part, "96")}.c_str());
        const auto limit = [&](int bit, std::string_view code) { return (limits & bit) != 0 ? std::max(number(firstOf(part, code)), 0.0) : 0.0; };
        length.least = limit(1, "141");
        length.most = limit(2, "142");
        length.step = limit(4, "143");
        if ((limits & 8) != 0) {
            for (const auto& [code, value] : part) {
                if (code == "144") {
                    length.sizes.push_back(number(value));
                }
            }
        }
        out.lengths.push_back(std::move(length));
        out.nodes.emplace_back(firstOf(*node, "90"));
    }
    for (const auto* node : nodes) {
        if (node->front().second != "BLOCKSTRETCHACTION") {
            continue;
        }
        const auto stretch = stretchOf(*node, shapes);
        const auto owner = stretch ? std::ranges::find(out.nodes, stretch->first) : out.nodes.end();
        if (owner == out.nodes.end()) {
            return std::nullopt;
        }
        auto& length = out.lengths[static_cast<std::size_t>(owner - out.nodes.begin())];
        if (stretch->second.atStart && !length.bothWays) {
            return std::nullopt; // its start can be pulled alone
        }
        length.stretches.push_back(stretch->second);
    }
    return out.lengths.empty() ? std::nullopt : std::optional{std::move(out)};
}

} // namespace

RawBlockLengths blockLengthsIn(const std::string& dxf) {
    RawBlockLengths out;
    if (!dxf.contains(kGraph)) {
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
        } else if (kind == "ACAD_EVALUATION_GRAPH" || kind == "ACDB_BLOCKREPRESENTATION_DATA" || kind == "XRECORD"
                   || (kind.starts_with("BLOCK") && kind != "BLOCK") || kind == "ACDB_DYNAMICBLOCKPROXYNODE") {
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
        if (graph == nullptr) {
            continue;
        }
        std::vector<const Kept*> nodes;
        bool whole = true;
        for (const auto& [code, value] : *graph) {
            if (code == "360") {
                nodes.push_back(object(handleOf(value)));
                whole = whole && nodes.back() != nullptr;
            }
        }
        if (auto read = whole ? lengthsOf(nodes, shapes.of(name)) : std::nullopt) {
            out.blocks.emplace(name, read->lengths);
            graphs.emplace(handles.first, std::pair{name, std::move(*read)});
        }
    }

    std::set<std::string, std::less<>> others; // blocks shown by inserts that stay as they are
    for (const auto& insert : inserts) {
        const auto data = entry(insert.dictionary, kRepresentation);
        const auto* source = data != 0 ? object(entry(data, kSource)) : nullptr;
        const auto graph = source != nullptr ? graphs.find(handleOf(firstOf(*source, "340"))) : graphs.end();
        const auto values = entry(entry(data, kCache), kValues);
        bool known = graph != graphs.end() && insert.name.starts_with('*');
        std::vector<double> lengths;
        if (known) {
            const auto& lines = graph->second.second;
            for (std::size_t i = 0; known && i < lines.nodes.size(); ++i) {
                const auto* state = object(entry(values, lines.nodes[i]));
                if (state == nullptr) {
                    lengths.push_back(0.0); // as drawn
                    continue;
                }
                const auto ends = pointsOf(*state, "10");
                known = ends.size() >= 2 && (lines.lengths[i].bothWays || geo::areClose(ends[0], lines.lengths[i].start, 1e-6));
                if (known) {
                    lengths.push_back(ends[0].distanceTo(ends[1]));
                }
            }
        }
        if (!known) {
            others.insert(insert.name);
            continue;
        }
        auto stub = std::make_shared<model::BlockDefinition>();
        stub->name = graph->second.first;
        stub->traits.lengths = graph->second.second.lengths;
        for (std::size_t i = 0; i < lengths.size(); ++i) {
            stub->lengths.push_back(lengths[i] > geo::kDefaultEps ? lengths[i] : stub->traits.lengths[i].drawn());
        }
        out.inserts.emplace(insert.handle, std::move(stub));
        out.copies.insert(insert.name);
    }
    for (const auto& name : others) {
        out.copies.erase(name);
    }
    return out;
}

// ---------------------------------------------------------------- writing

std::optional<model::Document> withStretchedCopies(const model::Document& document, std::vector<StretchedCopy>& copies) {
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
            const auto same = std::ranges::find_if(copies, [&](const auto& c) { return c.of == shown.name && c.lengths == shown.lengths; });
            const auto at = static_cast<std::size_t>(same - copies.begin());
            if (same == copies.end()) {
                std::string name;
                do {
                    name = std::format("*U{}", ++last);
                } while (document.findBlock(name));
                auto traits = shown.traits;
                traits.lengths.clear();
                copies.push_back({name, shown.name, shown.lengths});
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
struct LengthNodes {
    int parameter{0};
    int end{0};   ///< the grip; its place follows in the next two
    int start{0}; ///< 0: none
    std::vector<int> actions;
};

std::vector<LengthNodes> nodesOf(const model::BlockLengths& lengths) {
    std::vector<LengthNodes> out;
    int last = 0;
    const auto next = [&] { return last += 1; };
    for (const auto& length : lengths) {
        LengthNodes nodes;
        nodes.parameter = next();
        nodes.end = next();
        last += 2;
        if (length.bothWays) {
            nodes.start = next();
            last += 2;
        }
        for (std::size_t i = 0; i < length.stretches.size(); ++i) {
            nodes.actions.push_back(next());
        }
        out.push_back(std::move(nodes));
    }
    return out;
}

class LengthWriter {
public:
    LengthWriter(const model::Document& document, const std::vector<StretchedCopy>& copies) : document_{document}, copies_{copies} {}

    std::string write(const std::string& dxf);

private:
    std::string next() { return hex(handle_++); }

    [[nodiscard]] model::BlockPtr dynamicBlock(std::string_view name) const {
        auto block = document_.findBlock(name);
        return block && !block->traits.lengths.empty() ? block : nullptr;
    }
    [[nodiscard]] const StretchedCopy* copyNamed(std::string_view name) const {
        const auto it = std::ranges::find(copies_, name, &StretchedCopy::name);
        return it != copies_.end() ? &*it : nullptr;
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
    std::string insert(const std::vector<Group>& record, const StretchedCopy& copy);
    void graph(const std::string& handle, const std::string& owner, const model::BlockDefinition& block);
    std::string node(std::string_view kind, const std::string& handle, const std::string& graph, int number, std::string_view name = {});
    [[nodiscard]] std::string classes() const;

    const model::Document& document_;
    const std::vector<StretchedCopy>& copies_;
    Shapes shapes_;
    std::map<std::string, std::string, std::less<>> records_; ///< handles of the blocks, by names
    std::uint64_t handle_{0};
    std::map<std::string, std::string, std::less<>> extended_; ///< entries for dictionaries that are there already
    std::map<std::string, int, std::less<>> counts_;
    std::string objects_;
};

/// The part every node of a graph begins with.
std::string LengthWriter::node(std::string_view kind, const std::string& handle, const std::string& graph, int number, std::string_view name) {
    ++counts_[std::string{kind}];
    const auto version = group(98, "33") + group(99, "427");
    auto out = group(0, kind) + group(5, handle) + group(330, graph) + group(100, "AcDbEvalExpr") + group(90, std::to_string(number)) + version;
    if (!name.empty()) {
        out += group(100, "AcDbBlockElement") + group(300, name) + version + group(1071, "0");
    }
    return out;
}

void LengthWriter::graph(const std::string& handle, const std::string& owner, const model::BlockDefinition& block) {
    struct Edge {
        int from;
        int to;
        int values; ///< how many the second takes from the first
    };
    const auto& lengths = block.traits.lengths;
    const auto numbers = nodesOf(lengths);
    std::vector<std::pair<int, std::string>> nodes; // numbers and handles
    std::vector<Edge> edges;
    std::string objects;
    const auto place = [&](int number) {
        nodes.emplace_back(number, next());
        return nodes.back().second;
    };
    const auto& shapes = shapes_.of(block.name);
    for (std::size_t i = 0; i < lengths.size(); ++i) {
        const auto& length = lengths[i];
        const auto& own = numbers[i];
        const auto id = [](int number) { return std::to_string(number); };
        const auto name = i == 0 ? std::string{"Linear"} : std::format("Linear{}", i);

        const auto grips = [&](int first, int second, int code, int by, int x, int y) {
            return group(first, "1") + group(code, id(by)) + group(x, "DisplacementX") + group(second, "1") + group(code + 1, id(by))
                + group(y, "DisplacementY");
        };
        int limits = !length.sizes.empty() ? 8 : 0;
        if (limits == 0) {
            limits = (length.least > 0.0 ? 1 : 0) | (length.most > 0.0 ? 2 : 0) | (length.step > 0.0 ? 4 : 0);
        }
        objects += node("BLOCKLINEARPARAMETER", place(own.parameter), handle, own.parameter, name) + group(100, "AcDbBlockParameter")
            + group(280, "1") + group(281, "0") + group(100, "AcDbBlock2PtParameter") + point(1010, length.start) + point(1011, length.end)
            + group(170, "4") + group(91, id(own.start)) + group(91, id(own.end)) + group(91, "0") + group(91, "0")
            + (own.start != 0 ? grips(171, 172, 92, own.start, 301, 302) : group(171, "0") + group(172, "0"))
            + grips(173, 174, 94, own.end, 303, 304) + group(177, length.bothWays ? "1" : "0") + group(100, "AcDbBlockLinearParameter")
            + group(305, length.name) + group(306, "") + group(140, -length.drawn() / 10.0) + group(307, "") + group(96, id(limits))
            + group(141, length.least) + group(142, length.most) + group(143, length.step) + group(175, std::to_string(length.sizes.size()));
        for (const double size : length.sizes) {
            objects += group(144, size);
        }
        const auto grip = [&](int number, bool atStart) {
            const auto at = atStart ? length.start : length.end;
            const auto across = (atStart ? length.start - length.end : length.end - length.start);
            objects += node("BLOCKLINEARGRIP", place(number), handle, number, atStart ? "Base Grip" : "End Grip") + group(100, "AcDbBlockGrip")
                + group(91, id(number + 1)) + group(92, id(number + 2)) + point(1010, at) + group(280, "1") + group(93, "-1")
                + group(100, "AcDbBlockLinearGrip") + group(140, across.x) + group(141, across.y) + group(142, 0.0);
            for (int k = 1; k <= 2; ++k) {
                objects += node("BLOCKGRIPLOCATIONCOMPONENT", place(number + k), handle, number + k) + group(100, "AcDbBlockGripExpr")
                    + group(91, id(own.parameter)) + group(300, std::format("Updated{}{}", atStart ? "Base" : "End", k == 1 ? "X" : "Y"));
                edges.push_back({own.parameter, number + k, 1});
            }
            edges.push_back({number, own.parameter, 2});
        };
        grip(own.end, false);
        if (own.start != 0) {
            grip(own.start, true);
        }
        for (std::size_t k = 0; k < length.stretches.size(); ++k) {
            const auto& stretch = length.stretches[k];
            const int number = own.actions[k];
            std::string listed;
            std::string moved;
            int count = 0;
            for (const auto& shape : shapes) {
                std::string inside;
                int points = 0;
                for (std::size_t p = 0; p < shape.points.size(); ++p) {
                    if (stretch.frame.contains(shape.points[p])) {
                        inside += group(94, std::to_string(p));
                        ++points;
                    }
                }
                if (points > 0) {
                    listed += group(330, shape.handle);
                    moved += group(331, shape.handle) + group(74, id(points)) + inside;
                    ++count;
                }
            }
            const std::string_view which = stretch.atStart ? "Base" : "End";
            const auto label = std::format("Stretch{}", number);
            objects += node("BLOCKSTRETCHACTION", place(number), handle, number, label) + group(100, "AcDbBlockAction") + group(70, "0")
                + group(71, id(count)) + listed + point(1010, stretch.frame.center()) + group(100, "AcDbBlockStretchAction")
                + group(92, id(own.parameter)) + group(301, std::format("{}XDelta", which)) + group(93, id(own.parameter))
                + group(302, std::format("{}YDelta", which)) + group(72, "2") + group(1011, stretch.frame.max.x)
                + group(1021, stretch.frame.max.y) + group(1011, stretch.frame.min.x) + group(1021, stretch.frame.min.y) + group(73, id(count))
                + moved + group(75, "0") + group(140, std::abs(stretch.factor)) + group(141, stretch.factor < 0.0 ? std::numbers::pi : 0.0)
                + group(280, "0");
            edges.push_back({own.parameter, number, 2});
        }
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
        out += group(92, std::to_string(e)) + group(93, "0") + group(94, std::to_string(edges[e].values))
            + group(91, std::to_string(at(edges[e].from))) + group(91, std::to_string(at(edges[e].to))) + link(neighbour(e, -1, &Edge::to))
            + link(neighbour(e, 1, &Edge::to)) + link(neighbour(e, -1, &Edge::from)) + link(neighbour(e, 1, &Edge::from)) + link(-1);
    }
    objects_ += out + objects;
}

std::string LengthWriter::blockRecord(const std::vector<Group>& record) {
    const auto name = trimmed(first(record, "2"));
    if (const auto* copy = copyNamed(name)) {
        return withLink(record, {}) + group(1001, kCopyTag) + group(1070, "1") + group(1005, records_[copy->of]);
    }
    const auto block = dynamicBlock(name);
    if (!block) {
        return withLink(record, {});
    }
    const auto graphHandle = next();
    const auto keeper = next();
    const auto link = extend(record, group(3, kGraph) + group(360, graphHandle) + group(3, kKeeper) + group(360, keeper));
    // The dictionary is the last thing begun in objects_, or was in the file.
    const auto owner = link.empty() ? hex(dictionaryOf(record)) : hex(handle_ - 1);
    graph(graphHandle, owner, *block);
    ++counts_["ACDB_DYNAMICBLOCKPURGEPREVENTER_VERSION"];
    objects_ += group(0, "ACDB_DYNAMICBLOCKPURGEPREVENTER_VERSION") + group(5, keeper) + group(102, "{ACAD_REACTORS") + group(330, owner)
        + group(102, "}") + group(330, owner) + group(100, "AcDbDynamicBlockPurgePreventer") + group(70, "1");
    return withLink(record, link) + group(1001, kTrueName) + group(1000, name);
}

std::string LengthWriter::insert(const std::vector<Group>& record, const StretchedCopy& copy) {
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
    const auto numbers = nodesOf(block->traits.lengths);
    for (std::size_t i = 0; i < numbers.size(); ++i) {
        const auto& length = block->traits.lengths[i];
        const double now = i < copy.lengths.size() ? copy.lengths[i] : length.drawn();
        state(numbers[i].parameter, point(10, length.startAt(now)) + point(10, length.endAt(now)), group(1071, "18597260") + group(1071, "25303744"));
        for (std::size_t k = 0; k < numbers[i].actions.size(); ++k) {
            state(
                numbers[i].actions[k], group(40, length.stretches[k].factor < 0.0 ? std::numbers::pi : 0.0),
                group(1071, "6895636") + group(1071, "9291323")
            );
        }
        past += group(1071, std::to_string(numbers[i].parameter)) + group(300, length.name) + group(40, now);
    }
    objects_ += states + past;
    return withLink(record, link);
}

std::string LengthWriter::classes() const {
    static const std::map<std::string_view, std::string_view> kNames{
        {"ACAD_EVALUATION_GRAPH", "AcDbEvalGraph"},
        {"BLOCKLINEARPARAMETER", "AcDbBlockLinearParameter"},
        {"BLOCKLINEARGRIP", "AcDbBlockLinearGrip"},
        {"BLOCKGRIPLOCATIONCOMPONENT", "AcDbBlockGripExpr"},
        {"BLOCKSTRETCHACTION", "AcDbBlockStretchAction"},
        {"ACDB_DYNAMICBLOCKPURGEPREVENTER_VERSION", "AcDbDynamicBlockPurgePreventer"},
        {"ACDB_BLOCKREPRESENTATION_DATA", "AcDbBlockRepresentationData"},
    };
    std::string out;
    for (const auto& [name, count] : counts_) {
        out += group(0, "CLASS") + group(1, name) + group(2, kNames.at(name)) + group(3, "ObjectDBX Classes") + group(90, "1153")
            + group(91, std::to_string(count)) + group(280, "0") + group(281, "0");
    }
    return out;
}

std::string LengthWriter::write(const std::string& dxf) {
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        shapes_.see(record);
        if (isRecord(record, "BLOCK_RECORD")) {
            records_.emplace(trimmed(first(record, "2")), first(record, "5"));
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
    eachRecord(dxf, [&](const std::vector<Group>& record) {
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
        } else if (isRecord(record, "TABLE")) {
            table = first(record, "2");
            tableHandle = first(record, "5");
        } else if (isRecord(record, "ENDTAB") && table == "APPID") {
            for (const auto application : {kObjectTag, kCopyTag, kTrueName}) {
                out += group(0, "APPID") + group(5, next()) + group(330, tableHandle) + group(100, "AcDbSymbolTableRecord")
                    + group(100, "AcDbRegAppTableRecord") + group(2, application) + group(70, "0");
            }
        } else if (isRecord(record, "BLOCK_RECORD")) {
            out += blockRecord(record);
            return;
        } else if (isRecord(record, "BLOCK")) {
            const auto* copy = copyNamed(name);
            originals = copy != nullptr ? &shapes_.of(copy->of) : dynamicBlock(name) ? &shapes_.of(name) : nullptr;
            object = 0;
        } else if (isRecord(record, "ENDBLK")) {
            originals = nullptr;
        } else if (isRecord(record, "DICTIONARY")) {
            out += withLink(record, {});
            if (const auto more = extended_.find(first(record, "5")); more != extended_.end()) {
                out += more->second;
            }
            return;
        }
        const auto* copy = isRecord(record, "INSERT") ? copyNamed(name) : nullptr;
        out += copy != nullptr ? insert(record, *copy) : withLink(record, {});
        if (originals != nullptr && !isRecord(record, "BLOCK") && !isPartOfAnother(record)) {
            if (object < originals->size()) { // the object it was made of
                out += group(1001, kObjectTag) + group(1070, "1") + group(1071, std::to_string(object)) + group(1005, (*originals)[object].handle);
            }
            ++object;
        }
    });
    out.insert(classesAt, classes());
    out.insert(seed, group(5, hex(handle_)));
    return out;
}

} // namespace

std::string withBlockLengths(const std::string& dxf, const model::Document& document, const std::vector<StretchedCopy>& copies) {
    if (std::ranges::all_of(document.blocks(), [](const auto& block) { return block->traits.lengths.empty(); })) {
        return dxf;
    }
    return LengthWriter{document, copies}.write(dxf);
}

} // namespace microcad::io::dxf
