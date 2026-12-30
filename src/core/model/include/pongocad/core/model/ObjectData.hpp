#pragma once

#include <array>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::model {

class Document;

/// What may be filled in. Values are always kept as text, so that nothing is
/// lost when the kind of a field changes; see dataValueFrom().
enum class DataKind { Text, Number, Date, Choice, Flag };

/// The names of the kinds in files, in their order.
inline constexpr std::array<std::string_view, 5> kDataKindNames{"text", "number", "date", "choice", "flag"};
/// Text for an unknown name.
[[nodiscard]] DataKind dataKindOf(std::string_view name) noexcept;

inline constexpr std::string_view kDataYes = "1";
inline constexpr std::string_view kDataNo = "0";

struct DataField {
    std::string name{};
    DataKind kind{DataKind::Text};
    std::vector<std::string> options{}; ///< of a choice

    bool operator==(const DataField&) const = default;
};

/// What is told about objects of one sort, such as the number and the owner of a plot.
struct DataSet {
    std::string name{};
    std::vector<DataField> fields{};

    [[nodiscard]] const DataField* find(std::string_view field) const noexcept;
    bool operator==(const DataSet&) const = default;
};

/// What is told about one object: values by the names of fields, by the names of sets.
/// A field that is not filled in has none, and a set may be there with no values at all.
struct ObjectData {
    using Values = std::map<std::string, std::string, std::less<>>;
    std::map<std::string, Values, std::less<>> sets{};

    /// Empty when it is not filled in.
    [[nodiscard]] std::string_view value(std::string_view set, std::string_view field) const noexcept;
    bool operator==(const ObjectData&) const = default;
};
using ObjectDataPtr = std::shared_ptr<const ObjectData>;

/// By what is told, not by the pointers.
[[nodiscard]] bool isSameData(const ObjectDataPtr& a, const ObjectDataPtr& b) noexcept;

/// Of a set or a field: short enough for DXF and without control characters.
[[nodiscard]] bool isValidDataName(std::string_view name) noexcept;

/// The value as it is kept: numbers with a point, dates as 2026-12-30, texts in one line.
/// Dates may be typed as 30.12.2026 too. Empty for an empty text; nullopt when the field cannot have it.
[[nodiscard]] std::optional<std::string> dataValueFrom(const DataField& field, std::string_view text);

[[nodiscard]] const DataSet* findDataSet(const std::vector<DataSet>& sets, std::string_view name) noexcept;

/// Adds to `sets` what `data` needs and they lack: from `known`, and what is not there either as texts.
void addDataSets(std::vector<DataSet>& sets, const std::vector<DataSet>& known, const ObjectData& data);

/// For a drawing that was just read: gives it sets for all the data its objects have, those in blocks too.
void completeDataSets(Document& document);

} // namespace pongocad::core::model
