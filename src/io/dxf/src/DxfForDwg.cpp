#include "DxfForDwg.hpp"

#include "DxfDynamicBlocks.hpp"
#include "DxfRecords.hpp"

#include <map>
#include <set>
#include <utility>
#include <vector>

namespace pongocad::io::dxf {

namespace model = core::model;

model::Document withPlainBlocks(const model::Document& document) {
    std::vector<ChangedCopy> copies;
    auto out = withChangedCopies(document, copies).value_or(document);
    auto blocks = out.blocks();
    for (auto& block : blocks) {
        if (block->traits.behavior.empty()) {
            continue;
        }
        auto contents = block->entities;
        std::erase_if(contents, [&](const model::Entity& entity) { return block->hides(entity); });
        for (auto& entity : contents) {
            entity.hiddenIn = 0;
        }
        auto traits = block->traits;
        traits.behavior = {};
        block = model::makeBlock(block->name, block->base, std::move(contents), std::move(traits));
    }
    out.setBlocks(std::move(blocks));
    out.setTies({});
    return out;
}

namespace {

/// The dictionary of plot styles: AutoCAD refuses a DWG that has it from LibreDWG, and makes one when it is missing.
bool isPlotStyle(const std::vector<Group>& record) {
    return isRecord(record, "ACDBDICTIONARYWDFLT") || isRecord(record, "ACDBPLACEHOLDER");
}

struct Handles {
    std::map<std::string, std::string, std::less<>> blocks; ///< of their records, by names
    std::set<std::string, std::less<>> plotStyles;
};

Handles handlesIn(const std::string& dxf) {
    Handles out;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "BLOCK_RECORD")) {
            out.blocks.emplace(first(record, "2"), first(record, "5"));
        } else if (isPlotStyle(record)) {
            out.plotStyles.emplace(first(record, "5"));
        }
    });
    return out;
}

std::string withoutPlotStyles(const std::vector<Group>& dictionary, const Handles& handles) {
    std::string out;
    for (std::size_t i = 0; i < dictionary.size(); ++i) {
        if (dictionary[i].code == "3" && i + 1 < dictionary.size() && handles.plotStyles.contains(dictionary[i + 1].value)) {
            ++i;
            continue;
        }
        out += dictionary[i].source;
    }
    return out;
}

/// An entry of the table with the handle `table`. libdxfrw gives some of them to a wrong one.
std::string tableEntry(const std::vector<Group>& record, std::string_view table) {
    const auto name = first(record, "2");
    const bool nameless = name.starts_with('*') && !name.starts_with("*Model_Space") && !name.starts_with("*Paper_Space");
    std::string out;
    bool head = true;
    for (const auto& g : record) {
        head = head && g.code != "100";
        if (head && g.code == "330" && !table.empty()) {
            out += group(330, table);
        } else if (g.code == "70" && isRecord(record, "BLOCK_RECORD")) {
            out += group(70, nameless ? "1" : "0"); // LibreDWG takes the units of the block for its flags
        } else {
            out += g.source;
        }
    }
    return out;
}

/// An object with its owner, which LibreDWG does not find out from where the object is.
std::string ownedBy(const std::vector<Group>& record, std::string_view owner) {
    const bool rotated = std::ranges::any_of(record, [](const Group& g) { return g.code == "100" && g.value == "AcDbRotatedDimension"; });
    std::string out;
    std::string rotation;
    bool head = true;
    bool inList = false; // the handles in braces are not owners
    for (const auto& g : record) {
        if (head && g.code == "102") {
            inList = g.value.starts_with('{');
        }
        if (head && !inList && g.code == "330") {
            continue;
        }
        if (head && g.code == "100") {
            head = false;
            out += group(330, owner);
        }
        if (rotated && g.code == "50") { // which it would take for the slant of the lines
            rotation = g.source;
            continue;
        }
        out += g.source;
        if (g.code == "100" && g.value == "AcDbRotatedDimension") {
            out += rotation;
        }
    }
    return out;
}

} // namespace

std::string withDetailsForDwg(const std::string& dxf) {
    const auto handles = handlesIn(dxf);
    const auto blockHandle = [&](std::string_view name) {
        const auto it = handles.blocks.find(name);
        return it != handles.blocks.end() ? std::string_view{it->second} : std::string_view{};
    };
    std::string out;
    out.reserve(dxf.size() + dxf.size() / 8);
    std::string_view section;
    std::string_view table;       // its name
    std::string_view tableHandle;
    std::string_view block;       // the handle of the record of the block being read
    std::string_view parent;      // of attributes and vertices
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        const auto type = record.front().value;
        const auto keep = [&] {
            for (const auto& g : record) {
                out += g.source;
            }
        };
        if (type == "SECTION") {
            section = first(record, "2");
            keep();
        } else if (type == "TABLE") {
            table = first(record, "2");
            tableHandle = first(record, "5");
            keep();
        } else if (section == "TABLES" && type == table) {
            out += tableEntry(record, tableHandle);
        } else if (section == "OBJECTS" && isPlotStyle(record)) {
            return;
        } else if (section == "OBJECTS" && type == "DICTIONARY") {
            out += withoutPlotStyles(record, handles);
        } else if ((section == "BLOCKS" || section == "ENTITIES") && type != "ENDSEC") {
            if (type == "BLOCK") {
                block = blockHandle(first(record, "2"));
            }
            auto owner = section == "BLOCKS" ? block : blockHandle(first(record, "67") == "1" ? "*Paper_Space" : "*Model_Space");
            if (type == "INSERT" || type == "POLYLINE") {
                parent = first(record, "5");
            } else if (type == "ATTRIB" || type == "VERTEX" || type == "SEQEND") {
                owner = parent;
            }
            owner.empty() ? keep() : void(out += ownedBy(record, owner));
        } else {
            keep();
        }
    });
    return out;
}

} // namespace pongocad::io::dxf
