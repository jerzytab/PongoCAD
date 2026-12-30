#include <pongocad/core/model/ObjectData.hpp>

#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/References.hpp>

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <format>
#include <utility>

namespace pongocad::core::model {

namespace {

constexpr std::size_t kLongestName = 200;

bool isControl(char c) noexcept {
    return static_cast<unsigned char>(c) < 0x20 || c == 0x7f;
}

std::string oneLine(std::string_view text) {
    std::string out{text};
    std::ranges::replace_if(out, isControl, ' ');
    const auto from = out.find_first_not_of(' ');
    return from == std::string::npos ? std::string{} : out.substr(from, out.find_last_not_of(' ') - from + 1);
}

std::optional<std::string> numberFrom(std::string text) {
    std::ranges::replace(text, ',', '.');
    double value = 0.0;
    const auto read = std::from_chars(text.data(), text.data() + text.size(), value);
    if (read.ec != std::errc{} || read.ptr != text.data() + text.size() || !std::isfinite(value)) {
        return std::nullopt;
    }
    return std::format("{}", value == 0.0 ? 0.0 : value); // never "-0"
}

/// Three whole numbers with `separator` between them.
std::optional<std::array<int, 3>> partsOf(std::string_view text, char separator) {
    std::array<int, 3> parts{};
    const char* at = text.data();
    const char* const end = at + text.size();
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (i > 0 && (at == end || *at++ != separator)) {
            return std::nullopt;
        }
        const auto read = std::from_chars(at, end, parts[i]);
        if (read.ec != std::errc{} || parts[i] <= 0) {
            return std::nullopt;
        }
        at = read.ptr;
    }
    return at == end ? std::optional{parts} : std::nullopt;
}

std::optional<std::string> dateFrom(std::string_view text) {
    auto parts = partsOf(text, '-');
    if (!parts) {
        parts = partsOf(text, '.');
        if (parts) {
            std::swap((*parts)[0], (*parts)[2]);
        }
    }
    if (!parts || (*parts)[0] < 1000 || (*parts)[0] > 9999 || (*parts)[1] > 12 || (*parts)[2] > 31) {
        return std::nullopt;
    }
    const auto [year, month, day] = *parts;
    const std::chrono::year_month_day date{
        std::chrono::year{year}, std::chrono::month{static_cast<unsigned>(month)}, std::chrono::day{static_cast<unsigned>(day)}
    };
    return date.ok() ? std::optional{std::format("{:04}-{:02}-{:02}", year, month, day)} : std::nullopt;
}

} // namespace

DataKind dataKindOf(std::string_view name) noexcept {
    const auto known = std::ranges::find(kDataKindNames, name);
    return known != kDataKindNames.end() ? static_cast<DataKind>(known - kDataKindNames.begin()) : DataKind::Text;
}

const DataField* DataSet::find(std::string_view field) const noexcept {
    const auto known = std::ranges::find(fields, field, &DataField::name);
    return known != fields.end() ? &*known : nullptr;
}

std::string_view ObjectData::value(std::string_view set, std::string_view field) const noexcept {
    const auto its = sets.find(set);
    if (its == sets.end()) {
        return {};
    }
    const auto found = its->second.find(field);
    return found != its->second.end() ? std::string_view{found->second} : std::string_view{};
}

bool isSameData(const ObjectDataPtr& a, const ObjectDataPtr& b) noexcept {
    return a == b || (a && b && *a == *b);
}

bool isValidDataName(std::string_view name) noexcept {
    return !name.empty() && name.size() <= kLongestName && name.front() != ' ' && name.back() != ' ' && std::ranges::none_of(name, isControl);
}

std::optional<std::string> dataValueFrom(const DataField& field, std::string_view text) {
    auto value = oneLine(text);
    if (value.empty()) {
        return value;
    }
    switch (field.kind) {
        case DataKind::Text: return value;
        case DataKind::Number: return numberFrom(std::move(value));
        case DataKind::Date: return dateFrom(value);
        case DataKind::Choice: return std::ranges::contains(field.options, value) ? std::optional{value} : std::nullopt;
        case DataKind::Flag: return value == kDataYes || value == kDataNo ? std::optional{value} : std::nullopt;
    }
    return std::nullopt;
}

const DataSet* findDataSet(const std::vector<DataSet>& sets, std::string_view name) noexcept {
    const auto known = std::ranges::find(sets, name, &DataSet::name);
    return known != sets.end() ? &*known : nullptr;
}

void addDataSets(std::vector<DataSet>& sets, const std::vector<DataSet>& known, const ObjectData& data) {
    for (const auto& [name, values] : data.sets) {
        const auto* model = findDataSet(known, name);
        auto its = std::ranges::find(sets, name, &DataSet::name);
        if (its == sets.end()) {
            sets.push_back(model != nullptr ? *model : DataSet{name, {}});
            its = sets.end() - 1;
        }
        for (const auto& [field, value] : values) {
            if (its->find(field) == nullptr) {
                const auto* described = model != nullptr ? model->find(field) : nullptr;
                its->fields.push_back(described != nullptr ? *described : DataField{field, DataKind::Text, {}});
            }
        }
    }
}

void completeDataSets(Document& document) {
    auto sets = document.dataSets();
    const auto complete = [&](const std::vector<Entity>& entities) {
        for (const auto& entity : entities) {
            if (entity.data) {
                addDataSets(sets, {}, *entity.data);
            }
        }
    };
    complete(document.entities());
    for (const auto& block : document.blocks()) {
        if (!isReference(*block)) {
            complete(block->entities);
        }
    }
    if (sets != document.dataSets()) {
        document.setDataSets(std::move(sets));
    }
}

} // namespace pongocad::core::model
