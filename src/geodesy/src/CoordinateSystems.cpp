#include <pongocad/geodesy/CoordinateSystems.hpp>

#include <proj.h>

#include <algorithm>
#include <cmath>
#include <tuple>
#include <utility>

namespace pongocad::geodesy {

namespace {

struct Release {
    void operator()(PJ_CONTEXT* context) const noexcept { proj_context_destroy(context); }
    void operator()(PJ* object) const noexcept { proj_destroy(object); }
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
    // Rather no way than one that forgets the difference between the datums, which is about a hundred metres.
    const char* const options[] = {"ALLOW_BALLPARK=NO", nullptr};
    const Object found{proj_create_crs_to_crs_from_pj(context.get(), source.get(), target.get(), nullptr, options)};
    Object way{found ? proj_normalize_for_visualization(context.get(), found.get()) : nullptr}; // Polish systems have X to the north
    if (!way) {
        return std::nullopt;
    }
    return Conversion{std::make_unique<Parts>(Parts{std::move(context), std::move(way), metresPerUnit / sourceUnit, targetUnit / metresPerUnit})};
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
