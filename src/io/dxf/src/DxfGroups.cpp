#include "DxfGroups.hpp"

#include "DxfObjects.hpp"

#include <microcad/core/model/Groups.hpp>
#include <microcad/io/dxf/DxfText.hpp>

#include <algorithm>
#include <map>
#include <optional>
#include <string_view>
#include <unordered_map>

namespace microcad::io::dxf {

namespace model = core::model;

namespace {

constexpr std::string_view kGroups = "ACAD_GROUP";

/// Names of objects in the dictionaries of the file, by handles.
void collectNames(const std::vector<Group>& dictionary, std::unordered_map<std::uint64_t, std::string>& names) {
    std::string_view name;
    for (const auto& g : dictionary) {
        if (g.code == "3") {
            name = g.value;
        } else if ((g.code == "350" || g.code == "360") && !name.empty()) {
            names.emplace(handleOf(g.value), name);
            name = {};
        }
    }
}

std::string groupObject(const model::GroupMembers& group, const std::string& handle, std::string_view owner, const auto& handleOfObject) {
    auto out = dxf::group(0, "GROUP") + dxf::group(5, handle) + dxf::group(102, "{ACAD_REACTORS") + dxf::group(330, owner)
        + dxf::group(102, "}") + dxf::group(330, owner) + dxf::group(100, "AcDbGroup")
        + dxf::group(300, textFromPlain(group.group->description)) + dxf::group(70, group.group->name.empty() ? "1" : "0")
        + dxf::group(71, "1");
    for (const auto id : group.objects) {
        for (const auto its : handleOfObject(id)) {
            out += dxf::group(340, hex(its));
        }
    }
    return out;
}

} // namespace

std::vector<RawGroup> groupsIn(const std::string& dxf) {
    std::vector<RawGroup> out;
    if (dxf.find("AcDbGroup") == std::string::npos) {
        return out;
    }
    std::vector<std::uint64_t> handles;
    std::unordered_map<std::uint64_t, std::string> names;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "DICTIONARY")) {
            collectNames(record, names);
        } else if (isRecord(record, "GROUP")) {
            handles.push_back(handleIn(record));
            auto& group = out.emplace_back(std::string{}, std::string{first(record, "300")});
            for (const auto& g : record) {
                if (g.code == "340") {
                    group.objects.push_back(handleOf(g.value));
                }
            }
        }
    });
    for (std::size_t i = 0; i < out.size(); ++i) {
        if (const auto name = names.find(handles[i]); name != names.end() && !name->second.starts_with('*')) {
            out[i].name = name->second;
        }
    }
    std::ranges::stable_sort(out, std::ranges::greater{}, [](const RawGroup& group) { return group.objects.size(); });
    return out;
}

std::string groupMark(model::EntityId id) {
    return dxf::group(999, std::format("{}G{}", kMark, id.value));
}

std::string withGroups(std::string dxf, const model::Document& document) {
    const auto groups = model::groupsOf(document);
    if (groups.empty()) {
        return dxf;
    }
    std::string out;
    out.reserve(dxf.size() + dxf.size() / 16);
    std::multimap<std::uint64_t, std::uint64_t> handles; // of objects, by ids
    const auto handlesOf = [&](model::EntityId id) {
        std::vector<std::uint64_t> its;
        for (auto [at, end] = handles.equal_range(id.value); at != end; ++at) {
            its.push_back(at->second);
        }
        return its;
    };
    std::uint64_t next = 0;
    std::size_t seedAt = 0;
    std::uint64_t owner = 0; // the dictionary of groups
    std::string objects;
    std::string_view section;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "SECTION")) {
            section = first(record, "2");
        } else if (isRecord(record, "ENDSEC") && section == "OBJECTS") {
            out += objects;
        }
        bool seed = false;
        bool ofGroups = false;
        for (const auto& g : record) {
            if (seed && g.code == "5") {
                next = handleOf(g.value);
                seedAt = out.size(); // written at the end
            } else if (const auto id = g.code == "999" ? markedIndex(g.value, 'G') : std::nullopt) {
                handles.emplace(*id, handleIn(record));
            } else {
                out += g.source;
            }
            seed = g.code == "9" && g.value == "$HANDSEED";
            if (ofGroups && g.code == "350") {
                owner = handleOf(g.value);
            }
            ofGroups = g.code == "3" && g.value == kGroups;
        }
        if (owner != 0 && isRecord(record, "DICTIONARY") && handleIn(record) == owner) {
            int unnamed = 0;
            for (const auto& group : groups) {
                const auto handle = hex(next++);
                const auto name = group.group->name.empty() ? std::format("*A{}", ++unnamed) : textFromPlain(group.group->name);
                out += dxf::group(3, name) + dxf::group(350, handle);
                objects += groupObject(group, handle, hex(owner), handlesOf);
            }
        }
    });
    out.insert(seedAt, dxf::group(5, hex(next)));
    return out;
}

} // namespace microcad::io::dxf
