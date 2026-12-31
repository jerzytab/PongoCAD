#include <pongocad/geodesy/CoordinateSystems.hpp>

#include <proj.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <tuple>
#include <utility>

namespace pongocad::geodesy {

namespace {

struct Release {
    void operator()(PJ_CONTEXT* context) const noexcept { proj_context_destroy(context); }
    void operator()(PJ* object) const noexcept { proj_destroy(object); }
    void operator()(PJ_OBJ_LIST* list) const noexcept { proj_list_destroy(list); }
    void operator()(int* numbers) const noexcept { proj_int_list_destroy(numbers); }
    void operator()(PROJ_CRS_INFO** list) const noexcept { proj_crs_info_list_destroy(list); }
};
using Context = std::unique_ptr<PJ_CONTEXT, Release>;
using Object = std::unique_ptr<PJ, Release>;

Context makeContext() {
    Context context{proj_context_create()};
    proj_log_level(context.get(), PJ_LOG_NONE); // errors are told by the results
    return context;
}

std::string text(const char* value) {
    return value != nullptr ? value : "";
}

/// Metres in the unit of the axes; 0 when it is not on a plane.
double metresPerUnitOf(PJ_CONTEXT* context, const PJ* system) {
    const Object axes{proj_crs_get_coordinate_system(context, system)};
    double factor = 0.0;
    if (!axes || proj_cs_get_type(context, axes.get()) != PJ_CS_TYPE_CARTESIAN
        || !proj_cs_get_axis_info(context, axes.get(), 0, nullptr, nullptr, nullptr, &factor, nullptr, nullptr, nullptr)) {
        return 0.0;
    }
    return factor;
}

/// Only what names or describes a system: PROJ would also take instructions that open files.
Object systemIn(PJ_CONTEXT* context, std::string_view description) {
    const auto from = description.find_first_not_of(" \t\r\n\xef\xbb\xbf");
    description = from == std::string_view::npos ? std::string_view{} : description.substr(from);
    constexpr std::array<std::string_view, 9> kBeginnings{"EPSG:", "OGC:", "ESRI:", "PROJCS[", "GEOGCS[", "PROJCRS[", "GEOGCRS[", "COMPD_CS[", "COMPOUNDCRS["};
    constexpr std::size_t kLongest = 100'000;
    const bool known = std::ranges::any_of(kBeginnings, [&](std::string_view one) { return description.starts_with(one); });
    if (!known || description.size() > kLongest) {
        return nullptr;
    }
    Object system{proj_create(context, std::string{description}.c_str())};
    if (system && proj_get_type(system.get()) == PJ_TYPE_COMPOUND_CRS) { // with heights
        system.reset(proj_crs_get_sub_crs(context, system.get(), 0));
    }
    return system;
}

/// Whether its coordinates are degrees.
bool isGeographic(const PJ* system) {
    const auto type = proj_get_type(system);
    return type == PJ_TYPE_GEOGRAPHIC_2D_CRS || type == PJ_TYPE_GEOGRAPHIC_3D_CRS;
}

/// Rather no way than one that forgets the difference between the datums, which is about a hundred metres.
Object wayBetween(PJ_CONTEXT* context, const PJ* source, const PJ* target) {
    const char* const options[] = {"ALLOW_BALLPARK=NO", nullptr};
    const Object found{proj_create_crs_to_crs_from_pj(context, source, target, nullptr, options)};
    return Object{found ? proj_normalize_for_visualization(context, found.get()) : nullptr}; // Polish systems have X to the north
}

/// Whether both have the same coordinates in the middle of where `known` is used. Programs name the same datum in
/// several ways, so names tell little.
bool isSameMap(PJ_CONTEXT* context, const PJ* known, const PJ* other) {
    double west = 0.0;
    double south = 0.0;
    double east = 0.0;
    double north = 0.0;
    const Object globe{proj_crs_get_geodetic_crs(context, known)};
    if (!globe || !proj_get_area_of_use(context, known, &west, &south, &east, &north, nullptr)) {
        return false;
    }
    const auto toMap = wayBetween(context, globe.get(), known);
    const auto across = wayBetween(context, known, other);
    if (!toMap || !across) {
        return false;
    }
    const auto here = proj_trans(toMap.get(), PJ_FWD, proj_coord((west + east) / 2.0, (south + north) / 2.0, 0.0, HUGE_VAL)).xy;
    const auto there = proj_trans(across.get(), PJ_FWD, proj_coord(here.x, here.y, 0.0, HUGE_VAL)).xy;
    constexpr double kSame = 0.001;
    return std::hypot(here.x - there.x, here.y - there.y) < kSame;
}

/// The Polish ones before the rest.
int placeOf(const SystemInfo& system) {
    return system.area.starts_with("Poland") ? 0 : 1;
}

} // namespace

std::vector<SystemInfo> projectedSystems() {
    const auto context = makeContext();
    const std::unique_ptr<PROJ_CRS_LIST_PARAMETERS, decltype(&proj_get_crs_list_parameters_destroy)> wanted{
        proj_get_crs_list_parameters_create(), &proj_get_crs_list_parameters_destroy
    };
    const PJ_TYPE type = PJ_TYPE_PROJECTED_CRS;
    wanted->types = &type;
    wanted->typesCount = 1;
    wanted->allow_deprecated = 0;
    int count = 0;
    const std::unique_ptr<PROJ_CRS_INFO*, Release> list{proj_get_crs_info_list_from_database(context.get(), "EPSG", wanted.get(), &count)};
    std::vector<SystemInfo> out;
    out.reserve(static_cast<std::size_t>(count));
    for (int i = 0; list && i < count; ++i) {
        const auto& one = *list.get()[i];
        out.push_back({"EPSG:" + text(one.code), text(one.name), text(one.area_name)});
    }
    std::ranges::sort(out, {}, [](const SystemInfo& s) { return std::tuple{placeOf(s), s.name, s.code}; });
    return out;
}

std::optional<SystemInfo> findSystem(std::string_view code) {
    const auto context = makeContext();
    const std::string wanted{code};
    const Object system{proj_create(context.get(), wanted.c_str())};
    if (!system || metresPerUnitOf(context.get(), system.get()) <= 0.0) {
        return std::nullopt;
    }
    const char* area = nullptr;
    proj_get_area_of_use(context.get(), system.get(), nullptr, nullptr, nullptr, nullptr, &area);
    return SystemInfo{wanted, text(proj_get_name(system.get())), text(area)};
}

std::optional<SystemInfo> describeSystem(std::string_view description) {
    const auto context = makeContext();
    const auto system = systemIn(context.get(), description);
    if (!system || (!isGeographic(system.get()) && metresPerUnitOf(context.get(), system.get()) <= 0.0)) {
        return std::nullopt;
    }
    if (isGeographic(system.get())) {
        return SystemInfo{{}, text(proj_get_name(system.get())), {}};
    }
    const auto codeOf = [&](const PJ* one) {
        const auto list = text(proj_get_id_auth_name(one, 0));
        return list == "EPSG" ? "EPSG:" + text(proj_get_id_code(one, 0)) : std::string{};
    };
    if (auto code = codeOf(system.get()); !code.empty()) {
        return findSystem(code);
    }
    int* sure = nullptr;
    const std::unique_ptr<PJ_OBJ_LIST, Release> alike{proj_identify(context.get(), system.get(), "EPSG", nullptr, &sure)};
    const std::unique_ptr<int, Release> sureOwner{sure};
    constexpr int kSureEnough = 70; // the same but for the name
    if (alike && proj_list_get_count(alike.get()) > 0 && sure != nullptr && sure[0] >= kSureEnough) {
        const Object first{proj_list_get(context.get(), alike.get(), 0)};
        if (auto found = findSystem(codeOf(first.get()))) {
            return found;
        }
    }
    for (const auto& one : projectedSystems()) {
        if (placeOf(one) != 0) {
            break;
        }
        const Object known{proj_create(context.get(), one.code.c_str())};
        if (known && isSameMap(context.get(), known.get(), system.get())) {
            return one;
        }
    }
    return SystemInfo{{}, text(proj_get_name(system.get())), {}};
}

std::optional<SystemWords> wordsOf(std::string_view code) {
    const auto context = makeContext();
    const Object system{proj_create(context.get(), std::string{code}.c_str())};
    if (!system) {
        return std::nullopt;
    }
    constexpr std::array<const char*, 2> kInOneLine{"MULTILINE=NO", nullptr};
    const auto in = [&](PJ_WKT_TYPE dialect) { return text(proj_as_wkt(context.get(), system.get(), dialect, kInOneLine.data())); };
    SystemWords out{text(proj_get_name(system.get())), in(PJ_WKT1_GDAL), in(PJ_WKT1_ESRI)};
    return out.wkt.empty() || out.esri.empty() ? std::nullopt : std::optional{std::move(out)};
}

bool isUsedAt(std::string_view code, double metresPerUnit, const core::geometry::Vec2& point) {
    const auto context = makeContext();
    const Object system{proj_create(context.get(), std::string{code}.c_str())};
    double west = 0.0;
    double south = 0.0;
    double east = 0.0;
    double north = 0.0;
    if (!system || !proj_get_area_of_use(context.get(), system.get(), &west, &south, &east, &north, nullptr) || west <= -1000.0) {
        return true;
    }
    const double unit = metresPerUnitOf(context.get(), system.get());
    const Object globe{proj_crs_get_geodetic_crs(context.get(), system.get())};
    const Object found{globe ? proj_create_crs_to_crs_from_pj(context.get(), system.get(), globe.get(), nullptr, nullptr) : nullptr};
    const Object way{found ? proj_normalize_for_visualization(context.get(), found.get()) : nullptr};
    if (!way || unit <= 0.0) {
        return true;
    }
    const double factor = metresPerUnit / unit;
    const auto degrees = proj_trans(way.get(), PJ_FWD, proj_coord(point.x * factor, point.y * factor, 0.0, HUGE_VAL)).lp;
    constexpr double kNear = 0.5; // a site at the border of a zone is still in it
    const bool acrossDateLine = west > east;
    const bool within = acrossDateLine ? degrees.lam >= west - kNear || degrees.lam <= east + kNear
                                       : degrees.lam >= west - kNear && degrees.lam <= east + kNear;
    return std::isfinite(degrees.lam) && within && degrees.phi >= south - kNear && degrees.phi <= north + kNear;
}

bool isNorthFirst(std::string_view code, bool byStandard, const core::geometry::Vec2& first) {
    const auto context = makeContext();
    const auto system = systemIn(context.get(), code);
    if (!system) {
        return false;
    }
    if (!isGeographic(system.get())) {
        const bool written = isUsedAt(code, 1.0, first);
        if (written != isUsedAt(code, 1.0, {first.y, first.x})) {
            return !written;
        }
    } else if (std::abs(first.x) > 90.0) {
        return false; // no latitude
    }
    return byStandard && hasNorthFirst(code);
}

bool hasNorthFirst(std::string_view code) {
    const auto context = makeContext();
    const auto system = systemIn(context.get(), code);
    const Object axes{system ? proj_crs_get_coordinate_system(context.get(), system.get()) : nullptr};
    const char* direction = nullptr;
    const bool told = axes && proj_cs_get_axis_info(context.get(), axes.get(), 0, nullptr, nullptr, &direction, nullptr, nullptr, nullptr, nullptr);
    return told && text(direction) == "north";
}

struct Conversion::Parts {
    Context context;
    Object way;
    double before; ///< from units of the drawing to those of the first system
    double after;
};

Conversion::Conversion(std::unique_ptr<Parts> parts) noexcept : parts_{std::move(parts)} {}
Conversion::Conversion(Conversion&&) noexcept = default;
Conversion& Conversion::operator=(Conversion&&) noexcept = default;
Conversion::~Conversion() = default;

std::optional<Conversion> Conversion::between(std::string_view from, std::string_view to, double metresPerUnit) {
    auto context = makeContext();
    const Object source{proj_create(context.get(), std::string{from}.c_str())};
    const Object target{proj_create(context.get(), std::string{to}.c_str())};
    if (!source || !target || !(metresPerUnit > 0.0)) {
        return std::nullopt;
    }
    const double sourceUnit = metresPerUnitOf(context.get(), source.get());
    const double targetUnit = metresPerUnitOf(context.get(), target.get());
    if (sourceUnit <= 0.0 || targetUnit <= 0.0) {
        return std::nullopt;
    }
    auto way = wayBetween(context.get(), source.get(), target.get());
    if (!way) {
        return std::nullopt;
    }
    return Conversion{std::make_unique<Parts>(Parts{std::move(context), std::move(way), metresPerUnit / sourceUnit, targetUnit / metresPerUnit})};
}

std::optional<Conversion> Conversion::fromFile(std::string_view description, std::string_view to, double metresPerUnit) {
    auto context = makeContext();
    const auto source = systemIn(context.get(), description);
    const auto target = systemIn(context.get(), to);
    const double targetUnit = target ? metresPerUnitOf(context.get(), target.get()) : 0.0;
    if (!source || targetUnit <= 0.0 || !(metresPerUnit > 0.0)) {
        return std::nullopt;
    }
    auto way = wayBetween(context.get(), source.get(), target.get());
    if (!way) {
        return std::nullopt;
    }
    return Conversion{std::make_unique<Parts>(Parts{std::move(context), std::move(way), 1.0, targetUnit / metresPerUnit})};
}

std::optional<core::geometry::Vec2> Conversion::back(const core::geometry::Vec2& point) const {
    proj_errno_reset(parts_->way.get());
    const auto out = proj_trans(parts_->way.get(), PJ_INV, proj_coord(point.x / parts_->after, point.y / parts_->after, 0.0, HUGE_VAL));
    if (!std::isfinite(out.xy.x) || !std::isfinite(out.xy.y) || proj_errno(parts_->way.get()) != 0) {
        return std::nullopt;
    }
    return core::geometry::Vec2{out.xy.x / parts_->before, out.xy.y / parts_->before};
}

std::optional<core::geometry::Vec2> Conversion::operator()(const core::geometry::Vec2& point) const {
    proj_errno_reset(parts_->way.get());
    const auto out = proj_trans(parts_->way.get(), PJ_FWD, proj_coord(point.x * parts_->before, point.y * parts_->before, 0.0, HUGE_VAL));
    if (!std::isfinite(out.xy.x) || !std::isfinite(out.xy.y) || proj_errno(parts_->way.get()) != 0) {
        return std::nullopt;
    }
    return core::geometry::Vec2{out.xy.x * parts_->after, out.xy.y * parts_->after};
}

std::optional<double> Conversion::accuracy() const {
    const Object used{proj_trans_get_last_used_operation(parts_->way.get())};
    const double metres = proj_coordoperation_get_accuracy(parts_->context.get(), used ? used.get() : parts_->way.get());
    return metres >= 0.0 ? std::optional{metres} : std::nullopt;
}

} // namespace pongocad::geodesy
