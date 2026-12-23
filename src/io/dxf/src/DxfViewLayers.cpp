#include "DxfViewLayers.hpp"

#include "DxfRecords.hpp"

#include <microcad/io/dxf/AciColors.hpp>

#include <algorithm>
#include <cstdlib>
#include <format>
#include <functional>
#include <span>
#include <utility>

namespace microcad::io::dxf {

namespace {

namespace model = core::model;

constexpr std::string_view kRecords = "ADSK_XREC_LAYER_";
constexpr std::uint64_t kHandles = 4; // the dictionary and a record for each of the three settings
constexpr std::uint32_t kTrueColor = 0xC2;
constexpr std::uint32_t kIndexColor = 0xC3;

std::uint64_t handleOf(std::string_view text) {
    std::uint64_t value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value, 16);
    return value;
}

std::string hex(std::uint64_t handle) {
    return std::format("{:X}", handle);
}

std::int64_t number(std::string_view text) {
    return std::strtoll(std::string{text}.c_str(), nullptr, 10);
}

} // namespace

std::vector<RawLayerLook> layerLooksIn(const std::string& dxf) {
    std::vector<RawLayerLook> out;
    if (!dxf.contains(kRecords)) {
        return out;
    }
    std::unordered_map<std::uint64_t, std::uint64_t> layerOf; // by extension dictionaries, then by records
    std::vector<std::pair<std::uint64_t, std::vector<RawLayerLook>>> records;
    std::vector<std::pair<std::uint64_t, std::uint64_t>> entries; // dictionary, record
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "LAYER")) {
            const auto begin = std::ranges::find_if(record, [](const Group& g) { return g.code == "102" && g.value == "{ACAD_XDICTIONARY"; });
            if (begin != record.end() && begin + 1 != record.end()) {
                layerOf[handleOf((begin + 1)->value)] = handleIn(record);
            }
        } else if (isRecord(record, "DICTIONARY")) {
            bool wanted = false;
            for (const auto& g : record) {
                if (g.code == "3") {
                    wanted = g.value.starts_with(kRecords);
                } else if (wanted && (g.code == "350" || g.code == "360")) {
                    entries.emplace_back(handleIn(record), handleOf(g.value));
                }
            }
        } else if (isRecord(record, "XRECORD")) {
            std::vector<RawLayerLook> looks;
            for (const auto& g : record) {
                if (g.code == "335") {
                    looks.push_back({.viewport = handleOf(g.value)});
                } else if (looks.empty()) {
                    continue;
                } else if (g.code == "420") {
                    looks.back().color = static_cast<std::uint32_t>(number(g.value));
                } else if (g.code == "343") {
                    looks.back().linetype = handleOf(g.value);
                } else if (g.code == "91") {
                    looks.back().lineweight = static_cast<int>(number(g.value));
                }
            }
            if (!looks.empty()) {
                records.emplace_back(handleIn(record), std::move(looks));
            }
        }
    });
    std::unordered_map<std::uint64_t, std::uint64_t> layerOfRecord;
    for (const auto& [dictionary, record] : entries) {
        if (const auto layer = layerOf.find(dictionary); layer != layerOf.end()) {
            layerOfRecord[record] = layer->second;
        }
    }
    for (auto& [handle, looks] : records) {
        if (const auto layer = layerOfRecord.find(handle); layer != layerOfRecord.end()) {
            for (auto& look : looks) {
                look.layer = layer->second;
                out.push_back(look);
            }
        }
    }
    return out;
}

LayerLookWriter::LayerLookWriter(
    const std::string& dxf, const model::Document& document, std::vector<std::vector<model::LayerLook>> views
)
    : document_{document}, views_{std::move(views)}, viewports_(views_.size()) {
    if (std::ranges::all_of(views_, [](const auto& looks) { return looks.empty(); })) {
        return;
    }
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (!isRecord(record, "LAYER")) {
            return;
        }
        const auto* layer = document_.findLayerByName(first(record, "2"));
        if (layer != nullptr && std::ranges::any_of(views_, [&](const auto& looks) { return model::findLook(looks, layer->id) != nullptr; })) {
            layers_.push_back({layer->id, std::string{first(record, "5")}});
        }
    });
}

std::uint64_t LayerLookWriter::handleCount() const noexcept {
    return kHandles * layers_.size();
}

std::string LayerLookWriter::layerLink(std::string_view layerHandle) const {
    const auto it = std::ranges::find(layers_, layerHandle, &Layer::handle);
    if (it == layers_.end()) {
        return {};
    }
    const auto dictionary = first_ + kHandles * static_cast<std::uint64_t>(it - layers_.begin());
    return group(102, "{ACAD_XDICTIONARY") + group(360, hex(dictionary)) + group(102, "}");
}

void LayerLookWriter::addViewport(std::size_t index, std::string_view handle) {
    if (index < viewports_.size()) {
        viewports_[index] = handle;
    }
}

std::string LayerLookWriter::objects(const HandleOf& linetype) const {
    struct Setting {
        std::string_view name;
        /// The group with the value; empty when it is as in the layer.
        std::function<std::string(const model::LayerLook&)> group;
    };
    const std::array settings{
        Setting{"COLOR", [](const model::LayerLook& look) {
            if (!look.color) {
                return std::string{};
            }
            const auto& c = *look.color;
            const auto raw = isAciColor(c)
                ? kIndexColor << 24U | static_cast<std::uint32_t>(nearestAci(c))
                : kTrueColor << 24U | std::uint32_t{c.r} << 16U | std::uint32_t{c.g} << 8U | std::uint32_t{c.b};
            return group(420, std::to_string(static_cast<std::int32_t>(raw)));
        }},
        Setting{"LINETYPE", [&](const model::LayerLook& look) {
            const auto* line = look.linetype ? document_.findLinetype(*look.linetype) : nullptr;
            const auto handle = line != nullptr ? linetype(line->name) : std::string_view{};
            return handle.empty() ? std::string{} : group(343, handle);
        }},
        Setting{"LINEWT", [](const model::LayerLook& look) {
            return look.lineweight ? group(91, std::to_string(look.lineweight->hundredths)) : std::string{};
        }},
    };
    std::string out;
    for (std::size_t i = 0; i < layers_.size(); ++i) {
        const auto dictionary = first_ + kHandles * i;
        std::string entries;
        std::string records;
        for (std::size_t j = 0; j < settings.size(); ++j) {
            const auto& setting = settings[j];
            std::string content;
            for (std::size_t view = 0; view < views_.size(); ++view) {
                const auto* look = model::findLook(views_[view], layers_[i].id);
                const auto value = look != nullptr ? setting.group(*look) : std::string{};
                if (!value.empty() && !viewports_[view].empty()) {
                    content += group(102, std::format("{{ADSK_LYR_{}_OVERRIDE", setting.name)) + group(335, viewports_[view]) + value + group(102, "}");
                }
            }
            if (content.empty()) {
                continue;
            }
            const auto handle = hex(dictionary + 1 + j);
            entries += group(3, std::format("{}{}_OVR", kRecords, setting.name)) + group(360, handle);
            records += group(0, "XRECORD") + group(5, handle) + group(330, hex(dictionary)) + group(100, "AcDbXrecord") + group(280, "1") + content;
        }
        out += group(0, "DICTIONARY") + group(5, hex(dictionary)) + group(330, layers_[i].handle) + group(100, "AcDbDictionary");
        out += group(280, "1") + group(281, "1") + entries + records;
    }
    return out;
}

} // namespace microcad::io::dxf
