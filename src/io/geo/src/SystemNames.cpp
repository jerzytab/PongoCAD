#include "SystemNames.hpp"

namespace pongocad::io::geo {

std::string systemNamed(std::string_view name) {
    if (name.contains("CRS84")) {
        return "OGC:CRS84";
    }
    constexpr std::string_view kList{"EPSG"};
    auto at = name.find(kList);
    at = at == std::string_view::npos ? name.find("epsg") : at;
    if (at == std::string_view::npos) {
        return std::string{name};
    }
    auto number = name.substr(at + kList.size());
    number = number.substr(0, number.find(',')); // the system of heights may follow
    number = number.substr(number.find_last_of(":/#") + 1);
    const bool isNumber = !number.empty() && number.find_first_not_of("0123456789") == std::string_view::npos;
    return isNumber ? "EPSG:" + std::string{number} : std::string{name};
}

bool isByStandard(std::string_view name) noexcept {
    return name.starts_with("urn:") || name.contains("/def/crs/");
}

} // namespace pongocad::io::geo
