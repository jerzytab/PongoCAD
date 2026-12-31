#include "FieldKinds.hpp"

#include <algorithm>
#include <charconv>

namespace pongocad::io::geo {

namespace model = core::model;

bool isPlainNumber(std::string_view text) noexcept {
    const auto bare = text.starts_with('-') ? text.substr(1) : text;
    const bool leadingZero = bare.size() > 1 && bare.front() == '0' && bare[1] != '.';
    constexpr std::size_t kExact = 16; // fifteen digits and a point
    if (bare.empty() || bare.size() > kExact || leadingZero || bare.find_first_not_of("0123456789.") != std::string_view::npos) {
        return false;
    }
    double value = 0.0;
    const auto read = std::from_chars(text.data(), text.data() + text.size(), value);
    return read.ec == std::errc{} && read.ptr == text.data() + text.size();
}

bool isPlainDate(const std::string& text) {
    const model::DataField date{{}, model::DataKind::Date, {}};
    return text.size() == 10 && model::dataValueFrom(date, text).has_value();
}

void finishFields(FeatureSet& set, const std::vector<SeenValues>& all) {
    std::vector<std::string> taken;
    for (std::size_t i = 0; i < all.size(); ++i) {
        const auto& seen = all[i];
        auto& field = set.fields[i];
        field.kind = !seen.any ? model::DataKind::Text : seen.flag ? model::DataKind::Flag : seen.number ? model::DataKind::Number
                   : seen.date ? model::DataKind::Date : model::DataKind::Text;
        for (std::size_t next = i + 1; !model::isValidDataName(field.name) || std::ranges::contains(taken, field.name); ++next) {
            field.name = "field_" + std::to_string(next);
        }
        taken.push_back(field.name);
    }
    for (auto& feature : set.features) {
        feature.values.resize(set.fields.size());
        for (std::size_t i = 0; i < set.fields.size(); ++i) {
            feature.values[i] = model::dataValueFrom(set.fields[i], feature.values[i]).value_or(std::string{});
        }
    }
}

} // namespace pongocad::io::geo
