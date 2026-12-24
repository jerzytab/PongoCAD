#include "DxfHyperlinks.hpp"

#include "DxfRecords.hpp"

#include <algorithm>
#include <optional>
#include <utility>

namespace microcad::io::dxf {

namespace {

/// The most that a text of extended data holds.
constexpr std::size_t kMostBytes = 255;

/// A single line, cut to what extended data holds.
std::string oneLine(std::string text) {
    if (text.size() > kMostBytes) {
        auto end = kMostBytes;
        while (end > 0 && (static_cast<unsigned char>(text[end]) & 0xc0U) == 0x80U) {
            --end; // not in the middle of a letter
        }
        text.resize(end);
    }
    std::ranges::replace_if(text, [](char c) { return c == '\n' || c == '\r'; }, ' ');
    return text;
}

std::string extendedData(const core::model::Hyperlink& link) {
    if (link.address.size() > kMostBytes || link.place.size() > kMostBytes) {
        return {}; // cut, it would lead elsewhere
    }
    auto out = group(1001, kHyperlinkApplication) + group(1000, oneLine(link.address));
    if (!link.description.empty() || !link.place.empty()) {
        out += group(1002, "{") + group(1000, oneLine(link.description));
        if (!link.place.empty()) {
            out += group(1000, oneLine(link.place));
        }
        out += group(1002, "}");
    }
    return out;
}

} // namespace

std::shared_ptr<const core::model::Hyperlink> hyperlinkOf(const DRW_Entity& e) {
    std::vector<std::string> texts; // address, description, place
    bool ours = false;
    int depth = 0;
    for (const auto& item : e.extData) {
        if (item->type() != DRW_Variant::STRING) {
            continue;
        }
        const auto& text = *item->content.s;
        if (item->code() == 1001) {
            ours = text == kHyperlinkApplication;
        } else if (ours && item->code() == 1002) {
            depth += text == "{" ? 1 : -1;
        } else if (ours && item->code() == 1000 && depth <= 1) {
            texts.push_back(text);
        }
    }
    texts.resize(std::max<std::size_t>(texts.size(), 3));
    core::model::Hyperlink link{std::move(texts[0]), std::move(texts[2]), std::move(texts[1])};
    return link.isSet() ? std::make_shared<const core::model::Hyperlink>(std::move(link)) : nullptr;
}

std::string hyperlinkMark(std::size_t index) {
    return group(999, std::format("{}H{}", kMark, index));
}

std::string withHyperlinks(std::string dxf, const std::vector<std::shared_ptr<const core::model::Hyperlink>>& links) {
    if (std::ranges::none_of(links, [](const auto& link) { return link != nullptr; })) {
        return dxf;
    }
    std::string out;
    out.reserve(dxf.size());
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        std::optional<std::size_t> own;
        for (const auto& g : record) {
            if (const auto index = g.code == "999" ? markedIndex(g.value, 'H') : std::nullopt) {
                own = index;
            } else {
                out += g.source;
            }
        }
        if (own && *own < links.size() && links[*own]) {
            out += extendedData(*links[*own]);
        }
    });
    return out;
}

} // namespace microcad::io::dxf
