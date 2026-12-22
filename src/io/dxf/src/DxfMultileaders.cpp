#include "DxfMultileaders.hpp"

#include "DxfRecords.hpp"

#include <charconv>
#include <cmath>
#include <cstdlib>
#include <map>
#include <span>

namespace microcad::io::dxf {

namespace {

namespace geo = core::geometry;

constexpr char kKind = 'M';

double number(const Group& g) {
    return std::strtod(std::string{g.value}.c_str(), nullptr);
}

/// What the entity points at by handles.
struct Names {
    std::map<std::string, std::string, std::less<>> blocks;
    std::map<std::string, std::string, std::less<>> attributes;
    std::map<std::string, std::string, std::less<>> objects; ///< by the dictionaries they are in
};

Names namesIn(const std::string& dxf) {
    Names names;
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (isRecord(record, "BLOCK_RECORD")) {
            names.blocks.emplace(first(record, "5"), first(record, "2"));
        } else if (isRecord(record, "ATTDEF")) {
            names.attributes.emplace(first(record, "5"), trimmed(first(record, "2")));
        } else if (isRecord(record, "DICTIONARY")) {
            std::string_view key;
            for (const auto& g : record) {
                if (g.code == "3") {
                    key = g.value;
                } else if (g.code == "350" || g.code == "360") {
                    names.objects.emplace(g.value, key);
                }
            }
        }
    });
    return names;
}

std::string named(const std::map<std::string, std::string, std::less<>>& names, std::string_view handle) {
    const auto it = names.find(handle);
    return it != names.end() ? it->second : std::string{};
}

/// Codes mean different things in every section, so it goes one by one.
class Parser {
public:
    explicit Parser(const Names& names) : names_{names} {}

    Multileader parse(std::span<const Group> groups) {
        for (const auto& g : groups) {
            switch (section_) {
                case Section::Object: object(g); break;
                case Section::Context: context(g); break;
                case Section::Arm: arm(g); break;
                case Section::Line: line(g); break;
            }
        }
        if (!landings_ || type_ == kInvisible) {
            for (auto& l : out_.lines) {
                l.landing = {};
            }
        }
        if (type_ == kInvisible) {
            out_.lines.clear();
        }
        return std::move(out_);
    }

private:
    enum class Section { Object, Context, Arm, Line };
    enum class Content { None, Text, Block };
    static constexpr int kInvisible = 0;

    void object(const Group& g) {
        if (g.code == "300" && g.value.starts_with("CONTEXT_DATA")) {
            section_ = Section::Context;
        } else if (g.code == "340") {
            out_.style = named(names_.objects, g.value);
        } else if (g.code == "170") {
            type_ = static_cast<int>(number(g));
        } else if (g.code == "291") {
            landings_ = number(g) != 0.0;
        } else if (g.code == "330") {
            tag_ = named(names_.attributes, g.value);
        } else if (g.code == "302" && !tag_.empty()) {
            out_.attributes.emplace_back(tag_, g.value);
            tag_.clear();
        }
    }

    void context(const Group& g) {
        if (g.code == "301") {
            section_ = Section::Object;
        } else if (g.code == "302" && g.value.starts_with("LEADER")) {
            section_ = Section::Arm;
            arm_ = {};
            armFrom_ = out_.lines.size();
        } else if (g.code == "140") {
            out_.arrowSize = number(g);
        } else if (g.code == "41") {
            out_.textHeight = number(g);
        } else if (g.code == "145") {
            out_.textGap = number(g);
        } else if (g.code == "290") {
            content_ = number(g) != 0.0 ? Content::Text : Content::None;
        } else if (g.code == "296") {
            content_ = number(g) != 0.0 ? Content::Block : Content::None;
        } else if (content_ == Content::Text) {
            text(g);
        } else if (content_ == Content::Block) {
            block(g);
        }
    }

    void text(const Group& g) {
        if (g.code == "304") {
            out_.text = g.value;
        } else if (g.code == "340") {
            out_.textStyle = g.value;
        } else if (g.code == "12") {
            out_.textPosition.x = number(g);
        } else if (g.code == "22") {
            out_.textPosition.y = number(g);
        } else if (g.code == "13") {
            direction_.x = number(g);
        } else if (g.code == "23") {
            direction_.y = number(g);
            out_.textRotation = direction_.angle().radians();
        } else if (g.code == "43") {
            out_.textWidth = number(g);
        } else if (g.code == "171") {
            out_.textColumn = static_cast<int>(number(g));
        }
    }

    void block(const Group& g) {
        if (g.code == "341") {
            out_.block = named(names_.blocks, g.value);
        } else if (g.code == "15") {
            out_.blockPosition.x = number(g);
        } else if (g.code == "25") {
            out_.blockPosition.y = number(g);
        } else if (g.code == "16") {
            out_.blockScale.x = number(g);
        } else if (g.code == "26") {
            out_.blockScale.y = number(g);
        } else if (g.code == "46") {
            out_.blockRotation = number(g);
        }
    }

    void arm(const Group& g) {
        if (g.code == "303") {
            const double long_ = arm_.direction.length();
            for (std::size_t i = armFrom_; i < out_.lines.size(); ++i) {
                if (arm_.hasLast) {
                    out_.lines[i].points.push_back(arm_.last);
                }
                if (arm_.hasLanding && long_ > 0.0) {
                    out_.lines[i].landing = arm_.direction * (arm_.length / long_);
                }
            }
            section_ = Section::Context;
        } else if (g.code == "304") {
            out_.lines.emplace_back();
            section_ = Section::Line;
        } else if (g.code == "290") {
            arm_.hasLast = number(g) != 0.0;
        } else if (g.code == "291") {
            arm_.hasLanding = number(g) != 0.0;
        } else if (g.code == "10") {
            arm_.last.x = number(g);
        } else if (g.code == "20") {
            arm_.last.y = number(g);
        } else if (g.code == "11") {
            arm_.direction.x = number(g);
        } else if (g.code == "21") {
            arm_.direction.y = number(g);
        } else if (g.code == "40") {
            arm_.length = number(g);
        }
    }

    void line(const Group& g) {
        auto& points = out_.lines.back().points;
        if (g.code == "305") {
            section_ = Section::Arm;
        } else if (g.code == "10") {
            points.push_back({number(g), 0.0});
        } else if (g.code == "20" && !points.empty()) {
            points.back().y = number(g);
        }
    }

    /// Lines that meet at one side of the text.
    struct Arm {
        bool hasLast{false};
        bool hasLanding{false};
        geo::Vec2 last{};
        geo::Vec2 direction{};
        double length{0.0};
    };

    const Names& names_;
    Multileader out_{};
    Section section_{Section::Object};
    Content content_{Content::None};
    Arm arm_{};
    std::size_t armFrom_{0};
    geo::Vec2 direction_{1.0, 0.0};
    std::string tag_;
    int type_{1};
    bool landings_{true};
};

} // namespace

std::string multileadersAsTexts(const std::string& dxf, std::vector<Multileader>& found) {
    if (dxf.find("MULTILEADER") == std::string::npos && dxf.find("MLEADER") == std::string::npos) {
        return dxf;
    }
    const auto names = namesIn(dxf);
    std::string out;
    out.reserve(dxf.size());
    eachRecord(dxf, [&](const std::vector<Group>& record) {
        if (!isRecord(record, "MULTILEADER") && !isRecord(record, "MLEADER")) {
            for (const auto& g : record) {
                out += g.source;
            }
            return;
        }
        const auto own = std::ranges::find_if(record, [](const Group& g) {
            return (g.code == "100" && g.value == "AcDbMLeader") || g.code == "300";
        });
        out += group(0, "TEXT");
        for (auto g = record.begin() + 1; g != own; ++g) {
            out += g->source;
        }
        out += group(10, "0.0") + group(20, "0.0") + group(40, "1.0");
        // Last: libdxfrw loses the first group of the first object in a block.
        out += group(1, std::string{kMark} + kKind + std::to_string(found.size()));
        found.push_back(Parser{names}.parse({own, record.end()}));
    });
    return out;
}

std::optional<std::size_t> multileaderIndex(std::string_view text) {
    std::size_t index = 0;
    if (text.size() < 3 || text[0] != kMark || text[1] != kKind) {
        return std::nullopt;
    }
    const auto read = std::from_chars(text.data() + 2, text.data() + text.size(), index);
    return read.ec == std::errc{} ? std::optional{index} : std::nullopt;
}

} // namespace microcad::io::dxf
