#include "DxfLayerStates.hpp"

#include "DxfRecords.hpp"

#include <microcad/io/dxf/AciColors.hpp>
#include <microcad/io/dxf/DxfText.hpp>

#include <cstdlib>
#include <format>
#include <map>
#include <span>
#include <utility>

namespace microcad::io::dxf {

namespace {

constexpr std::string_view kDictionary = "ACAD_LAYERSTATES";
// Bits of group 90.
constexpr int kOff = 1;
constexpr int kFrozen = 2;
constexpr int kLocked = 4;
constexpr int kPlotted = 8;

std::uint64_t handle(std::string_view text) {
    std::uint64_t value = 0;
    std::from_chars(text.data(), text.data() + text.size(), value, 16);
    return value;
}

int number(std::string_view text) {
    return static_cast<int>(std::strtoll(std::string{text}.c_str(), nullptr, 10));
}

RawLayerState parsed(std::string name, std::span<const Group> groups) {
    RawLayerState state;
    state.name = std::move(name);
    bool inside = false;
    for (const auto& g : groups) {
        if (g.code == "100") {
            inside = g.value == "AcDbXrecord";
        } else if (!inside) {
            continue; // reactors
        } else if (g.code == "301") {
            state.description = plainFromText(g.value);
        } else if (g.code == "302") {
            state.active = plainFromText(g.value);
        } else if (g.code == "330") {
            state.layers.push_back({.layer = handle(g.value)});
        } else if (!state.layers.empty()) {
            auto& layer = state.layers.back();
            if (g.code == "90") {
                layer.flags = number(g.value);
            } else if (g.code == "62") {
                layer.aci = std::abs(number(g.value));
            } else if (g.code == "92") {
                layer.trueColor = number(g.value) & 0xFFFFFF;
            } else if (g.code == "370") {
                layer.lineweight = number(g.value);
            } else if (g.code == "331") {
                layer.linetype = handle(g.value);
            }
        }
    }
    return state;
}

} // namespace

std::vector<RawLayerState> layerStatesIn(const std::string& dxf) {
    std::vector<RawLayerState> states;
    if (!dxf.contains(kDictionary)) {
        return states;
    }
    using Entries = std::vector<std::pair<std::string, std::uint64_t>>;
    std::map<std::uint64_t, Entries> dictionaries;
    std::uint64_t wanted = 0;
    std::map<std::uint64_t, std::vector<Group>> records;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "XRECORD")) {
            records.emplace(handle(first(record, "5")), record);
        } else if (isRecord(record, "DICTIONARY")) {
            auto& entries = dictionaries[handle(first(record, "5"))];
            std::optional<std::string_view> key;
            for (const auto& g : record) {
                if (g.code == "3") {
                    key = g.value;
                } else if (key && (g.code == "350" || g.code == "360")) {
                    entries.emplace_back(plainFromText(*key), handle(g.value));
                    if (*key == kDictionary) {
                        wanted = entries.back().second;
                    }
                    key.reset();
                }
            }
        }
    });
    for (auto& [name, id] : dictionaries[wanted]) {
        if (const auto record = records.find(id); record != records.end() && !name.empty()) {
            states.push_back(parsed(std::move(name), record->second));
        }
    }
    return states;
}

std::uint64_t layerStateHandles(const core::model::Document& document) noexcept {
    return document.layerStates().empty() ? 0 : document.layerStates().size() + 2;
}

std::string layerStateObjects(
    const core::model::Document& document, std::uint64_t first, std::string_view owner, const HandleOf& layer,
    const HandleOf& linetype
) {
    const auto& states = document.layerStates();
    if (states.empty()) {
        return {};
    }
    const auto hex = [](std::uint64_t value) { return std::format("{:X}", value); };
    const auto dictionary = [&](std::uint64_t self, std::string_view parent) {
        return group(0, "DICTIONARY") + group(5, hex(self)) + group(330, parent) + group(100, "AcDbDictionary") + group(281, "1");
    };
    std::string out = dictionary(first, owner) + group(3, kDictionary) + group(360, hex(first + 1));
    out += dictionary(first + 1, hex(first));
    for (std::size_t i = 0; i < states.size(); ++i) {
        out += group(3, textFromPlain(states[i].name)) + group(350, hex(first + 2 + i));
    }
    for (std::size_t i = 0; i < states.size(); ++i) {
        const auto& state = states[i];
        const auto* active = document.findLayer(state.active);
        out += group(0, "XRECORD") + group(5, hex(first + 2 + i)) + group(330, hex(first + 1)) + group(100, "AcDbXrecord");
        // 91: every setting comes back.
        out += group(280, "1") + group(91, "2047") + group(301, textFromPlain(state.description)) + group(290, "0");
        out += group(302, active != nullptr ? active->name : "0");
        for (const auto& saved : state.layers) {
            const auto* now = document.findLayer(saved.id);
            const auto* line = document.findLinetype(saved.linetype);
            const auto known = now != nullptr ? layer(now->name) : std::string_view{};
            if (known.empty()) {
                continue; // deleted since
            }
            const int flags = (saved.printed ? kPlotted : 0) | (saved.visible ? 0 : kOff) | (saved.frozen ? kFrozen : 0) | (saved.locked ? kLocked : 0);
            const auto aci = std::to_string(nearestAci(saved.color));
            out += group(330, known) + group(90, std::to_string(flags)) + group(62, aci);
            out += group(370, std::to_string(saved.lineweight.hundredths));
            const auto pattern = linetype(line != nullptr ? line->name : "Continuous");
            if (!pattern.empty()) {
                out += group(331, pattern);
            }
            out += group(1, "Color_" + aci) + group(440, "0");
            if (!isAciColor(saved.color)) {
                const auto rgb = (std::uint32_t{0xC2} << 24U) | (std::uint32_t{saved.color.r} << 16U)
                    | (std::uint32_t{saved.color.g} << 8U) | saved.color.b;
                out += group(92, std::to_string(static_cast<std::int32_t>(rgb)));
            }
        }
    }
    return out;
}

} // namespace microcad::io::dxf
