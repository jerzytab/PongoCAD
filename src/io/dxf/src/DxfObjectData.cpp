#include "DxfObjectData.hpp"

#include "DxfObjects.hpp"
#include "WholeNumber.hpp"

#include <pongocad/io/dxf/IDxfWriter.hpp>

#include <algorithm>
#include <charconv>
#include <format>
#include <map>
#include <memory>
#include <optional>
#include <utility>

namespace pongocad::io::dxf {

namespace model = core::model;

namespace {

constexpr std::string_view kDictionary = "PONGOCAD_DATA_SETS";
constexpr std::string_view kMap = "PONGOCAD_COORDINATE_SYSTEM";
constexpr std::string_view kMapFiles = "PONGOCAD_MAPS";
/// The most that a text of extended data holds is 255 bytes.
constexpr std::size_t kPiece = 250;
/// An object may have 16 kB of extended data; the rest is for other applications.
constexpr std::size_t kMostBytes = 15000;

/// The value in pieces, none of which begins or ends in the middle of a letter.
std::string pieces(std::string_view text) {
    std::string out;
    while (!text.empty()) {
        auto end = std::min(text.size(), kPiece);
        while (end < text.size() && end > 1 && (static_cast<unsigned char>(text[end]) & 0xc0U) == 0x80U) {
            --end;
        }
        out += group(1000, text.substr(0, end));
        text.remove_prefix(end);
    }
    return out;
}

struct ExtendedData {
    std::string groups{};
    bool isWhole{true};
};

/// What does not fit is left out, whole values at a time.
ExtendedData extendedData(const model::ObjectData& data) {
    bool isWhole = true;
    auto out = group(1001, kDataApplication);
    for (const auto& [name, values] : data.sets) {
        auto set = group(1000, name) + group(1002, "{");
        for (const auto& [field, value] : values) {
            const auto one = group(1000, field) + group(1002, "{") + pieces(value) + group(1002, "}");
            if (out.size() + set.size() + one.size() < kMostBytes) {
                set += one;
            } else {
                isWhole = false;
            }
        }
        set += group(1002, "}");
        if (out.size() + set.size() < kMostBytes) {
            out += set;
        } else {
            isWhole = false;
        }
    }
    return {std::move(out), isWhole};
}

std::string recordOf(const model::DataSet& set, const std::string& handle, std::string_view owner) {
    auto out = group(0, "XRECORD") + group(5, handle) + group(330, owner) + group(100, "AcDbXrecord") + group(280, "1");
    out += group(1, set.name);
    for (const auto& field : set.fields) {
        out += group(2, field.name) + group(3, model::kDataKindNames[static_cast<std::size_t>(field.kind)]);
        for (const auto& option : field.options) {
            out += group(300, option);
        }
    }
    return out;
}

/// The groups of the XRECORD that the dictionary of the drawing has under this name; they point into `dxf`.
std::vector<Group> recordNamed(const std::string& dxf, std::string_view wanted) {
    if (!dxf.contains(wanted)) {
        return {};
    }
    std::uint64_t ours = 0;
    std::map<std::uint64_t, std::vector<Group>> records;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "XRECORD")) {
            records.emplace(handleIn(record), record);
        } else if (isRecord(record, "DICTIONARY")) {
            const auto name = std::ranges::find_if(record, [&](const Group& g) { return g.code == "3" && g.value == wanted; });
            if (name != record.end() && name + 1 != record.end()) {
                ours = handleOf((name + 1)->value);
            }
        }
    });
    const auto found = records.find(ours);
    return found != records.end() ? std::move(found->second) : std::vector<Group>{};
}

std::string groupsOf(const model::MapContents& map) {
    std::string out;
    for (const auto& layer : map.layers) {
        const int color = (layer.color.r << 16) | (layer.color.g << 8) | layer.color.b;
        out += group(1, layer.name) + group(2, layer.file) + group(3, layer.system) + group(4, layer.table) + group(420, std::to_string(color))
            + group(290, layer.visible ? "1" : "0");
        if (!layer.isFile()) {
            out += group(70, std::to_string(static_cast<int>(layer.source))) + group(6, layer.style) + group(71, std::to_string(layer.fade));
        }
    }
    if (const auto& area = map.area) {
        for (const double value : {area->min.x, area->min.y, area->max.x, area->max.y}) {
            out += group(40, std::format("{}", value));
        }
    }
    return out;
}

double numberOf(std::string_view text) {
    double out = 0.0;
    std::from_chars(text.data(), text.data() + text.size(), out);
    return out;
}

model::DataSet setOf(const std::vector<Group>& record) {
    model::DataSet set;
    for (const auto& g : record) {
        if (g.code == "1") {
            set.name = g.value;
        } else if (g.code == "2") {
            set.fields.push_back({std::string{g.value}, model::DataKind::Text, {}});
        } else if (g.code == "3" && !set.fields.empty()) {
            set.fields.back().kind = model::dataKindOf(g.value);
        } else if (g.code == "300" && !set.fields.empty()) {
            set.fields.back().options.emplace_back(g.value);
        }
    }
    return set;
}

} // namespace

std::size_t objectsWithTooMuchData(const model::Document& document) {
    const auto among = [](const std::vector<model::Entity>& entities) {
        return static_cast<std::size_t>(std::ranges::count_if(entities, [](const model::Entity& entity) { return entity.data && !extendedData(*entity.data).isWhole; }));
    };
    auto out = among(document.entities());
    for (const auto& block : document.blocks()) {
        out += among(block->entities);
    }
    return out;
}

model::ObjectDataPtr objectDataOf(const DRW_Entity& e) {
    model::ObjectData data;
    model::ObjectData::Values* set = nullptr;
    std::string field;
    std::string value;
    bool ours = false;
    int depth = 0;
    const auto open = [&](const std::string& name) {
        set = model::isValidDataName(name) ? &data.sets[name] : nullptr;
    };
    for (const auto& item : e.extData) {
        if (item->type() != DRW_Variant::STRING) {
            continue;
        }
        const auto& text = *item->content.s;
        if (item->code() == 1001) {
            ours = text == kDataApplication;
            depth = 0;
        } else if (ours && item->code() == 1002) {
            depth += text == "{" ? 1 : -1;
            if (depth == 1 && set != nullptr && !value.empty() && model::isValidDataName(field)) {
                set->insert_or_assign(field, value);
            }
            value.clear();
        } else if (ours && item->code() == 1000) {
            if (depth == 0) {
                open(text);
            } else if (depth == 1) {
                field = text;
            } else if (depth == 2) {
                value += text;
            }
        }
    }
    return data.sets.empty() ? nullptr : std::make_shared<const model::ObjectData>(std::move(data));
}

std::vector<model::DataSet> dataSetsIn(const std::string& dxf) {
    std::vector<model::DataSet> out;
    if (!dxf.contains(kDictionary)) {
        return out;
    }
    std::map<std::uint64_t, std::map<std::string, std::uint64_t, std::less<>>> dictionaries; // by handles
    std::map<std::uint64_t, model::DataSet> records;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "XRECORD")) {
            records.emplace(handleIn(record), setOf(record));
        } else if (isRecord(record, "DICTIONARY")) {
            auto& entries = dictionaries[handleIn(record)];
            std::string_view name;
            for (const auto& g : record) {
                if (g.code == "3") {
                    name = g.value;
                } else if ((g.code == "350" || g.code == "360") && !name.empty()) {
                    entries.emplace(std::exchange(name, {}), handleOf(g.value));
                }
            }
        }
    });
    for (const auto& [handle, entries] : dictionaries) {
        const auto ours = entries.find(kDictionary);
        const auto sets = ours != entries.end() ? dictionaries.find(ours->second) : dictionaries.end();
        if (sets == dictionaries.end()) {
            continue;
        }
        for (const auto& [name, its] : sets->second) {
            if (const auto record = records.find(its); record != records.end()) {
                out.push_back(record->second);
            }
        }
        break;
    }
    return out;
}

model::CoordinateSystem coordinateSystemIn(const std::string& dxf) {
    const auto record = recordNamed(dxf, kMap);
    return {std::string{first(record, "1")}, std::string{first(record, "2")}};
}

model::MapContents mapContentsIn(const std::string& dxf) {
    model::MapContents out;
    std::vector<double> corners;
    for (const auto& g : recordNamed(dxf, kMapFiles)) {
        if (g.code == "1") {
            out.layers.push_back({.name = std::string{g.value}});
        } else if (g.code == "40") {
            corners.push_back(numberOf(g.value));
        } else if (out.layers.empty()) {
            continue;
        }
        if (g.code == "2") {
            out.layers.back().file = g.value;
        } else if (g.code == "3") {
            out.layers.back().system = g.value;
        } else if (g.code == "4") {
            out.layers.back().table = g.value;
        } else if (g.code == "6") {
            out.layers.back().style = g.value;
        } else if (g.code == "70") {
            const int source = std::clamp(wholeOf<int>(numberOf(g.value)), 0, 4);
            out.layers.back().source = static_cast<model::MapLayer::Source>(source);
        } else if (g.code == "71") {
            out.layers.back().fade = std::clamp(wholeOf<int>(numberOf(g.value)), 0, static_cast<int>(model::MapLayer::kMostFade));
        } else if (g.code == "290") {
            out.layers.back().visible = g.value != "0";
        } else if (g.code == "420") {
            const auto color = static_cast<unsigned>(numberOf(g.value));
            const auto part = [&](unsigned shift) { return static_cast<std::uint8_t>((color >> shift) & 0xffU); };
            out.layers.back().color = {part(16), part(8), part(0)};
        }
    }
    std::erase_if(out.layers, [](const model::MapLayer& layer) { return layer.file.empty(); });
    if (corners.size() == 4) {
        const core::geometry::BoundingBox area{{corners[0], corners[1]}, {corners[2], corners[3]}};
        if (area.isValid()) {
            out.area = area;
        }
    }
    return out;
}

std::string objectDataMark(std::size_t index) {
    return group(999, std::format("{}D{}", kMark, index));
}

std::string withObjectData(std::string dxf, const model::Document& document, const std::vector<model::ObjectDataPtr>& data) {
    const auto& sets = document.dataSets();
    const auto& system = document.coordinateSystem();
    const auto& maps = document.mapContents();
    if (sets.empty() && !system.isSet() && maps.empty() && std::ranges::none_of(data, [](const auto& its) { return its != nullptr; })) {
        return dxf;
    }
    std::string out;
    out.reserve(dxf.size() + dxf.size() / 16);
    std::uint64_t next = 0;
    std::size_t seedAt = 0;
    std::string objects;
    std::string_view section;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        const bool begins = isRecord(record, "SECTION");
        if (begins) {
            section = first(record, "2");
        } else if (isRecord(record, "ENDSEC") && section == "OBJECTS") {
            out += objects;
        }
        bool seed = false;
        std::optional<std::size_t> own;
        for (const auto& g : record) {
            if (seed && g.code == "5") {
                next = handleOf(g.value);
                seedAt = out.size(); // written at the end
            } else if (const auto index = g.code == "999" ? markedIndex(g.value, 'D') : std::nullopt) {
                own = index;
            } else {
                out += g.source;
            }
            seed = g.code == "9" && g.value == "$HANDSEED";
        }
        if (own && *own < data.size() && data[*own]) {
            out += extendedData(*data[*own]).groups;
        }
        // The first dictionary is the one that all others hang on.
        if (section != "OBJECTS" || !objects.empty() || !isRecord(record, "DICTIONARY")) {
            return;
        }
        std::string map;
        if (system.isSet()) {
            const auto handle = hex(next++);
            out += group(3, kMap) + group(350, handle);
            map = group(0, "XRECORD") + group(5, handle) + group(330, hex(handleIn(record))) + group(100, "AcDbXrecord") + group(280, "1")
                + group(1, system.code) + group(2, system.name);
        }
        if (!maps.empty()) {
            const auto handle = hex(next++);
            out += group(3, kMapFiles) + group(350, handle);
            map += group(0, "XRECORD") + group(5, handle) + group(330, hex(handleIn(record))) + group(100, "AcDbXrecord") + group(280, "1")
                + groupsOf(maps);
        }
        if (!sets.empty()) {
            const auto ours = hex(next++);
            out += group(3, kDictionary) + group(350, ours);
            objects = dictionary(ours, hex(handleIn(record)), false);
            std::string records;
            for (std::size_t i = 0; i < sets.size(); ++i) {
                const auto handle = hex(next++);
                objects += group(3, std::format("SET{:04}", i + 1)) + group(350, handle); // other programs may sort them
                records += recordOf(sets[i], handle, ours);
            }
            objects += records;
        }
        objects += map;
    });
    out.insert(seedAt, group(5, hex(next)));
    return out;
}

} // namespace pongocad::io::dxf
