#include <pongocad/io/geo/GeoPackage.hpp>
#include <pongocad/io/geo/MapExport.hpp>

#include "Binary.hpp"
#include "FieldNames.hpp"

#include <sqlite3.h>

#include <algorithm>
#include <charconv>
#include <format>
#include <limits>
#include <memory>
#include <utility>

namespace pongocad::io::geo {

namespace {

namespace model = core::model;

constexpr const char* kNotOne = "This is not a GeoPackage file.";
constexpr const char* kDamaged = "The file could not be read to its end.";
constexpr const char* kTooMuch = "There is too much in this file. Set the project area first.";

struct Close {
    void operator()(sqlite3* db) const noexcept { sqlite3_close_v2(db); }
};
using Database = std::unique_ptr<sqlite3, Close>;

/// Names of tables and columns come from the file.
std::string inQuotes(std::string_view name) {
    std::string out{"\""};
    for (const char c : name) {
        out += c;
        if (c == '"') {
            out += c;
        }
    }
    return out + '"';
}

class Query {
public:
    Query(sqlite3* db, const std::string& sql) {
        sqlite3_stmt* made = nullptr;
        if (sqlite3_prepare_v2(db, sql.c_str(), static_cast<int>(sql.size()), &made, nullptr) == SQLITE_OK) {
            statement_.reset(made);
        }
    }

    [[nodiscard]] explicit operator bool() const noexcept { return statement_ != nullptr; }
    /// False at the end, and when something went wrong: see isBroken().
    bool next() noexcept {
        last_ = statement_ ? sqlite3_step(statement_.get()) : SQLITE_ERROR;
        return last_ == SQLITE_ROW;
    }
    [[nodiscard]] bool isBroken() const noexcept { return last_ != SQLITE_ROW && last_ != SQLITE_DONE; }
    void again() noexcept { sqlite3_reset(statement_.get()); }

    [[nodiscard]] int type(int column) const noexcept { return sqlite3_column_type(statement_.get(), column); }
    [[nodiscard]] std::string text(int column) const {
        const auto* found = sqlite3_column_text(statement_.get(), column);
        return found == nullptr ? std::string{} : std::string{reinterpret_cast<const char*>(found), size(column)};
    }
    [[nodiscard]] double real(int column) const noexcept { return sqlite3_column_double(statement_.get(), column); }
    [[nodiscard]] std::string_view bytes(int column) const noexcept {
        const auto* found = sqlite3_column_blob(statement_.get(), column);
        return found == nullptr ? std::string_view{} : std::string_view{static_cast<const char*>(found), size(column)};
    }

    void bind(int place, std::string_view text) { sqlite3_bind_text64(statement_.get(), place, text.data(), text.size(), SQLITE_TRANSIENT, SQLITE_UTF8); }
    void bindBytes(int place, std::string_view bytes) { sqlite3_bind_blob64(statement_.get(), place, bytes.data(), bytes.size(), SQLITE_TRANSIENT); }
    void bind(int place, double value) { sqlite3_bind_double(statement_.get(), place, value); }
    void bind(int place, std::int64_t value) { sqlite3_bind_int64(statement_.get(), place, value); }
    void bindNothing(int place) { sqlite3_bind_null(statement_.get(), place); }

private:
    struct Finalize {
        void operator()(sqlite3_stmt* one) const noexcept { sqlite3_finalize(one); }
    };

    [[nodiscard]] std::size_t size(int column) const noexcept { return static_cast<std::size_t>(sqlite3_column_bytes(statement_.get(), column)); }

    std::unique_ptr<sqlite3_stmt, Finalize> statement_{};
    int last_{SQLITE_DONE};
};

std::string utf8(const std::filesystem::path& path) {
    const auto text = path.generic_u8string();
    return {text.begin(), text.end()};
}

/// QGIS leaves its files ready for writing beside them. Reading one as usual would make such files anew and leave them
/// there, so it is read as one that nobody writes to, unless somebody does.
bool isReadQuietly(const std::filesystem::path& file) {
    auto beside = file;
    beside += "-wal";
    std::error_code error;
    return !std::filesystem::exists(beside, error);
}

Database open(const std::filesystem::path& file, bool quietly) {
    std::string address{"file:"};
    if (const auto path = utf8(file); !path.starts_with('/')) {
        address += '/'; // of a disk of Windows
    }
    for (const char c : utf8(file)) {
        const bool plain = c != '%' && c != '?' && c != '#' && static_cast<unsigned char>(c) > ' ';
        address += plain ? std::string(1, c) : std::format("%{:02x}", static_cast<unsigned char>(c));
    }
    sqlite3* made = nullptr;
    const int done = sqlite3_open_v2((address + (quietly ? "?immutable=1" : "")).c_str(), &made, SQLITE_OPEN_READONLY | SQLITE_OPEN_URI | SQLITE_OPEN_NOMUTEX, nullptr);
    Database out{made};
    if (done != SQLITE_OK) {
        return nullptr;
    }
    // The file may come from a stranger: what is written in it must not run anything.
    sqlite3_db_config(out.get(), SQLITE_DBCONFIG_DEFENSIVE, 1, nullptr);
    sqlite3_db_config(out.get(), SQLITE_DBCONFIG_TRUSTED_SCHEMA, 0, nullptr);
    constexpr int kPatience = 2000; // milliseconds, while another program writes
    sqlite3_busy_timeout(out.get(), kPatience);
    Query look{out.get(), "SELECT count(*) FROM sqlite_master"};
    return look.next() ? std::move(out) : nullptr;
}

std::expected<Database, std::string> opened(const std::filesystem::path& file) {
    std::error_code error;
    if (!std::filesystem::is_regular_file(file, error)) {
        return std::unexpected{"The file is missing."};
    }
    const bool quietly = isReadQuietly(file);
    auto out = open(file, quietly);
    if (!out && !quietly) {
        out = open(file, true); // in a folder where nothing may be written
    }
    if (!out) {
        return std::unexpected{kNotOne};
    }
    return out;
}

struct TableRow {
    MapTable table;
    std::string column; ///< with the shapes
};

std::expected<std::vector<TableRow>, std::string> rowsOf(sqlite3* db) {
    Query found{db, "SELECT c.table_name, c.identifier, g.column_name, g.srs_id, s.organization, s.organization_coordsys_id, s.definition, c.last_change"
                    " FROM gpkg_contents c JOIN gpkg_geometry_columns g ON g.table_name = c.table_name COLLATE NOCASE"
                    " LEFT JOIN gpkg_spatial_ref_sys s ON s.srs_id = g.srs_id WHERE c.data_type = 'features' ORDER BY c.rowid"};
    if (!found) {
        return std::unexpected{kNotOne};
    }
    std::vector<TableRow> out;
    while (found.next()) {
        TableRow row{{.name = found.text(0), .title = found.text(1), .changed = found.text(7)}, found.text(2)};
        if (row.table.title.empty()) {
            row.table.title = row.table.name;
        }
        if (found.real(3) > 0.0) { // the others mean that nobody knows
            const auto number = found.text(5);
            const bool epsg = isSameName(found.text(4), "EPSG");
            row.table.system = !epsg ? found.text(6) : number == "4326" ? "OGC:CRS84" : "EPSG:" + number;
        }
        out.push_back(std::move(row));
    }
    if (found.isBroken()) {
        return std::unexpected{kDamaged};
    }
    return out;
}

struct Column {
    std::string name;
    model::DataField field;
};

model::DataKind kindOf(std::string type) {
    std::ranges::transform(type, type.begin(), [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; });
    if (type == "BOOLEAN") {
        return model::DataKind::Flag;
    }
    if (type == "DATE") {
        return model::DataKind::Date;
    }
    const bool number = type.contains("INT") || type == "DOUBLE" || type == "FLOAT" || type == "REAL" || type == "NUMERIC";
    return number ? model::DataKind::Number : model::DataKind::Text;
}

struct Columns {
    std::vector<Column> values{};
    bool hasRows{false}; ///< a table; a view has no numbers of rows
};

Columns columnsOf(sqlite3* db, const TableRow& row) {
    Columns out;
    std::vector<model::DataField> fields;
    Query found{db, "PRAGMA table_info(" + inQuotes(row.table.name) + ")"};
    while (found.next()) {
        const auto name = found.text(1);
        const auto type = found.text(2);
        if (found.real(5) > 0.0) { // the number of the row, which only the database needs
            out.hasRows = true;
            continue;
        }
        if (isSameName(name, row.column) || isSameName(type, "BLOB")) {
            continue;
        }
        fields.push_back({freeFieldName(name, fields), kindOf(type), {}});
        out.values.push_back({name, fields.back()});
    }
    return out;
}

/// Of the shapes that reach into the area, when the file has a list of their places.
std::string condition(sqlite3* db, const TableRow& row, bool hasRows, const Area& area) {
    const auto index = "rtree_" + row.table.name + "_" + row.column;
    Query known{db, "SELECT 1 FROM sqlite_master WHERE type = 'table' AND name = ?1 COLLATE NOCASE"};
    known.bind(1, index);
    if (!area || !hasRows || !known.next()) {
        return {};
    }
    return std::format(" WHERE rowid IN (SELECT id FROM {} WHERE maxx >= {} AND minx <= {} AND maxy >= {} AND miny <= {})", inQuotes(index),
                       area->min.x, area->max.x, area->min.y, area->max.y);
}

std::expected<FeatureSet, std::string> readTable(sqlite3* db, const TableRow& row, const Area& area) {
    const auto columns = columnsOf(db, row);
    FeatureSet out{.system = row.table.system};
    auto sql = "SELECT " + inQuotes(row.column);
    for (const auto& column : columns.values) {
        out.fields.push_back(column.field);
        sql += ", " + inQuotes(column.name);
    }
    sql += " FROM " + inQuotes(row.table.name) + condition(db, row, columns.hasRows, area);
    Query found{db, sql};
    if (!found) {
        return std::unexpected{kDamaged};
    }
    std::size_t vertices = 0;
    while (found.next()) {
        if (found.type(0) == SQLITE_NULL) {
            continue;
        }
        auto shapes = shapesIn(found.bytes(0), out.leftOut);
        std::erase_if(shapes, [&](const Feature& one) { return area && !area->intersects(one.boundingBox()); });
        if (shapes.empty()) {
            continue;
        }
        std::vector<std::string> values;
        for (std::size_t i = 0; i < columns.values.size(); ++i) {
            values.push_back(model::dataValueFrom(columns.values[i].field, found.text(static_cast<int>(i) + 1)).value_or(std::string{}));
        }
        for (auto& shape : shapes) {
            for (const auto& part : shape.parts) {
                vertices += part.size();
            }
            shape.values = values;
            out.features.push_back(std::move(shape));
        }
        if (vertices > kMostVertices) {
            return std::unexpected{kTooMuch};
        }
    }
    if (found.isBroken()) {
        return std::unexpected{kDamaged};
    }
    return out;
}

// Writing.

bool run(sqlite3* db, const std::string& sql) {
    return sqlite3_exec(db, sql.c_str(), nullptr, nullptr, nullptr) == SQLITE_OK;
}

constexpr const char* kFrame = R"(
PRAGMA application_id = 1196444487;
PRAGMA user_version = 10300;
CREATE TABLE gpkg_spatial_ref_sys (srs_name TEXT NOT NULL, srs_id INTEGER PRIMARY KEY, organization TEXT NOT NULL,
  organization_coordsys_id INTEGER NOT NULL, definition TEXT NOT NULL, description TEXT);
CREATE TABLE gpkg_contents (table_name TEXT NOT NULL PRIMARY KEY, data_type TEXT NOT NULL, identifier TEXT UNIQUE, description TEXT DEFAULT '',
  last_change DATETIME NOT NULL DEFAULT (strftime('%Y-%m-%dT%H:%M:%fZ','now')), min_x DOUBLE, min_y DOUBLE, max_x DOUBLE, max_y DOUBLE, srs_id INTEGER,
  CONSTRAINT fk_gc_r_srs_id FOREIGN KEY (srs_id) REFERENCES gpkg_spatial_ref_sys(srs_id));
CREATE TABLE gpkg_geometry_columns (table_name TEXT NOT NULL, column_name TEXT NOT NULL, geometry_type_name TEXT NOT NULL, srs_id INTEGER NOT NULL,
  z TINYINT NOT NULL, m TINYINT NOT NULL, CONSTRAINT pk_geom_cols PRIMARY KEY (table_name, column_name), CONSTRAINT uk_gc_table_name UNIQUE (table_name),
  CONSTRAINT fk_gc_tn FOREIGN KEY (table_name) REFERENCES gpkg_contents(table_name), CONSTRAINT fk_gc_srs FOREIGN KEY (srs_id) REFERENCES gpkg_spatial_ref_sys (srs_id));
INSERT INTO gpkg_spatial_ref_sys VALUES
  ('Undefined Cartesian SRS', -1, 'NONE', -1, 'undefined', NULL),
  ('Undefined geographic SRS', 0, 'NONE', 0, 'undefined', NULL),
  ('WGS 84 geodetic', 4326, 'EPSG', 4326, 'GEOGCS["WGS 84",DATUM["WGS_1984",SPHEROID["WGS 84",6378137,298.257223563,AUTHORITY["EPSG","7030"]],AUTHORITY["EPSG","6326"]],PRIMEM["Greenwich",0,AUTHORITY["EPSG","8901"]],UNIT["degree",0.0174532925199433,AUTHORITY["EPSG","9122"]],AXIS["Latitude",NORTH],AXIS["Longitude",EAST],AUTHORITY["EPSG","4326"]]', NULL);
)";

bool isWhole(std::string_view text) {
    std::int64_t out = 0;
    return std::from_chars(text.data(), text.data() + text.size(), out).ptr == text.data() + text.size();
}

/// The words of the standard; a number is whole when all in the table are.
std::string typeOf(const FeatureSet& set, std::size_t field) {
    switch (set.fields[field].kind) {
        case model::DataKind::Number:
            return std::ranges::all_of(set.features, [&](const Feature& one) { return one.values[field].empty() || isWhole(one.values[field]); }) ? "INTEGER" : "DOUBLE";
        case model::DataKind::Date: return "DATE";
        case model::DataKind::Flag: return "BOOLEAN";
        case model::DataKind::Text:
        case model::DataKind::Choice: break;
    }
    return "TEXT";
}

void bindValue(Query& query, int place, model::DataKind kind, const std::string& value) {
    if (value.empty()) {
        query.bindNothing(place);
    } else if (kind == model::DataKind::Number && !isWhole(value)) {
        double number = 0.0;
        std::from_chars(value.data(), value.data() + value.size(), number);
        query.bind(place, number);
    } else if (kind == model::DataKind::Number || kind == model::DataKind::Flag) {
        std::int64_t number = 0;
        std::from_chars(value.data(), value.data() + value.size(), number);
        query.bind(place, number);
    } else {
        query.bind(place, std::string_view{value});
    }
}

bool addTable(sqlite3* db, const std::string& name, const MapSheet& sheet, int system) {
    const auto& set = sheet.set;
    const auto kind = set.features.empty() ? Feature::Kind::Points : set.features.front().kind;
    const bool many = std::ranges::any_of(set.features, [](const Feature& one) { return one.parts.size() > 1; });
    const std::string shape = std::string{many ? "MULTI" : ""} + (kind == Feature::Kind::Points ? "POINT" : kind == Feature::Kind::Lines ? "LINESTRING" : "POLYGON");

    std::vector<std::string> columns{"fid", "geom"};
    auto create = "CREATE TABLE " + inQuotes(name) + " (\"fid\" INTEGER PRIMARY KEY AUTOINCREMENT NOT NULL, \"geom\" " + shape;
    std::string into{"\"geom\""};
    std::string places{"?1"};
    for (std::size_t i = 0; i < set.fields.size(); ++i) {
        const auto column = freeName(set.fields[i].name, std::numeric_limits<std::uint8_t>::max(),
                                     [&](const std::string& one) { return std::ranges::any_of(columns, [&](const auto& other) { return isSameName(one, other); }); });
        columns.push_back(column);
        create += ", " + inQuotes(column) + " " + typeOf(set, i);
        into += ", " + inQuotes(column);
        places += std::format(", ?{}", i + 2);
    }
    core::geometry::BoundingBox box;
    std::ranges::for_each(set.features, [&](const Feature& one) { box.expandToInclude(one.boundingBox()); });

    Query contents{db, "INSERT INTO gpkg_contents (table_name, data_type, identifier, min_x, min_y, max_x, max_y, srs_id) VALUES (?1, 'features', ?1, ?2, ?3, ?4, ?5, ?6)"};
    contents.bind(1, std::string_view{name});
    for (const auto& [place, side] : {std::pair{2, box.min.x}, std::pair{3, box.min.y}, std::pair{4, box.max.x}, std::pair{5, box.max.y}}) {
        contents.bind(place, side);
    }
    contents.bind(6, std::int64_t{system});
    contents.next();
    Query geometry{db, "INSERT INTO gpkg_geometry_columns VALUES (?1, 'geom', ?2, ?3, 0, 0)"};
    geometry.bind(1, std::string_view{name});
    geometry.bind(2, std::string_view{shape});
    geometry.bind(3, std::int64_t{system});
    geometry.next();
    if (contents.isBroken() || geometry.isBroken() || !run(db, create + ")")) {
        return false;
    }
    Query add{db, "INSERT INTO " + inQuotes(name) + " (" + into + ") VALUES (" + places + ")"};
    for (const auto& feature : set.features) {
        add.bindBytes(1, binaryOf(feature, system, many));
        for (std::size_t i = 0; i < set.fields.size(); ++i) {
            bindValue(add, static_cast<int>(i) + 2, set.fields[i].kind, feature.values[i]);
        }
        add.next();
        if (add.isBroken()) {
            return false;
        }
        add.again();
    }
    return true;
}

} // namespace

std::expected<std::vector<MapTable>, std::string> tablesOfGeoPackage(const std::filesystem::path& file) {
    const auto db = opened(file);
    if (!db) {
        return std::unexpected{db.error()};
    }
    auto rows = rowsOf(db->get());
    if (!rows) {
        return std::unexpected{rows.error()};
    }
    std::vector<MapTable> out;
    std::ranges::for_each(*rows, [&](TableRow& row) { out.push_back(std::move(row.table)); });
    return out;
}

std::expected<FeatureSet, std::string> readGeoPackage(const std::filesystem::path& file, std::string_view table, const Area& area) {
    const auto db = opened(file);
    if (!db) {
        return std::unexpected{db.error()};
    }
    const auto rows = rowsOf(db->get());
    if (!rows) {
        return std::unexpected{rows.error()};
    }
    const auto row = std::ranges::find_if(*rows, [&](const TableRow& one) { return table.empty() || isSameName(one.table.name, table); });
    if (row == rows->end()) {
        return std::unexpected{"This layer is no longer in the file."};
    }
    return readTable(db->get(), *row, area);
}

std::expected<std::string, std::string> geoPackageOf(const std::vector<MapSheet>& sheets, const SystemText& system) {
    const auto failed = std::unexpected{std::string{"The map could not be made."}};
    sqlite3* made = nullptr;
    const int done = sqlite3_open_v2(":memory:", &made, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOMUTEX, nullptr);
    const Database db{made};
    if (done != SQLITE_OK || !run(db.get(), kFrame) || !run(db.get(), "BEGIN")) {
        return failed;
    }
    Query add{db.get(), "INSERT OR IGNORE INTO gpkg_spatial_ref_sys VALUES (?1, ?2, 'EPSG', ?2, ?3, NULL)"};
    add.bind(1, std::string_view{system.name});
    add.bind(2, std::int64_t{system.number});
    add.bind(3, std::string_view{system.wkt});
    add.next();
    std::vector<std::string> names;
    for (const auto& sheet : sheets) {
        // Names that begin so belong to the database itself.
        const bool reserved = std::ranges::any_of(std::initializer_list<std::string_view>{"gpkg_", "rtree_", "sqlite_"},
                                                  [&](std::string_view start) { return isSameName(sheet.name.substr(0, start.size()), start); });
        const auto name = freeName(reserved ? "map_" + sheet.name : sheet.name, std::numeric_limits<std::uint8_t>::max(),
                                   [&](const std::string& one) { return std::ranges::any_of(names, [&](const auto& other) { return isSameName(one, other); }); });
        names.push_back(name);
        if (!addTable(db.get(), name, sheet, system.number)) {
            return failed;
        }
    }
    if (add.isBroken() || !run(db.get(), "COMMIT")) {
        return failed;
    }
    sqlite3_int64 size = 0;
    const std::unique_ptr<unsigned char, decltype(&sqlite3_free)> bytes{sqlite3_serialize(db.get(), "main", &size, 0), &sqlite3_free};
    if (!bytes) {
        return failed;
    }
    return std::string{reinterpret_cast<const char*>(bytes.get()), static_cast<std::size_t>(size)};
}

} // namespace pongocad::io::geo
