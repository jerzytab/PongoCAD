#include "DxfAnnotations.hpp"

#include "DxfRecords.hpp"

#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <map>
#include <utility>

namespace microcad::io::dxf {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

constexpr std::string_view kApplication = "AcadAnnotative";
constexpr std::string_view kManager = "AcDbContextDataManager";
constexpr std::string_view kScales = "ACDB_ANNOTATIONSCALES";
constexpr std::string_view kContextEnd = "OBJECTCONTEXTDATA_CLASS";
constexpr std::string_view kViewScale = "ASDK_XREC_ANNOTATION_SCALE_INFO";
constexpr std::string_view kDictionaryLink = "{ACAD_XDICTIONARY";

using dxf::group;

std::uint64_t handleOf(std::string_view text) {
    std::uint64_t value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value, 16);
    return value;
}

std::string hex(std::uint64_t handle) {
    return std::format("{:X}", handle);
}

double number(std::string_view text) {
    return std::strtod(std::string{text}.c_str(), nullptr);
}

std::string group(int code, double value) {
    return std::format("{:3}\n{}\n", code, value);
}

std::string point(int code, const geo::Vec2& p) {
    return group(code, p.x) + group(code + 10, p.y) + group(code + 20, 0.0);
}

/// The extension dictionary of a record; 0 when it has none.
std::uint64_t dictionaryOf(const std::vector<Group>& record) {
    const auto begin = std::ranges::find_if(record, [](const Group& g) { return g.code == "102" && g.value == kDictionaryLink; });
    return begin != record.end() && begin + 1 != record.end() ? handleOf((begin + 1)->value) : 0;
}

/// Whether the record says it is annotative.
bool saysAnnotative(const std::vector<Group>& record) {
    bool ours = false;
    int last = 0;
    for (const auto& g : record) {
        if (g.code == "1001") {
            ours = g.value == kApplication;
        } else if (ours && g.code == "1070") {
            last = std::atoi(std::string{g.value}.c_str()); // the second of the two
        }
    }
    return last == 1;
}

} // namespace

RawAnnotations annotationsIn(const std::string& dxf) {
    RawAnnotations out;
    if (!dxf.contains(kApplication) && !dxf.contains(kScales) && !dxf.contains("CANNOSCALE")) {
        return out;
    }
    struct Context {
        std::uint64_t owner;
        std::uint64_t scale;
        bool shown;
    };
    struct Scale {
        double value;
        std::string name;
    };
    std::unordered_map<std::uint64_t, std::uint64_t> objectOf;     // by extension dictionaries
    std::unordered_map<std::uint64_t, std::uint64_t> dictionaryIn; // the owner of a manager or a list of scales
    std::unordered_map<std::uint64_t, Scale> scales;
    std::unordered_map<std::uint64_t, std::string> variables;
    std::vector<Context> contexts;
    std::uint64_t current = 0;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "STYLE") || isRecord(record, "DIMSTYLE") || isRecord(record, "BLOCK_RECORD")) {
            if (saysAnnotative(record)) {
                auto& names = isRecord(record, "STYLE") ? out.textStyles : isRecord(record, "DIMSTYLE") ? out.dimensionStyles : out.blocks;
                names.emplace(trimmed(first(record, "2")));
            }
        } else if (isRecord(record, "DICTIONARY")) {
            std::string_view name;
            for (const auto& g : record) {
                if (g.code == "3") {
                    name = g.value;
                } else if (g.code == "350" || g.code == "360") {
                    if (name == kManager || name == kScales) {
                        dictionaryIn[handleOf(g.value)] = handleIn(record);
                    } else if (name == "CANNOSCALE") {
                        current = handleOf(g.value);
                    }
                    name = {};
                }
            }
        } else if (isRecord(record, "DICTIONARYVAR")) {
            variables[handleIn(record)] = std::string{trimmed(first(record, "1"))};
        } else if (isRecord(record, "SCALE")) {
            const double paper = number(first(record, "140"));
            const double units = number(first(record, "141"));
            if (paper > 0.0 && units > 0.0) {
                scales[handleIn(record)] = {paper / units, std::string{trimmed(first(record, "300"))}};
            }
        } else if (record.front().value.ends_with(kContextEnd)) {
            contexts.push_back({handleOf(first(record, "330")), handleOf(first(record, "340")), first(record, "290") == "1"});
        } else if (const auto dictionary = dictionaryOf(record); dictionary != 0) {
            objectOf[dictionary] = handleIn(record);
        }
    });
    for (const auto& context : contexts) {
        const auto manager = dictionaryIn.find(context.owner);
        const auto dictionary = manager != dictionaryIn.end() ? dictionaryIn.find(manager->second) : dictionaryIn.end();
        const auto object = dictionary != dictionaryIn.end() ? objectOf.find(dictionary->second) : objectOf.end();
        const auto scale = scales.find(context.scale);
        if (object == objectOf.end() || scale == scales.end()) {
            continue;
        }
        auto& annotation = out.objects[object->second];
        if (context.shown || !annotation.isOn()) {
            annotation.shown = scale->second.value;
        }
        annotation.add(scale->second.value);
    }
    if (const auto name = variables.find(current); name != variables.end()) {
        const auto known = std::ranges::find_if(scales, [&](const auto& s) { return s.second.name == name->second; });
        out.current = known != scales.end() ? std::optional{known->second.value} : model::parseScale(name->second);
    }
    return out;
}

std::string annotationMark(std::size_t index) {
    return group(999, std::format("{}A{}", kMark, index));
}

namespace {

class Writer {
public:
    Writer(const model::Document& document, const std::vector<WrittenAnnotation>& written) : document_{document}, written_{written} {
        // AutoCAD hides ordinary inserts of an annotative block, so such a block is written as an ordinary one.
        const auto look = [&](const std::vector<model::Entity>& entities) {
            for (const auto& entity : entities) {
                if (const auto* insert = std::get_if<model::Insert>(&entity.geometry); insert != nullptr && !insert->annotation.isOn()) {
                    plainInserts_.insert(insert->blockName());
                }
            }
        };
        look(document.entities());
        for (const auto& block : document.blocks()) {
            look(block->entities);
        }
    }

    std::string write(const std::string& dxf);

private:
    std::string next() { return hex(handle_++); }

    /// The handle of a scale, which is added when it is a new one.
    std::string scale(double value) {
        const auto known = std::ranges::find_if(scales_, [&](const auto& s) { return geo::isSameScale(s.first, value); });
        return known != scales_.end() ? known->second : scales_.emplace_back(value, next()).second;
    }

    static std::string xdata() {
        return group(1001, kApplication) + group(1000, "AnnotativeData") + group(1002, "{") + group(1070, "1") + group(1070, "1")
            + group(1002, "}");
    }

    static std::string link(const std::string& dictionary) {
        return group(102, kDictionaryLink) + group(360, dictionary) + group(102, "}");
    }

    static std::string dictionary(const std::string& handle, std::string_view owner, bool ofObject) {
        return group(0, "DICTIONARY") + group(5, handle) + group(330, owner) + group(100, "AcDbDictionary")
            + (ofObject ? group(280, "1") : std::string{}) + group(281, "1");
    }

    /// The name of the class and its groups after the scale.
    std::pair<std::string, std::string> context(const std::vector<Group>& record, const WrittenAnnotation& annotation, std::size_t i) const;
    std::string object(const std::vector<Group>& record, const WrittenAnnotation& annotation);
    std::string view(const std::vector<Group>& record);
    [[nodiscard]] std::string classes() const;
    std::string scaleObjects();

    /// Copies the record with `link` after its handle.
    static std::string linked(const std::vector<Group>& record, const std::string& link) {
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

    const model::Document& document_;
    const std::vector<WrittenAnnotation>& written_;
    std::set<std::string, std::less<>> plainInserts_; ///< blocks with ordinary inserts
    std::uint64_t handle_{0};
    std::vector<std::pair<double, std::string>> scales_;
    std::map<std::string, std::size_t> classes_; ///< of context data, how many of each
    std::map<std::string, std::string, std::less<>> extended_; ///< entries for dictionaries that are there already
    std::string objects_;
    std::string scaleList_;
    std::string variables_;
};

std::pair<std::string, std::string> Writer::context(const std::vector<Group>& record, const WrittenAnnotation& annotation, std::size_t i) const {
    const auto& shape = annotation.shapes[i];
    const auto raw = [&](std::string_view code) { return number(first(record, code)); };
    const auto rawPoint = [&](std::string_view x, std::string_view y) { return geo::Vec2{raw(x), raw(y)}; };
    if (const auto* insert = std::get_if<model::Insert>(&shape)) {
        return {"BLKREF", group(50, raw("50")) + point(10, insert->position) + group(41, insert->scaleX) + group(42, insert->scaleY)
                              + group(43, 1.0)};
    }
    if (const auto* text = std::get_if<geo::Text>(&shape); text != nullptr && isRecord(record, "MTEXT")) {
        const auto corners = text->corners();
        return {"MTEXT", group(70, first(record, "71")) + point(10, geo::Vec2::fromPolar(1.0, text->rotation)) + point(11, text->position)
                             + group(40, text->columnWidth) + group(41, 0.0) + group(42, corners[0].distanceTo(corners[1]))
                             + group(43, corners[1].distanceTo(corners[2])) + group(71, "0")};
    }
    if (const auto* text = std::get_if<geo::Text>(&shape)) {
        const bool attribute = isRecord(record, "ATTRIB") || isRecord(record, "ATTDEF");
        const auto aligned = [&](std::string_view code) { return !first(record, code).empty() && first(record, code) != "0"; };
        const bool bySecond = aligned("72") || aligned(attribute ? "74" : "73");
        // The first point is where the letters begin, so its distance grows with them.
        const auto second = rawPoint("11", "21");
        const auto begin = bySecond && raw("40") > 0.0 ? text->position + (rawPoint("10", "20") - second) * (text->height / raw("40"))
                                                       : text->position;
        const auto end = bySecond ? text->position : geo::Vec2{};
        const auto across = first(record, "72");
        auto groups = group(70, across.empty() ? "0" : across) + group(50, text->rotation.degrees()) + group(10, begin.x)
            + group(20, begin.y) + group(11, end.x) + group(21, end.y);
        return attribute ? std::pair{std::string{"MTEXTATTRIBUTE"}, groups + group(290, "0")} : std::pair{std::string{"TEXT"}, groups};
    }
    if (const auto* leader = std::get_if<geo::Leader>(&shape)) {
        auto points = leader->points;
        if (const auto end = leader->landingEnd(); !geo::areClose(points.back(), end)) {
            points.push_back(end);
        }
        auto out = group(70, std::to_string(points.size()));
        for (const auto& p : points) {
            out += point(10, p);
        }
        return {"LEADER", out + point(11, geo::Vec2::fromPolar(1.0, leader->parts().text.rotation)) + group(290, "0") + point(12, {})
                              + point(13, {})};
    }
    const auto& dimension = std::get<geo::Dimension>(shape);
    const auto text = dimension.parts().text.position;
    const bool moved = dimension.textShift || dimension.kind == geo::DimensionKind::Radius || dimension.kind == geo::DimensionKind::Diameter;
    auto out = group(100, "AcDbDimensionObjectContextData") + group(2, i < annotation.pictures.size() ? std::string_view{annotation.pictures[i]} : first(record, "2")) + group(293, "0") + group(10, text.x)
        + group(20, text.y) + group(294, moved ? "0" : "1") + group(140, 0.0) + group(298, "0") + group(291, "0") + group(70, "0")
        + group(292, "0") + group(71, "0") + group(280, "0") + group(295, "0") + group(296, "0") + group(297, "0");
    const auto line = rawPoint("10", "20");
    switch (dimension.kind) {
        case geo::DimensionKind::Radius:
            return {"RADIM", out + group(100, "AcDbRadialDimensionObjectContextData") + point(11, rawPoint("15", "25"))};
        case geo::DimensionKind::Diameter:
            return {"DMDIM", out + group(100, "AcDbDiametricDimensionObjectContextData") + point(11, rawPoint("15", "25")) + point(12, line)};
        case geo::DimensionKind::Angular:
            return {"ANGDIM", out + group(100, "AcDbAngularDimensionObjectContextData") + point(11, line)};
        case geo::DimensionKind::Linear:
        case geo::DimensionKind::Aligned:
            break;
    }
    return {"ALDIM", out + group(100, "AcDbAlignedDimensionObjectContextData") + point(11, line)};
}

/// The entity itself; what goes with it waits in objects_.
std::string Writer::object(const std::vector<Group>& record, const WrittenAnnotation& annotation) {
    const auto handle = first(record, "5");
    const auto manager = next();
    const auto list = next();
    const auto entry = group(3, kManager) + group(360, manager);
    std::string own;
    std::string dictionaryHandle;
    if (const auto known = dictionaryOf(record); known != 0) {
        dictionaryHandle = hex(known);
        extended_[dictionaryHandle] += entry;
    } else {
        dictionaryHandle = next();
        own = link(dictionaryHandle);
        objects_ += dictionary(dictionaryHandle, handle, true) + entry;
    }
    objects_ += dictionary(manager, dictionaryHandle, false) + group(3, kScales) + group(350, list);
    auto names = dictionary(list, manager, false);
    std::string data;
    for (std::size_t i = 0; i < annotation.shapes.size(); ++i) {
        const double value = annotation.annotation.scales[i];
        const auto [kind, groups] = context(record, annotation, i);
        const auto name = std::format("ACDB_{}{}", kind, kContextEnd);
        const auto id = next();
        ++classes_[kind];
        names += group(3, std::format("*A{}", i + 1)) + group(350, id);
        data += group(0, name) + group(5, id) + group(330, list) + group(100, "AcDbObjectContextData") + group(70, "4");
        data += group(290, geo::isSameScale(value, annotation.annotation.shown) ? "1" : "0") + group(100, "AcDbAnnotScaleObjectContextData");
        data += group(340, scale(value)) + groups;
    }
    objects_ += names + data;

    const bool dimension = isRecord(record, "DIMENSION") || isRecord(record, "LEADER");
    const bool styled = std::ranges::all_of(annotation.shapes, model::hasAnnotativeStyle);
    auto out = linked(record, own);
    if (dimension && !styled) {
        // Its style has an overall scale, which 0 here takes away.
        const auto fitted = group(1070, "40") + group(1040, 0.0);
        const std::string_view start = "1000\nDSTYLE\n1002\n{\n";
        if (const auto at = out.find(start); at != std::string::npos) {
            out.insert(at + start.size(), fitted);
        } else {
            out += group(1001, "ACAD") + group(1000, "DSTYLE") + group(1002, "{") + fitted + group(1002, "}");
        }
    }
    return isRecord(record, "INSERT") || isRecord(record, "ATTRIB") ? out : out + xdata();
}

std::string Writer::view(const std::vector<Group>& record) {
    const double model = number(first(record, "45"));
    if (model <= 0.0 || dictionaryOf(record) != 0) {
        return linked(record, {});
    }
    const bool sheet = first(record, "69") == "1";
    const auto own = next();
    const auto data = next();
    objects_ += dictionary(own, first(record, "5"), true) + group(3, kViewScale) + group(360, data);
    objects_ += group(0, "XRECORD") + group(5, data) + group(330, own) + group(100, "AcDbXrecord") + group(280, "1") + group(90, "1")
        + group(340, scale(sheet ? 1.0 : number(first(record, "41")) / model));
    return linked(record, link(own));
}

std::string Writer::classes() const {
    static const std::map<std::string_view, std::string_view> kNames{
        {"TEXT", "Text"}, {"MTEXT", "MText"}, {"MTEXTATTRIBUTE", "MTextAttribute"}, {"BLKREF", "BlkRef"}, {"LEADER", "Leader"},
        {"ALDIM", "AlignedDimension"}, {"ANGDIM", "AngularDimension"}, {"RADIM", "RadialDimension"}, {"DMDIM", "DiametricDimension"},
    };
    const auto one = [](std::string_view name, const std::string& type, std::size_t count) {
        return group(0, "CLASS") + group(1, name) + group(2, type) + group(3, "ObjectDBX Classes") + group(90, "1153")
            + group(91, std::to_string(count)) + group(280, "0") + group(281, "0");
    };
    auto out = one("SCALE", "AcDbScale", scales_.size()) + one("DICTIONARYVAR", "AcDbDictionaryVar", 1);
    for (const auto& [kind, count] : classes_) {
        out += one(std::format("ACDB_{}{}", kind, kContextEnd), std::format("AcDb{}ObjectContextData", kNames.at(kind)), count);
    }
    return out;
}

std::string Writer::scaleObjects() {
    std::vector<std::string> names;
    std::string list = dictionary(scaleList_, "C", false);
    std::string out;
    for (std::size_t i = 0; i < scales_.size(); ++i) {
        const auto& [value, handle] = scales_[i];
        const auto rounded = [](double v) { return geo::isSameScale(v, std::round(v)) ? std::round(v) : v; };
        auto name = model::scaleText(value);
        std::ranges::replace(name, ',', '.');
        if (std::ranges::contains(names, name)) {
            name += std::format(" ({})", handle);
        }
        names.push_back(name);
        list += group(3, std::format("{}{}", static_cast<char>('A' + i / 10 % 26), i % 10)) + group(350, handle);
        out += group(0, "SCALE") + group(5, handle) + group(330, scaleList_) + group(100, "AcDbScale") + group(70, "0") + group(300, name)
            + group(140, value >= 1.0 ? rounded(value) : 1.0) + group(141, value >= 1.0 ? 1.0 : rounded(1.0 / value))
            + group(290, geo::isSameScale(value, 1.0) ? "1" : "0");
        if (geo::isSameScale(value, document_.annotation().scale)) {
            const auto variable = next();
            out += dictionary(variables_, "C", false) + group(3, "CANNOSCALE") + group(350, variable);
            out += group(0, "DICTIONARYVAR") + group(5, variable) + group(330, variables_) + group(100, "DictionaryVariables")
                + group(280, "0") + group(1, name);
        }
    }
    return list + out;
}

std::string Writer::write(const std::string& dxf) {
    std::string out;
    out.reserve(dxf.size() + dxf.size() / 4);
    std::size_t seed = 0; // where the next free handle and the classes go
    std::size_t classesAt = 0;
    std::string_view section;
    std::string_view table;
    std::string_view tableHandle;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        const auto name = first(record, "2");
        std::string copy;
        if (isRecord(record, "SECTION")) {
            section = first(record, "2");
            bool seedNext = false;
            for (const auto& g : record) {
                if (seedNext && g.code == "5") {
                    handle_ = handleOf(g.value);
                    seed = out.size() + copy.size();
                    seedNext = false;
                    continue; // written at the end
                }
                seedNext = g.code == "9" && g.value == "$HANDSEED";
                copy += g.source;
            }
            if (seed != 0 && scales_.empty()) {
                scaleList_ = next();
                variables_ = next();
                for (const double standard : model::standardScales()) {
                    scale(standard);
                }
                scale(document_.annotation().scale);
            }
        } else if (isRecord(record, "ENDSEC") && section == "CLASSES") {
            classesAt = out.size();
        } else if (isRecord(record, "ENDSEC") && section == "OBJECTS") {
            copy = scaleObjects() + objects_;
        } else if (isRecord(record, "TABLE")) {
            table = first(record, "2");
            tableHandle = first(record, "5");
        } else if (isRecord(record, "ENDTAB") && table == "APPID") {
            copy = group(0, "APPID") + group(5, next()) + group(330, tableHandle) + group(100, "AcDbSymbolTableRecord")
                + group(100, "AcDbRegAppTableRecord") + group(2, kApplication) + group(70, "0");
        }
        if (isRecord(record, "SECTION")) {
            out += copy;
            return;
        }
        out += copy;
        if (isRecord(record, "VIEWPORT")) {
            out += view(record);
            return;
        }
        if (isRecord(record, "DICTIONARY")) {
            const auto handle = first(record, "5");
            const auto more = extended_.find(handle);
            out += linked(record, {});
            if (handle == "C") {
                out += group(3, "ACAD_SCALELIST") + group(350, scaleList_) + group(3, "AcDbVariableDictionary") + group(350, variables_);
            } else if (more != extended_.end()) {
                out += more->second;
            }
            return;
        }
        const auto marked = std::ranges::find_if(record, [](const Group& g) { return g.code == "999" && markedIndex(g.value, 'A'); });
        if (marked != record.end()) {
            const auto index = *markedIndex(marked->value, 'A');
            auto rest = record;
            rest.erase(rest.begin() + (marked - record.begin()));
            out += index < written_.size() ? object(rest, written_[index]) : linked(rest, {});
            return;
        }
        const auto* textStyle = isRecord(record, "STYLE") ? document_.findTextStyle(name) : nullptr;
        const auto* dimensionStyle = isRecord(record, "DIMSTYLE") ? document_.findDimensionStyle(name) : nullptr;
        const auto block = isRecord(record, "BLOCK_RECORD") ? document_.findBlock(name) : nullptr;
        for (const auto& g : record) {
            // 0: fitted to every scale.
            out += dimensionStyle != nullptr && dimensionStyle->annotative && g.code == "40" ? group(40, 0.0) : std::string{g.source};
        }
        if ((textStyle != nullptr && textStyle->annotative) || (dimensionStyle != nullptr && dimensionStyle->annotative)
            || (block && block->traits.annotative && !plainInserts_.contains(block->name))) {
            out += xdata();
        }
    });
    out.insert(classesAt, classes());
    out.insert(seed, group(5, hex(handle_)));
    return out;
}

} // namespace

std::string withAnnotations(const std::string& dxf, const model::Document& document, const std::vector<WrittenAnnotation>& written) {
    const auto annotative = [](const auto& style) { return style.annotative; };
    if (written.empty() && document.annotation() == model::AnnotationSettings{} && !std::ranges::any_of(document.textStyles().styles, annotative)
        && !std::ranges::any_of(document.dimensionStyles().styles, annotative)
        && !std::ranges::any_of(document.blocks(), [](const auto& b) { return b->traits.annotative; })) {
        return dxf;
    }
    return Writer{document, written}.write(dxf);
}

} // namespace microcad::io::dxf
