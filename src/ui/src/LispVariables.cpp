#include "LispVariables.hpp"

#include "LispRecords.hpp"

#include "SpokenCommands.hpp"

#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Names.hpp>
#include <pongocad/io/dxf/AciColors.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <optional>
#include <utility>

namespace pongocad::ui {

namespace {

namespace model = core::model;
namespace commands = core::commands;
using core::snap::SnapSettings;
using lisp::Variable;

struct SnapBit {
    int bit;
    bool SnapSettings::* flag;
};
constexpr std::array kSnapBits{
    SnapBit{1, &SnapSettings::endpoint},       SnapBit{2, &SnapSettings::midpoint},      SnapBit{4, &SnapSettings::center},
    SnapBit{8, &SnapSettings::node},           SnapBit{16, &SnapSettings::quadrant},     SnapBit{32, &SnapSettings::intersection},
    SnapBit{64, &SnapSettings::insertion},     SnapBit{128, &SnapSettings::perpendicular}, SnapBit{256, &SnapSettings::tangent},
    SnapBit{512, &SnapSettings::nearest},      SnapBit{1024, &SnapSettings::geomCenter}, SnapBit{2048, &SnapSettings::apparentIntersection},
    SnapBit{4096, &SnapSettings::extension},   SnapBit{8192, &SnapSettings::parallel},
};
constexpr int kSnapOff = 16384;

std::optional<double> numberIn(const Variable& value) {
    if (const auto* whole = std::get_if<std::int32_t>(&value)) {
        return static_cast<double>(*whole);
    }
    const auto* real = std::get_if<double>(&value);
    return real != nullptr ? std::optional{*real} : std::nullopt;
}

Variable flag(bool on) { return std::int32_t{on ? 1 : 0}; }

std::string colorName(const model::ColorRgb& color) {
    if (color.byLayer) {
        return "BYLAYER";
    }
    return io::dxf::isAciColor(color) ? std::to_string(io::dxf::nearestAci(color)) : std::to_string(color.r) + ',' + std::to_string(color.g) + ',' + std::to_string(color.b);
}

/// A day counted from 4713 BC, with the time after the point.
double julian(const QDateTime& time) {
    constexpr double kDay = 86'400'000.0;
    return static_cast<double>(time.date().toJulianDay()) + static_cast<double>(time.time().msecsSinceStartOfDay()) / kDay;
}

} // namespace

int LispVariables::snapModes() const {
    const auto snap = canvas_.preferences().snap;
    int out = snap.osnapEnabled ? 0 : kSnapOff;
    for (const auto& one : kSnapBits) {
        out |= snap.*one.flag ? one.bit : 0;
    }
    return out;
}

void LispVariables::setSnapModes(int bits) {
    auto preferences = canvas_.preferences();
    preferences.snap.osnapEnabled = (bits & kSnapOff) == 0;
    for (const auto& one : kSnapBits) {
        preferences.snap.*one.flag = (bits & one.bit) != 0;
    }
    canvas_.setPreferences(preferences);
}

Variable LispVariables::get(const std::string& name) const {
    if (const auto kept = remembered_.find(name); kept != remembered_.end()) {
        return kept->second;
    }
    const auto& units = document_.units();
    const auto& tools = canvas_.toolSettings();
    const auto layerName = [&] {
        const auto* layer = document_.findLayer(document_.activeLayerId());
        return layer != nullptr ? layer->name : std::string{"0"};
    };
    const auto linetypeName = [&]() -> std::string {
        const auto id = document_.lineSettings().linetype;
        const auto* linetype = document_.findLinetype(id);
        return id.isByLayer() || linetype == nullptr ? "ByLayer" : linetype->name;
    };
    const auto place = [](const core::geometry::Vec2& p) { return lisp::Point{p.x, p.y, 0.0}; };
    const auto extents = [&](bool most) -> Variable {
        const auto box = document_.computeExtents(document_.currentSpace());
        constexpr double kNone = 1e20;
        return box.isValid() ? place(most ? box.max : box.min) : lisp::Point{most ? -kNone : kNone, most ? -kNone : kNone, 0.0};
    };
    const std::map<std::string, std::function<Variable()>, std::less<>> known{
        {"OSMODE", [&] { return snapModes(); }},
        {"ORTHOMODE", [&] { return flag(canvas_.preferences().ortho); }},
        {"GRIDMODE", [&] { return flag(canvas_.preferences().grid); }},
        {"SNAPMODE", [&] { return flag(canvas_.preferences().snap.gridSnapEnabled); }},
        {"PICKBOX", [&] { return canvas_.preferences().pickBox; }},
        {"APERTURE", [&] { return canvas_.preferences().snapAperture; }},
        {"PICKSTYLE", [&] { return flag(canvas_.selectsWholeGroups()); }},
        {"CLAYER", [&] { return layerName(); }},
        {"CECOLOR", [&] { return colorName(document_.activeColor()); }},
        {"CELTYPE", [&] { return linetypeName(); }},
        {"CELWEIGHT", [&] { return document_.lineSettings().lineweight.hundredths; }},
        {"LTSCALE", [&] { return document_.lineSettings().linetypeScale; }},
        {"CELTSCALE", [] { return 1.0; }},
        {"LUNITS", [&] { return static_cast<int>(units.length); }},
        {"LUPREC", [&] { return units.lengthPrecision; }},
        {"AUNITS", [&] { return static_cast<int>(units.angle); }},
        {"AUPREC", [&] { return units.anglePrecision; }},
        {"ANGBASE", [&] { return units.zeroDirection * core::geometry::kPi / 180.0; }},
        {"ANGDIR", [&] { return flag(units.clockwise); }},
        {"INSUNITS", [&] { return units.insertUnit; }},
        {"MEASUREMENT", [] { return 1; }},
        {"PDMODE", [&] { return document_.pointStyle().mode; }},
        {"PDSIZE", [&] { return document_.pointStyle().size; }},
        {"TEXTSIZE", [&] { return tools.textHeight; }},
        {"TEXTSTYLE", [&] { return document_.currentTextStyle().name; }},
        {"DIMSTYLE", [&] { return document_.currentDimensionStyle().name; }},
        {"DIMSCALE", [&] { return document_.currentDimensionStyle().scale; }},
        {"DIMTXT", [&] { return document_.currentDimensionStyle().textHeight; }},
        {"DIMASZ", [&] { return document_.currentDimensionStyle().arrowSize; }},
        {"DIMLFAC", [&] { return document_.currentDimensionStyle().lengthFactor; }},
        {"DIMDEC", [&] { return document_.currentDimensionStyle().decimals; }},
        {"CANNOSCALEVALUE", [&] { return document_.annotation().scale; }},
        {"FILLETRAD", [&] { return tools.filletRadius; }},
        {"CHAMFERA", [&] { return tools.chamferFirstDistance; }},
        {"CHAMFERB", [&] { return tools.chamferSecondDistance; }},
        {"OFFSETDIST", [&] { return tools.offsetDistance; }},
        {"CIRCLERAD", [&] { return tools.circleRadius; }},
        {"PLINEWID", [&] { return tools.polylineWidth; }},
        {"POLYSIDES", [&] { return tools.polygonSides; }},
        {"INSNAME", [&] { return tools.insertBlock; }},
        {"LASTPOINT", [&] { return lastPoint_; }},
        {"VIEWCTR", [&] { return place(document_.ucs().fromWorld(canvas_.shownArea().center)); }},
        {"VIEWSIZE", [&] { return canvas_.shownArea().height; }},
        {"SCREENSIZE", [&] { return lisp::Point{static_cast<double>(canvas_.width()), static_cast<double>(canvas_.height()), 0.0}; }},
        {"EXTMIN", [&] { return extents(false); }},
        {"EXTMAX", [&] { return extents(true); }},
        {"TILEMODE", [&] { return flag(document_.currentSpace().isModel()); }},
        {"CTAB", [&] {
            const auto* layout = document_.findLayout(document_.currentSpace());
            return layout != nullptr ? layout->name : std::string{"Model"};
        }},
        {"WORLDUCS", [&] { return flag(document_.ucs() == model::Ucs{}); }},
        {"UCSORG", [&] { return place(document_.ucs().toWorld({})); }},
        {"UCSXDIR", [&] {
            const auto along = document_.ucs().toWorld({1.0, 0.0}) - document_.ucs().toWorld({});
            return place(along);
        }},
        {"UCSYDIR", [&] {
            const auto along = document_.ucs().toWorld({0.0, 1.0}) - document_.ucs().toWorld({});
            return place(along);
        }},
        {"DWGNAME", [&] { return name_.toStdString(); }},
        {"DWGPREFIX", [&] { return path_.isEmpty() ? std::string{} : (QDir::toNativeSeparators(QFileInfo{path_}.absolutePath()) + QDir::separator()).toStdString(); }},
        {"DWGTITLED", [&] { return flag(!path_.isEmpty()); }},
        {"DBMOD", [&] { return flag(undo_.canUndo()); }},
        {"CMDACTIVE", [&] { return flag(canvas_.activeDrawTool() != ActiveDrawTool::None); }},
        {"DATE", [] { return julian(QDateTime::currentDateTime()); }},
        {"CDATE", [] { return QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd.HHmmsszzz")).toDouble(); }},
        {"MILLISECS", [] { return static_cast<int>(QTime::currentTime().msecsSinceStartOfDay()); }},
        {"ACADVER", [] { return std::string{"24.3"}; }}, // what programs compare: the language is of that time
        {"PRODUCT", [] { return std::string{"PongoCAD"}; }},
        {"PLATFORM", [] { return std::string{"PongoCAD"}; }},
        {"TEMPPREFIX", [] { return (QDir::toNativeSeparators(QDir::tempPath()) + QDir::separator()).toStdString(); }},
    };
    const auto found = known.find(name);
    return found != known.end() ? found->second() : Variable{};
}

bool LispVariables::set(const std::string& name, const Variable& value) {
    if (const auto kept = remembered_.find(name); kept != remembered_.end()) {
        const auto number = numberIn(value);
        if (std::holds_alternative<std::string>(kept->second) != std::holds_alternative<std::string>(value) || (!number && !std::holds_alternative<std::string>(value))) {
            return false;
        }
        if (std::holds_alternative<std::int32_t>(kept->second)) {
            kept->second = static_cast<std::int32_t>(std::clamp(*number, -32768.0, 32767.0));
        } else if (number) {
            kept->second = *number;
        } else {
            kept->second = value;
        }
        return true;
    }
    if (const auto* point = std::get_if<lisp::Point>(&value)) {
        lastPoint_ = name == "LASTPOINT" ? *point : lastPoint_;
        return name == "LASTPOINT";
    }
    const auto run = [&](std::unique_ptr<commands::Command> command) {
        undo_.executeAndPush(std::move(command), document_);
        return true;
    };
    if (const auto* text = std::get_if<std::string>(&value)) {
        if (name == "CLAYER") {
            const auto* layer = layerNamed(document_, *text);
            return layer != nullptr && !layer->frozen && (layer->id == document_.activeLayerId() || run(std::make_unique<commands::SetActiveLayerCommand>(layer->id)));
        }
        if (name == "CECOLOR") {
            const auto color = colorNamed(*text);
            return color && run(std::make_unique<commands::SetActiveColorCommand>(*color));
        }
        if (name == "CELTYPE") {
            const auto id = linetypeNamed(document_, *text);
            auto settings = document_.lineSettings();
            settings.linetype = id.value_or(settings.linetype);
            return id && run(std::make_unique<commands::SetLineSettingsCommand>(settings));
        }
        if (name == "TEXTSTYLE" || name == "DIMSTYLE") {
            const auto choose = [&](auto styles, auto make) {
                const auto at = std::ranges::find_if(styles.styles, [&](const auto& style) { return model::sameName(style.name, *text); });
                if (at == styles.styles.end()) {
                    return false;
                }
                styles.current = static_cast<std::size_t>(at - styles.styles.begin());
                return run(make(std::move(styles)));
            };
            return name == "TEXTSTYLE"
                ? choose(document_.textStyles(), [](auto styles) { return std::make_unique<commands::SetTextStylesCommand>(std::move(styles)); })
                : choose(document_.dimensionStyles(), [](auto styles) { return std::make_unique<commands::SetDimensionStylesCommand>(std::move(styles)); });
        }
        return false;
    }
    const auto given = numberIn(value);
    if (!given || !std::isfinite(*given)) {
        return false;
    }
    const double number = *given;
    const int whole = static_cast<int>(std::clamp(number, -1e9, 1e9));
    auto& tools = canvas_.toolSettings();
    if (name == "OSMODE") {
        setSnapModes(whole);
        return true;
    }
    for (const auto& [its, of] : {std::pair{"TEXTSIZE", &tools::ToolSettings::textHeight}, std::pair{"FILLETRAD", &tools::ToolSettings::filletRadius},
                                 std::pair{"CHAMFERA", &tools::ToolSettings::chamferFirstDistance}, std::pair{"CHAMFERB", &tools::ToolSettings::chamferSecondDistance},
                                 std::pair{"OFFSETDIST", &tools::ToolSettings::offsetDistance}, std::pair{"CIRCLERAD", &tools::ToolSettings::circleRadius},
                                 std::pair{"PLINEWID", &tools::ToolSettings::polylineWidth}}) {
        if (name == its) {
            const bool good = number > 0.0 || (number == 0.0 && name != "TEXTSIZE");
            tools.*of = good ? number : tools.*of;
            return good;
        }
    }
    if (name == "ORTHOMODE" || name == "GRIDMODE" || name == "SNAPMODE" || name == "PICKBOX" || name == "APERTURE") {
        auto preferences = canvas_.preferences();
        const bool on = whole != 0;
        if (name == "ORTHOMODE") {
            preferences.ortho = on;
        } else if (name == "GRIDMODE") {
            preferences.grid = on;
        } else if (name == "SNAPMODE") {
            preferences.snap.gridSnapEnabled = on;
        } else {
            (name == "PICKBOX" ? preferences.pickBox : preferences.snapAperture) = whole;
        }
        canvas_.setPreferences(preferences.clamped());
        return true;
    }
    if (name == "PICKSTYLE") {
        canvas_.setSelectsWholeGroups((whole & 1) != 0);
        return true;
    }
    if (name == "LTSCALE" || name == "CELWEIGHT") {
        auto settings = document_.lineSettings();
        if (name == "LTSCALE") {
            settings.linetypeScale = number;
        } else {
            settings.lineweight = model::Lineweight{whole};
        }
        const bool good = name == "LTSCALE" ? number > 0.0 : whole == model::Lineweight::kByLayer || whole == model::Lineweight::kDefault || std::ranges::contains(model::kLineweights, whole);
        return good && run(std::make_unique<commands::SetLineSettingsCommand>(settings));
    }
    if (name == "PDMODE" || name == "PDSIZE") {
        auto style = document_.pointStyle();
        if (name == "PDSIZE") {
            style.size = number;
        } else if (whole < 0 || whole > 100 || whole % 32 > 4) {
            return false;
        } else {
            style.mode = whole;
        }
        return run(std::make_unique<commands::SetPointStyleCommand>(style));
    }
    if (name == "LUNITS" || name == "LUPREC" || name == "AUNITS" || name == "AUPREC" || name == "INSUNITS" || name == "ANGDIR" || name == "ANGBASE") {
        auto units = document_.units();
        if (name == "LUNITS") {
            units.length = static_cast<model::LengthFormat>(whole);
        } else if (name == "LUPREC") {
            units.lengthPrecision = whole;
        } else if (name == "AUNITS") {
            units.angle = static_cast<model::AngleFormat>(whole);
        } else if (name == "AUPREC") {
            units.anglePrecision = whole;
        } else if (name == "INSUNITS") {
            units.insertUnit = whole;
        } else if (name == "ANGDIR") {
            units.clockwise = whole != 0;
        } else {
            units.zeroDirection = number * 180.0 / core::geometry::kPi;
        }
        return units.isValid() && run(std::make_unique<commands::SetUnitsCommand>(units));
    }
    return false;
}

} // namespace pongocad::ui
