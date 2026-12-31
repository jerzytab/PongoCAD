// libdxfrw adapter. This is the only file that includes libdxfrw; the rest of
// PongoCAD sees IDxfReader / IDxfWriter (see DxfFactory.hpp).

#include "DxfAnnotations.hpp"
#include "DxfDynamicBlocks.hpp"
#include "DxfAttributes.hpp"
#include "DxfLayerStates.hpp"
#include "DxfObjectData.hpp"
#include "DxfViewLayers.hpp"
#include "DxfWidths.hpp"
#include "DxfWipeouts.hpp"
#include "DxfLineMarks.hpp"
#include "DxfLeaderStyles.hpp"
#include "DxfMultileaders.hpp"
#include "DxfMultilines.hpp"
#include "DxfPdfUnderlays.hpp"
#include "DxfForDwg.hpp"
#include "DxfFromDwg.hpp"
#include "DxfGroups.hpp"
#include "DxfHyperlinks.hpp"
#include "DxfImages.hpp"
#include "DxfReferences.hpp"
#include "DxfRoundDimensions.hpp"
#include "DxfDimensionBreaks.hpp"
#include "DxfRegions.hpp"
#include "DxfTables.hpp"
#include "DxfUcs.hpp"
#include "DxfUnknown.hpp"
#include "WholeNumber.hpp"

#include <pongocad/io/dxf/AciColors.hpp>
#include <pongocad/io/dxf/DxfFactory.hpp>
#include <pongocad/io/dxf/DxfText.hpp>
#include <pongocad/io/dxf/ReferencePath.hpp>

#include <pongocad/core/geometry/Dimension.hpp>
#include <pongocad/core/geometry/Ellipse.hpp>
#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Outline.hpp>
#include <pongocad/core/geometry/Leader.hpp>
#include <pongocad/core/geometry/Table.hpp>
#include <pongocad/core/geometry/Primitives.hpp>
#include <pongocad/core/geometry/Spline.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/DimensionBreaks.hpp>
#include <pongocad/core/model/Fields.hpp>
#include <pongocad/core/model/SlopeStrokes.hpp>
#include <pongocad/core/model/HatchBoundary.hpp>
#include <pongocad/core/model/ObjectOutline.hpp>
#include <pongocad/core/model/References.hpp>
#include <pongocad/core/geometry/Text.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/core/geometry/WidePolyline.hpp>

#include <pongocad/core/text/Language.hpp>

#include <drw_interface.h>
#include <intern/drw_textcodec.h>
#include <libdxfrw.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <bit>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <variant>
#include <vector>

namespace pongocad::io::dxf {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

// ---------------------------------------------------------------------------
// Files. libdxfrw opens paths through `const char*`, which on Windows cannot
// name folders with characters outside the ANSI code page, so it only ever
// sees an ASCII-named file in the temp folder.
// ---------------------------------------------------------------------------

std::filesystem::path scratchPath() {
    static std::atomic<unsigned> counter{0};
    const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
    return std::filesystem::temp_directory_path()
        / ("pongocad-dxf-" + std::to_string(stamp) + "-" + std::to_string(counter++) + ".dxf");
}

/// libdxfrw puts any number from the file into its enums, and reading such an enum is undefined.
template <typename Enum>
std::underlying_type_t<Enum> numberIn(const Enum& value) noexcept {
    return std::bit_cast<std::underlying_type_t<Enum>>(value);
}

bool inModelSpace(const DRW_Entity& e) noexcept {
    return numberIn(e.space) == DRW::ModelSpace;
}

/// Deletes the scratch file however the function using it returns.
class ScratchFile {
public:
    ScratchFile() : path_{scratchPath()} {}
    ScratchFile(const ScratchFile&) = delete;
    ScratchFile& operator=(const ScratchFile&) = delete;
    ScratchFile(ScratchFile&&) = delete;
    ScratchFile& operator=(ScratchFile&&) = delete;
    ~ScratchFile() {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }
    [[nodiscard]] std::string narrow() const { return path_.string(); }

private:
    std::filesystem::path path_;
};

using core::text::shown;

std::unexpected<DxfError> fail(std::string message) {
    return std::unexpected{DxfError{std::move(message)}};
}

std::string utf8(const std::filesystem::path& path) {
    const auto text = path.u8string();
    return std::string{text.begin(), text.end()};
}

// ---------------------------------------------------------------------------
// Colours
// ---------------------------------------------------------------------------

model::ColorRgb fromTrueColor(int color24) {
    return model::ColorRgb{
        static_cast<std::uint8_t>((color24 >> 16) & 0xff),
        static_cast<std::uint8_t>((color24 >> 8) & 0xff),
        static_cast<std::uint8_t>(color24 & 0xff),
    };
}

int toTrueColor(const model::ColorRgb& c) {
    return (int{c.r} << 16) | (int{c.g} << 8) | int{c.b};
}

/// True colour wins over ACI, where 0 is ByBlock and 256 ByLayer.
model::ColorRgb entityColor(const DRW_Entity& e) {
    if (e.color24 >= 0) {
        return fromTrueColor(e.color24);
    }
    if (e.color == DRW::ColorByBlock) {
        return model::ColorRgb::fromByBlock();
    }
    if (e.color < 0 || e.color >= 256) {
        return model::ColorRgb::fromByLayer();
    }
    return aciToRgb(e.color);
}

// ---------------------------------------------------------------------------
// Line style
// ---------------------------------------------------------------------------

/// "BYLAYER", "ByLayer"...: DXF names do not depend on case.
bool sameName(std::string_view a, std::string_view b) {
    const auto upper = [](char c) { return c >= 'a' && c <= 'z' ? static_cast<char>(c - 'a' + 'A') : c; };
    return std::ranges::equal(a, b, {}, upper, upper);
}

model::Lineweight fromDxfWeight(DRW_LW_Conv::lineWidth weight) {
    const int value = DRW_LW_Conv::lineWidth2dxfInt(weight);
    // ByBlock (-2) outside a block: nothing overrides the default.
    return value == -2 ? model::Lineweight::standard() : model::Lineweight{value};
}

// ---------------------------------------------------------------------------
// Reading
// ---------------------------------------------------------------------------

/// Names of gradients in group 470, by geometry::GradientShape. With INV in
/// front the colours change places.
constexpr std::array<std::string_view, 5> kGradientNames{"LINEAR", "CYLINDER", "SPHERICAL", "HEMISPHERICAL", "CURVED"};

/// Groups 450 to 470 of a HATCH.
struct RawGradient {
    bool present{false};
    double angle{0.0}; ///< radians
    double shift{0.0};
    double tint{0.0};
    bool oneColor{false};
    std::vector<geo::Rgb> colors{};
    std::string name{};

    void read(std::string_view code, std::string_view value, double number) {
        if (code == "450") {
            present = number != 0.0;
        } else if (code == "460") {
            angle = number;
        } else if (code == "461") {
            shift = number;
        } else if (code == "452") {
            oneColor = number != 0.0;
        } else if (code == "462") {
            tint = number;
        } else if (code == "463") {
            colors.emplace_back(); // 63 and 421 follow
        } else if (code == "63" && !colors.empty()) {
            const auto rgb = aciToRgb(wholeOf<int>(number));
            colors.back() = {rgb.r, rgb.g, rgb.b};
        } else if (code == "421" && !colors.empty()) {
            const auto rgb = wholeOf<std::uint32_t>(number);
            colors.back() = {static_cast<std::uint8_t>(rgb >> 16U), static_cast<std::uint8_t>(rgb >> 8U),
                             static_cast<std::uint8_t>(rgb)};
        } else if (code == "470") {
            name = value;
        }
    }

    [[nodiscard]] std::optional<geo::HatchGradient> gradient() const {
        if (!present || colors.empty()) {
            return std::nullopt;
        }
        geo::HatchGradient out;
        out.first = colors.front();
        if (colors.size() > 1) {
            out.second = colors[1];
        } else if (oneColor) {
            // From black at 0 to white at 1.
            const double part = std::clamp(tint, 0.0, 1.0);
            const auto level = static_cast<std::uint8_t>(std::lround(255.0 * part));
            out.second = {level, level, level};
        }
        out.centered = shift < 0.5;
        std::string_view shape = name;
        if (shape.starts_with("INV")) {
            shape.remove_prefix(3);
            std::swap(out.first, out.second);
        }
        // An unknown one is shown as linear.
        if (const auto known = std::ranges::find(kGradientNames, shape); known != kGradientNames.end()) {
            out.shape = static_cast<geo::GradientShape>(known - kGradientNames.begin());
        }
        return out;
    }
};

/// The parts of a HATCH that libdxfrw does not read.
struct RawHatch {
    std::vector<geo::HatchLine> lines;
    std::vector<geo::Spline> splines;
    RawGradient gradient{};
};

/// In the data we add to a dimension or hatch that follows what it is on.
constexpr std::string_view kLinkedMark = "LINKED";
/// The same for a hatch that does not simply lie under everything else.
constexpr std::string_view kOrderedMark = "ORDERED";
/// On a LEADER that is one more line of the one before it.
constexpr std::string_view kBranchMark = "BRANCH";

/// The group of a dimension style with its length factor (DIMLFAC).
constexpr int kLengthFactor = 144;

bool isMarked(const DRW_Entity& e, std::string_view mark) {
    bool ours = false;
    for (const auto& item : e.extData) {
        if (item->type() == DRW_Variant::STRING) {
            ours = item->code() == 1001 ? isOurApplication(*item->content.s) : ours;
            if (ours && item->code() == 1000 && *item->content.s == mark) {
                return true;
            }
        }
    }
    return false;
}

/// The length factor a dimension has instead of that of its style. A negative
/// one counts only on sheets: this is how AutoCAD measures the model through a view.
std::optional<double> ownLengthFactor(const DRW_Entity& e) {
    bool acad = false;
    bool style = false;
    bool next = false;
    for (const auto& item : e.extData) {
        if (item->type() == DRW_Variant::STRING) {
            if (item->code() == 1001) {
                acad = *item->content.s == "ACAD";
                style = false;
            } else if (acad && item->code() == 1000) {
                style = *item->content.s == "DSTYLE";
            }
        } else if (style && next && item->type() == DRW_Variant::DOUBLE) {
            return item->content.d;
        }
        next = item->type() == DRW_Variant::INTEGER && item->content.i == kLengthFactor;
    }
    return std::nullopt;
}

/// Whether the text is at one end of the dimension line though the style has it
/// in the middle: AutoCAD puts it there by DIMJUST.
bool ownTextPlace(const DRW_Entity& e) {
    constexpr int kTextPlace = 280;
    bool style = false;
    bool next = false;
    for (const auto& item : e.extData) {
        if (item->type() == DRW_Variant::STRING) {
            style = item->code() == 1001 ? false : style || *item->content.s == "DSTYLE";
        } else if (style && next && item->type() == DRW_Variant::INTEGER) {
            return item->content.i == 1 || item->content.i == 2;
        }
        next = !next && item->type() == DRW_Variant::INTEGER && item->content.i == kTextPlace;
    }
    return false;
}

/// The block of the layout used last; its objects are among the entities.
constexpr std::string_view kPaperSpace = "*Paper_Space";

/// What libdxfrw leaves out of a VIEWPORT.
struct RawViewport {
    double viewHeight{0.0};
    geo::Vec2 target{};
    geo::Vec2 direction{}; ///< x and y; zero when seen from above
    double twist{0.0};
    std::vector<std::uint64_t> frozenLayers; ///< handles
    bool flagsSeen{false}; ///< group 90, which ends the list of layers
    std::uint64_t clip{0}; ///< handle of the object with its outline
};

struct RawLayout {
    std::string name;
    std::string block; ///< handle of the block record with its objects
    int order{0};
    double width{0.0}; ///< as the printer feeds it; millimetres
    double height{0.0};
    std::array<double, 4> margins{}; ///< left, bottom, right, top of that
    int quarterTurns{0};
    bool inches{false};
    bool monochrome{false};
};

struct RawBlockRecord {
    std::string handle;
    std::string name;
    model::BlockTraits traits{}; ///< without the description
};

/// "^J" stands for a new line and "^ " for "^".
std::string blockDescriptionOf(std::string_view raw) {
    std::string out;
    for (std::size_t i = 0; i < raw.size(); ++i) {
        const char next = raw[i] == '^' && i + 1 < raw.size() ? raw[i + 1] : '\0';
        if (next == 'J' || next == 'M' || next == ' ') {
            out += next == ' ' ? "^" : next == 'J' ? "\n" : "";
            ++i;
        } else {
            out += raw[i];
        }
    }
    return out;
}

std::string rawBlockDescription(std::string_view text) {
    std::string out;
    for (const char c : text) {
        out += c == '\n' ? "^J" : c == '^' ? "^ " : c == '\r' ? "" : std::string(1, c);
    }
    return out;
}

struct RawFile {
    std::vector<RawHatch> hatches; ///< in file order
    std::vector<Multileader> multileaders;
    std::vector<geo::Region> regions;
    std::vector<geo::Hatch> wipeouts;
    RawMultilines multilines;
    std::vector<RawPdfUnderlay> underlays;
    RoundDimensions rounds;
    std::unordered_map<std::uint64_t, std::vector<geo::LineSegment>> breaks; ///< by dimension
    std::vector<RawViewport> viewports; ///< in file order
    std::vector<RawLayout> layouts;
    std::vector<RawBlockRecord> blockRecords;
    std::vector<std::pair<std::string, std::string>> blockDescriptions; ///< name, text
    std::vector<RawLayerState> layerStates;
    model::CoordinateSystem coordinateSystem{};
    model::MapContents maps{};
    std::vector<model::DataSet> dataSets;
    std::vector<RawLayerLook> layerLooks; ///< in viewports
    RawAnnotations annotations;
    std::vector<RawGroup> groups;
    RawDynamicBlocks dynamics;
    std::vector<std::pair<std::string, std::string>> references; ///< name, file
    std::unordered_map<std::uint64_t, model::InsertClip> clips;  ///< by insert
    std::unordered_map<std::uint64_t, model::InsertClip> imageClips; ///< by image
    std::unordered_set<std::uint64_t> opaqueImages;
    std::unordered_set<std::uint64_t> wideImages; ///< with a width given; libdxfrw does not tell when there is none
    std::unordered_set<std::uint64_t> highImages;
    model::ImageSettings imageSettings{};
    std::vector<std::uint64_t> firstHandles; ///< of the first object of every block, which libdxfrw loses
    std::filesystem::path folder;                                ///< of the file
    std::vector<RawLinetype> linetypes;
    RawUcs ucs;
    geo::Angle viewRotation{};
    std::vector<model::NamedView> views;
    RawScreenParts screenParts;
    std::unordered_map<std::uint64_t, geo::Angle> dimensionLevels; ///< by handles
    /// From SORTENTSTABLE objects: the handles that objects are sorted by,
    /// under their own, and the block records whose objects have them.
    std::unordered_map<std::uint64_t, std::uint64_t> sortHandles;
    std::vector<std::string> sortedRecords;
};

class Collector final : public DRW_Interface {
public:
    /// `raw`: what libdxfrw does not tell about the file.
    explicit Collector(RawFile raw) : rawHatches_{raw.hatches}, raw_{std::move(raw)} {}

    void addHeader(const DRW_Header* data) override {
        const auto it = data->vars.find("$CLAYER");
        if (it != data->vars.end() && it->second->type() == DRW_Variant::STRING) {
            activeLayerName_ = *it->second->content.s;
        }
        if (const auto scale = data->vars.find("$LTSCALE");
            scale != data->vars.end() && scale->second->type() == DRW_Variant::DOUBLE
            && scale->second->content.d > 0.0) {
            linetypeScale_ = scale->second->content.d;
        }
        if (const auto name = data->vars.find("$CELTYPE");
            name != data->vars.end() && name->second->type() == DRW_Variant::STRING) {
            activeLinetype_ = *name->second->content.s;
        }
        if (const auto name = data->vars.find("$TEXTSTYLE");
            name != data->vars.end() && name->second->type() == DRW_Variant::STRING) {
            activeTextStyle_ = *name->second->content.s;
        }
        if (const auto name = data->vars.find("$DIMSTYLE");
            name != data->vars.end() && name->second->type() == DRW_Variant::STRING) {
            activeDimensionStyle_ = *name->second->content.s;
        }
        const auto read = [&](const char* name, auto value) {
            auto units = units_;
            const auto found = data->vars.find(name);
            if (found == data->vars.end()) {
                return;
            }
            using Value = std::remove_reference_t<decltype(units.*value)>;
            if (found->second->type() == DRW_Variant::INTEGER) {
                units.*value = static_cast<Value>(found->second->content.i);
            } else if (found->second->type() == DRW_Variant::DOUBLE) {
                units.*value = static_cast<Value>(found->second->content.d);
            }
            if (units.isValid()) {
                units_ = units;
            }
        };
        read("$LUNITS", &model::DrawingUnits::length);
        read("$LUPREC", &model::DrawingUnits::lengthPrecision);
        read("$AUNITS", &model::DrawingUnits::angle);
        read("$AUPREC", &model::DrawingUnits::anglePrecision);
        read("$ANGBASE", &model::DrawingUnits::zeroDirection);
        read("$ANGDIR", &model::DrawingUnits::clockwise);
        read("$INSUNITS", &model::DrawingUnits::insertUnit);
        if (const auto mode = data->vars.find("$PDMODE"); mode != data->vars.end() && mode->second->type() == DRW_Variant::INTEGER) {
            points_.mode = mode->second->content.i;
        }
        if (const auto size = data->vars.find("$PDSIZE"); size != data->vars.end() && size->second->type() == DRW_Variant::DOUBLE) {
            points_.size = size->second->content.d;
        }
        if (const auto frames = data->vars.find("$XCLIPFRAME"); frames != data->vars.end() && frames->second->type() == DRW_Variant::INTEGER) {
            raw_.imageSettings.clipFrames = static_cast<model::FrameMode>(std::clamp(static_cast<int>(frames->second->content.i), 0, 2));
        }
        if (const auto weight = data->vars.find("$CELWEIGHT");
            weight != data->vars.end() && weight->second->type() == DRW_Variant::INTEGER) {
            activeLineweight_ = fromDxfWeight(DRW_LW_Conv::dxfInt2lineWidth(weight->second->content.i));
        }
    }

    void addLType(const DRW_LType& data) override {
        if (!sameName(data.name, "BYLAYER") && !sameName(data.name, "BYBLOCK")) {
            const auto raw = std::ranges::find_if(raw_.linetypes, [&](const auto& l) { return sameName(l.name, data.name); });
            const auto complex = raw != raw_.linetypes.end() ? raw->pattern() : std::nullopt;
            linetypes_.push_back(model::Linetype{{}, data.name, data.desc, complex.value_or(geo::LinePattern{data.path})});
            linetypeHandles_[data.handle] = data.name;
        }
    }

    void addLayer(const DRW_Layer& data) override {
        model::Layer layer;
        layer.name = data.name;
        layer.color = data.color24 >= 0 ? fromTrueColor(data.color24) : aciToRgb(std::abs(data.color));
        layer.visible = data.color >= 0;
        layer.frozen = (data.flags & 0x01) != 0;
        layer.locked = (data.flags & 0x04) != 0;
        layer.printed = data.plotF && !sameName(data.name, "DEFPOINTS"); // AutoCAD never prints that one
        layer.lineweight = data.lWeight == DRW_LW_Conv::widthByLayer ? model::Lineweight::standard()
                                                                     : fromDxfWeight(data.lWeight);
        layerLinetypes_[data.name] = data.lineType;
        layerHandles_[data.handle] = upsertLayer(std::move(layer));
    }

    // The pictures of dimensions ("*D1") are left out: we
    // draw dimensions ourselves.
    void addBlock(const DRW_Block& data) override {
        inBlock_ = sheetsOwnView_ = true;
        firstHandle_ = blocksSeen_ < raw_.firstHandles.size() ? raw_.firstHandles[blocksSeen_] : 0;
        ++blocksSeen_;
        const auto startsWith = [&](std::string_view prefix) {
            return data.name.size() >= prefix.size() && sameName(std::string_view{data.name}.substr(0, prefix.size()), prefix);
        };
        // Every layout but the last used one has its objects in a block.
        sheet_ = startsWith("*PAPER_SPACE") && data.name.size() > kPaperSpace.size() ? data.name : std::string{};
        collecting_ = !data.name.empty() && !startsWith("*D") && !startsWith("*MODEL_SPACE") && !startsWith("*PAPER_SPACE")
            && !startsWith("$MODEL_SPACE") && !startsWith("$PAPER_SPACE") && !isMarkBlock(data.name);
        if (collecting_) {
            blocks_.push_back(PendingBlock{data.name, point(data.basePoint), {}});
        }
    }
    void setBlock(const int) override {}
    void endBlock() override {
        inBlock_ = collecting_ = false;
        sheet_.clear();
    }

    /// The block is only named here; finish() finds its definition.
    void addInsert(const DRW_Insert& data) override {
        constexpr int kMostCopies = 100'000;
        const int columns = std::max(data.colcount, 1);
        const int rows = std::max(data.rowcount, 1);
        if (columns > kMostCopies / rows) {
            insertCopies_ = 0;
            skip(std::string{shown("INSERT (array too large)")});
            return;
        }
        if (isMarkBlock(data.name)) {
            insertCopies_ = 0; // the linetype draws it
            return;
        }
        const auto& target = collecting_ ? blocks_.back().entities : entities_;
        const std::size_t before = target.size();
        auto& named = namedBlocks_[data.name];
        if (!named) {
            named = model::makeBlock(data.name, {}, {});
        }
        // Drawn with its Z axis into the screen, it is seen mirrored.
        const double flip = data.extPoint.z < 0.0 ? -1.0 : 1.0;
        model::Insert insert;
        insert.block = named;
        insert.scaleX = (geo::isZero(data.xscale) ? 1.0 : data.xscale) * flip;
        insert.scaleY = geo::isZero(data.yscale) ? 1.0 : data.yscale;
        insert.rotation = geo::Angle::fromRadians(data.angle * flip);
        if (const auto clip = raw_.clips.find(handleOf(data)); clip != raw_.clips.end()) {
            insert.clip = clip->second;
        }
        for (int row = 0; row < rows; ++row) {
            for (int column = 0; column < columns; ++column) {
                const auto step = geo::Vec2{column * data.colspace, row * data.rowspace}
                                      .rotated(geo::Angle::fromRadians(data.angle));
                insert.position = {(data.basePoint.x + step.x) * flip, data.basePoint.y + step.y};
                add(data, insert);
            }
        }
        insertCopies_ = target.size() - before;
    }

    void addLine(const DRW_Line& data) override {
        add(data, geo::LineSegment{point(data.basePoint), point(data.secPoint)});
    }

    void addCircle(const DRW_Circle& data) override {
        add(data, geo::Circle{point(data.basePoint), data.radious});
    }

    void addArc(const DRW_Arc& data) override {
        add(data, geo::Arc{
            point(data.basePoint),
            data.radious,
            geo::Angle::fromRadians(data.staangle),
            geo::Angle::fromRadians(data.endangle),
        });
    }

    void addLWPolyline(const DRW_LWPolyline& data) override {
        // libdxfrw mirrors the vertices of a polyline drawn with its Z axis
        // into the screen, but not the direction of its arcs.
        const double bulgeSign = data.extPoint.z < 0.0 ? -1.0 : 1.0;
        geo::Polyline polyline;
        polyline.closed = (data.flags & 0x01) != 0;
        for (const auto& v : data.vertlist) {
            const bool isConstant = data.width > 0.0;
            polyline.vertices.emplace_back(
                geo::Vec2{v->x, v->y}, v->bulge * bulgeSign, isConstant ? data.width : std::max(v->stawidth, 0.0),
                isConstant ? data.width : std::max(v->endwidth, 0.0)
            );
        }
        addPolylineEntity(data, std::move(polyline), "LWPOLYLINE");
    }

    void addPolyline(const DRW_Polyline& data) override {
        // Old-style POLYLINE: only the plain 2D kind. 3D polylines and meshes
        // (flags 8, 16, 64) are skipped.
        if ((data.flags & (0x08 | 0x10 | 0x40)) != 0) {
            skip("POLYLINE 3D");
            return;
        }
        geo::Polyline polyline;
        polyline.closed = (data.flags & 0x01) != 0;
        for (const auto& v : data.vertlist) {
            // Left in binary files only: see widthsAtVertices().
            const bool hasOwn = v->stawidth > 0.0 || v->endwidth > 0.0;
            polyline.vertices.emplace_back(
                point(v->basePoint), v->bulge, std::max(hasOwn ? v->stawidth : data.defstawidth, 0.0),
                std::max(hasOwn ? v->endwidth : data.defendwidth, 0.0)
            );
        }
        addPolylineEntity(data, std::move(polyline), "POLYLINE");
    }

    void addPoint(const DRW_Point& data) override { add(data, geo::Point{point(data.basePoint)}); }

    void addEllipse(const DRW_Ellipse& data) override {
        geo::Ellipse ellipse;
        ellipse.center = point(data.basePoint);
        ellipse.majorAxis = point(data.secPoint);
        ellipse.ratio = data.ratio;
        if (data.extPoint.z < 0.0) {
            // The axis of an ELLIPSE is in world coordinates, yet libdxfrw
            // mirrors it together with the (correctly) reversed parameters.
            ellipse.majorAxis.x = -ellipse.majorAxis.x;
        }
        if (ellipse.majorAxis.length() <= 0.0 || ellipse.ratio <= 0.0) {
            skip("ELLIPSE");
            return;
        }
        ellipse.startParam = geo::Angle::fromRadians(data.staparam);
        ellipse.endParam = geo::Angle::fromRadians(data.endparam);
        if (ellipse.isFull()) {
            ellipse.startParam = ellipse.endParam = geo::Angle{};
        }
        add(data, ellipse.normalized());
    }

    void addText(const DRW_Text& data) override {
        if (auto table = unpackTable(data.text)) {
            auto& target = collecting_ ? blocks_.back().entities : entities_;
            if (insertCopies_ == 1 && !target.empty()) {
                target.back().table = std::move(table);
            }
            return;
        }
        if (const auto type = unknownType(data.text)) {
            skip(*type);
            return;
        }
        if (const auto index = regionIndex(data.text)) {
            if (*index < raw_.regions.size()) {
                add(data, raw_.regions[*index]);
            }
            return;
        }
        if (const auto index = wipeoutIndex(data.text)) {
            if (*index < raw_.wipeouts.size()) {
                add(data, raw_.wipeouts[*index]);
            }
            return;
        }
        if (const auto index = multilineIndex(data.text)) {
            if (*index < raw_.multilines.lines.size()) {
                add(data, raw_.multilines.lines[*index]);
            }
            return;
        }
        if (const auto index = pdfUnderlayIndex(data.text)) {
            if (*index < raw_.underlays.size() && raw_.underlays[*index].image.isValid()) {
                add(data, raw_.underlays[*index].image);
            } else {
                skip("PDFUNDERLAY");
            }
            return;
        }
        if (const auto index = multileaderIndex(data.text)) {
            if (*index < raw_.multileaders.size()) {
                addMultileader(data, raw_.multileaders[*index]);
            }
            return;
        }
        const auto attribute = unpackAttribute(data.text);
        if (attribute && attribute->kind != PackedAttribute::Kind::Definition) {
            addAttributeValue(*attribute);
            return;
        }
        geo::Text text;
        readText(data.text, text);
        if (attribute) {
            text.runs.clear();
            if (attribute->constant) {
                text.content = plainFromText(attribute->value); // the same in every insert
            } else {
                text.content = plainFromText(attribute->tag);
                text.attribute = geo::AttributeDefinition{
                    plainFromText(attribute->prompt), plainFromText(attribute->value), attribute->hidden
                };
            }
        }
        text.style = textStyle(data.style);
        text.height = data.height;
        text.rotation = geo::Angle::fromDegrees(data.angle);
        if (data.widthscale > 0.0) {
            text.setWidthFactor(data.widthscale);
        }
        text.setOblique(obliqueFrom(data.oblique));
        switch (numberIn(data.alignV)) {
            case DRW_Text::VBaseLine: text.alignV = geo::TextAlignV::Baseline; break;
            case DRW_Text::VBottom: text.alignV = geo::TextAlignV::Bottom; break;
            case DRW_Text::VMiddle: text.alignV = geo::TextAlignV::Middle; break;
            case DRW_Text::VTop: text.alignV = geo::TextAlignV::Top; break;
        }
        // Everything but plain left-baseline text is placed by its second point.
        bool bySecondPoint = numberIn(data.alignV) != DRW_Text::VBaseLine;
        switch (numberIn(data.alignH)) {
            case DRW_Text::HCenter: text.alignH = geo::TextAlignH::Center; bySecondPoint = true; break;
            case DRW_Text::HRight: text.alignH = geo::TextAlignH::Right; bySecondPoint = true; break;
            case DRW_Text::HMiddle:
                text.alignH = geo::TextAlignH::Center;
                text.alignV = geo::TextAlignV::Middle;
                bySecondPoint = true;
                break;
            case DRW_Text::HLeft:
            case DRW_Text::HAligned: // stretched between two points: keep the first
            case DRW_Text::HFit:
                break;
        }
        text.position = point(bySecondPoint ? data.secPoint : data.basePoint);
        model::EntityGeometry geometry = text;
        if (data.extPoint.z < 0.0) {
            geometry = model::mirrorGeometry(geometry, geo::Vec2{0.0, 0.0}, geo::Vec2{0.0, 1.0});
        }
        addTextEntity(data, std::move(geometry), "TEXT");
    }

    /// The arrows, the first one with the text when it looks the same in one
    /// of our leaders, and otherwise a text or block of its own.
    void addMultileader(const DRW_Entity& e, const Multileader& data) {
        std::optional<geo::Text> note;
        if (data.text) {
            note.emplace();
            note->position = data.textPosition;
            note->height = data.textHeight;
            note->rotation = geo::Angle::fromRadians(data.textRotation).normalizedTwoPi();
            note->alignV = geo::TextAlignV::Top;
            note->alignH = data.textColumn == 3   ? geo::TextAlignH::Right
                         : data.textColumn == 2 ? geo::TextAlignH::Center
                                                : geo::TextAlignH::Left;
            std::uint64_t handle = 0;
            std::from_chars(data.textStyle.data(), data.textStyle.data() + data.textStyle.size(), handle, 16);
            const auto style = std::ranges::find(textStyleHandles_, handle, [](const auto& s) {
                return static_cast<std::uint64_t>(s.first);
            });
            note->style = textStyle(style != textStyleHandles_.end() ? style->second : "Standard");
            note->content = geo::wrapText(
                plainFromMText(*data.text), note->height * note->shownWidthFactor(), data.textWidth, note->style.font
            );
            if (note->height <= 0.0 || note->content.find_first_not_of(" \n") == std::string::npos) {
                note.reset();
            }
        }
        bool any = note.has_value() || !data.block.empty();
        std::vector<std::pair<geo::Leader, geo::Vec2>> lines; // with the places where the landings begin
        const auto style = multileaderStyle(data, note);
        for (const auto& line : data.lines) {
            geo::Leader leader;
            leader.style = style;
            for (const auto& p : line.points) {
                if (leader.points.empty() || !geo::areClose(leader.points.back(), p)) {
                    leader.points.push_back(p);
                }
            }
            const auto elbow = leader.points.empty() ? geo::Vec2{} : leader.points.back();
            const double landing = line.landing.length();
            const double own = style.arrowSize * style.scale; // of the line our leaders draw by the text
            if (note && !leader.points.empty() && landing >= own - 1e-9) {
                auto whole = leader;
                if (landing > own + 1e-9) {
                    whole.points.push_back(whole.points.back() + line.landing * (1.0 - own / landing));
                }
                if (whole.points.size() >= 2) {
                    if (auto joined = withNote(whole, *note, true)) {
                        leader = std::move(*joined);
                        note.reset();
                    }
                }
            }
            if (leader.text.empty() && landing > 0.0 && !leader.points.empty()) {
                leader.points.push_back(leader.points.back() + line.landing);
            }
            if (leader.points.size() >= 2) {
                lines.emplace_back(std::move(leader), elbow);
                any = true;
            }
        }
        // The ones that meet at the text are one leader here.
        std::ranges::stable_partition(lines, [](const auto& line) { return !line.first.text.empty(); });
        std::vector<std::pair<geo::Leader, geo::Vec2>> joined;
        for (auto& [leader, elbow] : lines) {
            const auto main = std::ranges::find_if(joined, [&](const auto& other) { return geo::areClose(other.second, elbow, 1e-6); });
            if (main == joined.end()) {
                joined.emplace_back(std::move(leader), elbow);
                continue;
            }
            auto branch = leader.points;
            while (branch.size() > 1 && !geo::areClose(branch.back(), elbow, 1e-6)) {
                branch.pop_back(); // the landing
            }
            if (branch.size() > 1 && geo::areClose(main->first.points.back(), elbow, 1e-6)) {
                branch.pop_back();
            }
            main->first.branches.push_back(std::move(branch));
        }
        for (auto& [leader, elbow] : joined) {
            add(e, std::move(leader));
        }
        if (note) {
            add(e, std::move(*note));
        }
        if (!data.block.empty()) {
            auto& named = namedBlocks_[data.block]; // the real one is put in by finish()
            if (!named) {
                named = model::makeBlock(data.block, {}, {});
            }
            model::Insert insert{named, data.blockPosition, data.blockScale.x, data.blockScale.y,
                                 geo::Angle::fromRadians(data.blockRotation).normalizedTwoPi()};
            if (geo::isZero(insert.scaleX) || geo::isZero(insert.scaleY)) {
                insert.scaleX = insert.scaleY = 1.0;
            }
            for (const auto& [tag, value] : data.attributes) {
                model::setAttributeValue(insert, plainFromText(tag), plainFromMText(value));
            }
            add(e, std::move(insert));
        }
        if (!any) {
            skip("MULTILEADER");
        }
    }

    geo::LeaderStyle multileaderStyle(const Multileader& data, const std::optional<geo::Text>& note) {
        geo::LeaderStyle style;
        style.arrowSize = data.arrowSize > 0.0 ? data.arrowSize : style.arrowSize;
        style.textHeight = note ? note->height : data.textHeight > 0.0 ? data.textHeight : style.textHeight;
        style.textGap = data.textGap > 0.0 ? data.textGap : style.textGap;
        if (note) {
            style.textStyle = note->style;
        }
        style.name = data.style.empty() ? "Standard" : data.style;
        return knownLeaderStyle(std::move(style));
    }

    /// Sizes other than those under that name add a number to it.
    geo::LeaderStyle knownLeaderStyle(geo::LeaderStyle style) {
        const std::string base = style.name;
        for (int i = 1;; ++i) {
            style.name = i == 1 ? base : base + " " + std::to_string(i);
            const auto known = std::ranges::find_if(leaderStyles_, [&](const auto& s) { return sameName(s.name, style.name); });
            if (known == leaderStyles_.end()) {
                leaderStyles_.push_back(style);
                return style;
            }
            style.name = known->name;
            if (*known == style) {
                return style;
            }
        }
    }

    void addMText(const DRW_MText& data) override {
        geo::Text text;
        text.position = point(data.basePoint);
        text.height = data.height;
        text.rotation = geo::Angle::fromDegrees(data.angle);
        // Group 71: 1..9, left/centre/right in rows top, middle, bottom.
        const int attachment = data.textgen >= 1 && data.textgen <= 9 ? data.textgen - 1 : 0;
        text.alignH = static_cast<geo::TextAlignH>(attachment % 3);
        constexpr std::array kRows{geo::TextAlignV::Top, geo::TextAlignV::Middle, geo::TextAlignV::Bottom};
        text.alignV = kRows[static_cast<std::size_t>(attachment / 3)];
        // Group 41 is the column width; libdxfrw reports 1 when it is missing.
        const double width = data.widthscale > data.height ? data.widthscale : 0.0;
        text.style = textStyle(data.style);
        text.columnWidth = width;
        text.spacingFactor = data.interlin >= 0.25 && data.interlin <= 4.0 ? data.interlin : 1.0;
        readMText(data.text, text);
        addTextEntity(data, std::move(text), "MTEXT");
    }

    void addDimLinear(const DRW_DimLinear* data) override {
        auto d = dimension(*data, geo::DimensionKind::Linear);
        d.first = point(data->getDef1Point());
        d.second = point(data->getDef2Point());
        d.linePoint = point(data->getDimPoint());
        d.rotation = geo::Angle::fromDegrees(data->getAngle()).normalizedTwoPi();
        slant(d, *data, data->getOblique());
        addDimension(*data, std::move(d));
    }

    void addDimAlign(const DRW_DimAligned* data) override {
        auto d = dimension(*data, geo::DimensionKind::Aligned);
        d.first = point(data->getDef1Point());
        d.second = point(data->getDef2Point());
        d.linePoint = point(data->getDimPoint());
        slant(d, *data, DRW_DimLinear{*data}.getOblique());
        addDimension(*data, std::move(d));
    }

    void addDimRadial(const DRW_DimRadial* data) override {
        auto d = dimension(*data, geo::DimensionKind::Radius);
        d.first = point(data->getCenterPoint());
        d.second = point(data->getDiameterPoint());
        if (const auto jogged = raw_.rounds.jogged.find(handleOf(*data)); jogged != raw_.rounds.jogged.end()) {
            d.kind = geo::DimensionKind::JoggedRadius;
            d.vertex = jogged->second.center;
            d.placeJog(jogged->second.jog);
        }
        addDimension(*data, std::move(d));
    }

    void addDimDiametric(const DRW_DimDiametric* data) override {
        auto d = dimension(*data, geo::DimensionKind::Diameter);
        d.first = point(data->getDiameter1Point());
        d.second = point(data->getDiameter2Point());
        addDimension(*data, std::move(d));
    }

    void addDimAngular(const DRW_DimAngular* data) override {
        const auto arms = geo::Dimension::betweenLines(
            {point(data->getFirstLine1()), point(data->getFirstLine2())},
            {point(data->getSecondLine1()), point(data->getSecondLine2())},
            point(data->getDimPoint())
        );
        if (!arms) {
            skip("DIMENSION");
            return;
        }
        auto d = dimension(*data, geo::DimensionKind::Angular);
        d.first = arms->first;
        d.second = arms->second;
        d.vertex = arms->vertex;
        d.linePoint = arms->linePoint;
        addDimension(*data, std::move(d));
    }

    void addDimAngular3P(const DRW_DimAngular3p* data) override {
        auto d = dimension(*data, geo::DimensionKind::Angular);
        d.first = point(data->getFirstLine());
        d.second = point(data->getSecondLine());
        d.vertex = point(data->getVertexPoint());
        d.linePoint = point(data->getDimPoint());
        if (raw_.rounds.arcs.contains(handleOf(*data))) {
            // From the first end counter-clockwise, wherever the line is.
            d.kind = geo::DimensionKind::ArcLength;
            const auto start = (d.first - d.vertex).angle();
            const double sweep = geo::ccwSweepRadians(start, (d.second - d.vertex).angle());
            const auto placed = std::exchange(
                d.linePoint, d.vertex + geo::Vec2::fromPolar(d.first.distanceTo(d.vertex), start + geo::Angle::fromRadians(0.5 * sweep))
            );
            d.placeLine(placed);
        }
        addDimension(*data, std::move(d));
    }

    void addDimStyle(const DRW_Dimstyle& data) override {
        geo::DimensionStyle style;
        style.name = data.name;
        const auto size = [](double value, double fallback) { return value > 0.0 ? value : fallback; };
        style.textHeight = size(data.dimtxt, style.textHeight);
        style.arrow = data.dimtsz > 0.0 ? geo::DimensionArrow::Oblique : geo::DimensionArrow::ClosedFilled;
        style.arrowSize = std::max(data.dimtsz > 0.0 ? data.dimtsz : data.dimasz, 0.0);
        style.extensionOffset = std::max(data.dimexo, 0.0);
        style.extensionBeyond = std::max(data.dimexe, 0.0);
        style.textGap = std::abs(data.dimgap); // negative: a box around the text
        style.baselineSpacing = std::max(data.dimdli, 0.0);
        style.scale = size(data.dimscale, 1.0); // 0: fitted to the layout
        style.lengthFactor = size(std::abs(data.dimlfac), 1.0);
        style.decimals = std::clamp(data.dimdec, 0, 8);
        style.angleDecimals = std::clamp(data.dimadec, 0, 8);
        style.decimalSeparator = data.dimdsep == ',' ? ',' : '.';
        style.trimZeros = (data.dimzin & 8) != 0;
        style.textStyle = dimensionTextStyle(data.dimtxsty);
        style.annotative = raw_.annotations.dimensionStyles.contains(data.name);
        if (style.name.starts_with(kLeaderStyle) && style.name.size() > kLeaderStyle.size()) {
            style.name.erase(0, kLeaderStyle.size());
            leaderStyles_.push_back(geo::leaderStyleOf(style));
            ownLeaderStyles_ = true;
        } else {
            dimensionStyles_.push_back(std::move(style));
        }
    }

    void addHatch(const DRW_Hatch* data) override {
        const RawHatch raw = hatchesSeen_ < rawHatches_.size() ? rawHatches_[hatchesSeen_] : RawHatch{};
        ++hatchesSeen_;
        std::size_t splinesSeen = 0;
        geo::Hatch hatch;
        for (const auto& loop : data->looplist) {
            auto outline = hatchLoop(*loop, raw.splines, splinesSeen);
            if (!outline) {
                skip(std::string{shown("HATCH (invalid outline)")});
                return;
            }
            if (outline->vertices.size() >= 2) {
                hatch.loops.push_back(std::move(*outline));
            }
        }
        if (hatch.loops.empty()) {
            skip("HATCH");
            return;
        }
        if (const auto gradient = raw.gradient.gradient()) {
            hatch.gradient = gradient;
            hatch.rotation = geo::Angle::fromRadians(raw.gradient.angle).normalizedTwoPi();
        } else if (data->solid == 0) {
            hatch.scale = data->scale > 0.0 ? data->scale : 1.0;
            hatch.rotation = geo::Angle::fromDegrees(data->angle);
            const auto* known = geo::findHatchPattern(data->name);
            if (!raw.lines.empty()) {
                hatch.pattern = {data->name, known != nullptr ? known->description : "", raw.lines};
                // The file has the lines turned and scaled already.
                for (auto& line : hatch.pattern.lines) {
                    const auto world = line.angle;
                    line.angle = geo::Angle::fromRadians(world.radians() - hatch.rotation.radians()).normalizedTwoPi();
                    line.offset = line.offset.rotated(geo::Angle::fromRadians(-world.radians())) / hatch.scale;
                    line.base = line.base.rotated(geo::Angle::fromRadians(-hatch.rotation.radians())) / hatch.scale;
                    for (double& dash : line.dashes) {
                        dash /= hatch.scale;
                    }
                }
            } else if (known != nullptr) {
                hatch.pattern = *known;
            } else {
                skip(std::string{shown("HATCH (unknown pattern)")});
                return;
            }
        }
        model::EntityGeometry geometry = std::move(hatch);
        if (data->extPoint.z < 0.0) {
            geometry = model::mirrorGeometry(geometry, geo::Vec2{0.0, 0.0}, geo::Vec2{0.0, 1.0});
        }
        add(*data, std::move(geometry), data->associative != 0);
    }

    void addSpline(const DRW_Spline* data) override {
        geo::Spline spline;
        spline.degree = data->degree;
        spline.knots = data->knotslist;
        spline.weights = data->weightlist;
        for (const auto& p : data->controllist) {
            spline.controls.push_back(point(*p));
        }
        std::vector<geo::Vec2> through;
        for (const auto& p : data->fitlist) {
            through.push_back(point(*p));
        }
        const bool closed = (data->flags & 0x01) != 0;
        if (spline.controls.empty()) {
            // Only the points: the curve is up to the program.
            if (auto fitted = geo::Spline::throughPoints(through, closed)) {
                add(*data, std::move(*fitted));
            } else {
                skip("SPLINE");
            }
            return;
        }
        if (!spline.weights.empty() && std::ranges::all_of(spline.weights, [&](double w) {
                return geo::isClose(w, spline.weights.front(), 1e-12);
            })) {
            spline.weights.clear();
        }
        if (!spline.isValid()) {
            skip("SPLINE");
            return;
        }
        spline.closed = closed && spline.startPoint().distanceTo(spline.endPoint()) <= 1e-6;
        // Fit points may come with end tangents or knots of another kind.
        // They are kept only when they give the very same curve, so that
        // dragging one does not reshape the rest.
        for (const auto spacing : {geo::KnotSpacing::Chord, geo::KnotSpacing::SquareRoot, geo::KnotSpacing::Uniform}) {
            const auto fitted = geo::Spline::throughPoints(through, spline.closed, spacing);
            if (!fitted || fitted->controls.size() != spline.controls.size()
                || !std::ranges::equal(fitted->controls, spline.controls, [](const geo::Vec2& a, const geo::Vec2& b) {
                       return a.distanceTo(b) <= 1e-6;
                   })) {
                continue;
            }
            spline.fitPoints = fitted->fitPoints;
            break;
        }
        add(*data, std::move(spline));
    }

    void addLeader(const DRW_Leader* data) override {
        geo::Leader leader;
        for (const auto& vertex : data->vertexlist) {
            if (leader.points.empty() || !geo::areClose(leader.points.back(), point(*vertex))) {
                leader.points.push_back(point(*vertex));
            }
        }
        if (leader.points.size() < 2) {
            skip("LEADER");
            return;
        }
        const auto named = [](std::string_view name) { return [name](const auto& s) { return sameName(s.name, name); }; };
        const std::string_view styleName = data->style;
        const bool own = styleName.starts_with(kLeaderStyle);
        if (const auto style = std::ranges::find_if(leaderStyles_, named(styleName.substr(own ? kLeaderStyle.size() : 0)));
            own && style != leaderStyles_.end()) {
            leader.style = *style;
        } else if (const auto other = std::ranges::find_if(dimensionStyles_, named(styleName)); other != dimensionStyles_.end()) {
            leader.style = knownLeaderStyle(geo::leaderStyleOf(*other));
        }
        model::EntityGeometry geometry = leader;
        if (data->arrow == 0) {
            geo::Polyline line;
            for (const auto& p : leader.points) {
                line.vertices.emplace_back(p, 0.0);
            }
            geometry = std::move(line);
        }
        if (data->extrusionPoint.z < 0.0) {
            geometry = model::mirrorGeometry(geometry, geo::Vec2{0.0, 0.0}, geo::Vec2{0.0, 1.0});
        }
        auto& target = collecting_ ? blocks_.back().entities : entities_;
        const std::size_t before = target.size();
        add(*data, std::move(geometry));
        constexpr int kWithText = 0;
        if (target.size() > before && data->flag == kWithText) { // else there is no handle
            target.back().note = data->annotHandle;
            target.back().hooked = data->hookflag != 0;
        }
        if (target.size() > before) {
            target.back().branch = isMarked(*data, kBranchMark);
        }
    }

    void addRay(const DRW_Ray& data) override { addEndless(data, true); }
    void addXline(const DRW_Xline& data) override { addEndless(data, false); }
    void addEndless(const DRW_Line& data, bool ray) {
        // One seen end-on is not a line in the drawing.
        if (const auto line = geo::ConstructionLine::through({}, point(data.secPoint), ray)) {
            add(data, geo::ConstructionLine{point(data.basePoint), line->direction, ray});
        } else {
            skip(ray ? "RAY" : "XLINE");
        }
    }

    /// The file is known later, from linkImage().
    void addImage(const DRW_Image* data) override {
        const auto handle = handleOf(*data);
        if (!raw_.wideImages.contains(handle) || !raw_.highImages.contains(handle) || !std::isfinite(data->sizeu) || !std::isfinite(data->sizev)) {
            skip("IMAGE");
            return;
        }
        model::RasterImage image;
        image.file = std::to_string(data->ref);
        image.pixelsWide = static_cast<int>(std::clamp(data->sizeu, 0.0, 1e9));
        image.pixelsHigh = static_cast<int>(std::clamp(data->sizev, 0.0, 1e9));
        image.position = point(data->basePoint);
        image.u = point(data->secPoint) * data->sizeu;
        image.v = point(data->vVector) * data->sizev;
        const auto share = [](int value) { return std::clamp(value, 0, 100); };
        image.brightness = share(data->brightness);
        image.contrast = share(data->contrast);
        image.fade = share(data->fade);
        if (const auto clip = raw_.imageClips.find(handle); clip != raw_.imageClips.end()) {
            image.clip = clip->second;
        }
        image.transparent = !raw_.opaqueImages.contains(handle);
        if (image.isValid()) {
            add(*data, std::move(image));
        } else {
            skip("IMAGE");
        }
    }

    // Not supported yet: counted so the import report can name them.
    void addTrace(const DRW_Trace& data) override { addFilled(data, "TRACE"); }
    void add3dFace(const DRW_3Dface&) override { skip("3DFACE"); }
    void addSolid(const DRW_Solid& data) override { addFilled(data, "SOLID"); }
    void addDimOrdinate(const DRW_DimOrdinate* data) override {
        constexpr int kAlongX = 64;
        auto d = dimension(*data, geo::DimensionKind::Ordinate);
        d.vertex = point(data->getOriginPoint());
        d.first = d.second = point(data->getFirstLine());
        d.linePoint = point(data->getSecondLine());
        d.rotation = (d.level + geo::Angle::fromDegrees((data->type & kAlongX) != 0 ? 0.0 : 90.0)).normalizedTwoPi();
        addDimension(*data, std::move(d));
    }

    // Tables and objects PongoCAD has no use for yet.
    void addViewport(const DRW_Viewport& data) override {
        const auto raw = viewportsSeen_ < raw_.viewports.size() ? raw_.viewports[viewportsSeen_] : RawViewport{};
        ++viewportsSeen_;
        const bool onSheet = inBlock_ ? !sheet_.empty() : !inModelSpace(data);
        // Number 1 is the sheet itself. AutoCAD numbers only those of the last used layout; in the others the sheet is the first.
        const bool isFirst = std::exchange(sheetsOwnView_, false);
        if (!onSheet || data.vpID == 1 || (inBlock_ && isFirst && data.vpID == 0)) {
            return;
        }
        if (raw.viewHeight <= 0.0 || data.pswidth <= 0.0 || data.psheight <= 0.0 || !geo::isZero(raw.twist)
            || !geo::areClose(raw.direction, {})) {
            skip(std::string{shown("VIEWPORT (rotated or 3D view)")});
            return;
        }
        const auto middle = geo::Vec2{data.centerPX, data.centerPY} + raw.target;
        model::SheetView view{
            point(data.basePoint), data.pswidth, data.psheight, middle, data.psheight / raw.viewHeight
        };
        for (const auto handle : raw.frozenLayers) {
            if (const auto layer = layerHandles_.find(handle); layer != layerHandles_.end()) {
                view.frozenLayers.push_back(layer->second);
            }
        }
        std::ranges::sort(view.frozenLayers, {}, &model::LayerId::value);
        if (!raw_.layerLooks.empty()) {
            setLooks(view, handleOf(data));
        }
        auto& target = collecting_ ? blocks_.back().entities : entities_;
        const std::size_t before = target.size();
        add(data, std::move(view));
        if (target.size() > before) {
            target.back().viewClip = raw.clip;
        }
    }
    void addVport(const DRW_Vport&) override {}
    void addTextStyle(const DRW_Textstyle& data) override {
        if ((data.flags & 1) != 0 || data.name.empty()) {
            return; // a file of shapes for linetypes
        }
        geo::TextStyle style;
        style.name = data.name;
        style.font = familyOfFontFile(data.font);
        // A TrueType font has its real name in the data AutoCAD adds.
        bool ours = false;
        for (auto* item : data.extData) {
            if (item->type() != DRW_Variant::STRING) {
                continue;
            }
            if (item->code() == 1001) {
                ours = sameName(*item->content.s, "ACAD");
            } else if (ours && item->code() == 1000 && !item->content.s->empty()) {
                style.font = *item->content.s;
            }
        }
        style.fixedHeight = std::max(data.height, 0.0);
        style.annotative = raw_.annotations.textStyles.contains(data.name);
        style.widthFactor = data.width > 0.0 ? data.width : 1.0;
        style.oblique = obliqueFrom(data.oblique);
        textStyleHandles_.emplace(data.handle, style.name);
        const auto known = std::ranges::find_if(
            textStyles_.styles, [&](const auto& s) { return sameName(s.name, style.name); }
        );
        if (known != textStyles_.styles.end()) {
            *known = std::move(style);
        } else {
            textStyles_.styles.push_back(std::move(style));
        }
    }
    void addAppId(const DRW_AppId&) override {}
    void addKnot(const DRW_Entity&) override {}
    void linkImage(const DRW_ImageDef* data) override {
        const auto file = referencePath(plainFromText(data->name), raw_.folder).generic_u8string();
        imageFiles_[std::to_string(data->handle)] = {file.begin(), file.end()};
    }
    void addComment(const char*) override {}
    void addPlotSettings(const DRW_PlotSettings*) override {}

    // Reading only.
    void writeHeader(DRW_Header&) override {}
    void writeBlocks() override {}
    void writeBlockRecords() override {}
    void writeEntities() override {}
    void writeLTypes() override {}
    void writeLayers() override {}
    void writeTextstyles() override {}
    void writeVports() override {}
    void writeDimstyles() override {}
    void writeObjects() override {}
    void writeAppId() override {}

    /// Linetypes and layers come before viewports in a file. The linetypes get
    /// their numbers later, so they are set in finish().
    void setLooks(model::SheetView& view, std::uint64_t handle) {
        for (const auto& raw : raw_.layerLooks) {
            const auto layer = layerHandles_.find(raw.layer);
            if (raw.viewport != handle || layer == layerHandles_.end()) {
                continue;
            }
            const auto* known = model::findLook(view.looks, layer->second);
            auto look = known != nullptr ? *known : model::LayerLook{layer->second, {}, {}, {}};
            if (raw.color) {
                constexpr std::uint32_t kIndexColor = 0xC3;
                const auto value = static_cast<int>(*raw.color & 0xFFFFFFU);
                look.color = *raw.color >> 24U == kIndexColor ? aciToRgb(value & 0xFF) : fromTrueColor(value);
            }
            if (raw.lineweight) {
                look.lineweight = std::ranges::contains(model::kLineweights, *raw.lineweight) ? model::Lineweight{*raw.lineweight}
                                                                                             : model::Lineweight::standard();
            }
            if (raw.linetype) {
                look.linetype = lookLinetype(*raw.linetype);
            }
            view.setLook(look);
        }
    }

    /// The number the linetype will have: finish() defines them in this order.
    [[nodiscard]] model::LinetypeId lookLinetype(std::uint64_t handle) {
        const auto name = linetypeHandles_.find(handle);
        if (name == linetypeHandles_.end()) {
            return model::LinetypeId::continuous();
        }
        if (lookTable_.findLinetypeByName(name->second) == nullptr) {
            for (const auto& linetype : linetypes_) {
                lookTable_.defineLinetype(linetype.name, linetype.description, linetype.pattern);
            }
        }
        const auto* linetype = lookTable_.findLinetypeByName(name->second);
        return linetype != nullptr ? linetype->id : model::LinetypeId::continuous();
    }

    /// The hidden dimensions that AutoCAD shows for constraints, with their layer.
    void dropConstraintSigns() {
        std::erase_if(entities_, [&](const PendingEntity& e) { return raw_.dynamics.drawing.signs.contains(e.handle); });
        const auto layer = std::ranges::find(layers_, kConstraintLayer, &model::Layer::name);
        const auto isOnIt = [&](const PendingEntity& e) { return e.layer == layer->id; };
        if (layer != layers_.end() && std::ranges::none_of(entities_, isOnIt)
            && std::ranges::none_of(blocks_, [&](const PendingBlock& b) { return std::ranges::any_of(b.entities, isOnIt); })) {
            layers_.erase(layer);
            layerIndex_.clear();
            for (std::size_t i = 0; i < layers_.size(); ++i) {
                layerIndex_.emplace(layers_[i].name, i);
            }
        }
    }

    [[nodiscard]] ImportResult finish(std::string documentName) {
        ImportResult result;
        auto& doc = result.document;
        doc.setName(std::move(documentName));
        doc.setAnnotation({.scale = raw_.annotations.current.value_or(1.0)}); // new objects are fitted to it

        dropConstraintSigns();
        // Layer "0" always exists in AutoCAD; keep it first.
        layerFor("0");
        for (auto& linetype : linetypes_) {
            doc.defineLinetype(
                std::move(linetype.name), std::move(linetype.description), std::move(linetype.pattern)
            );
        }
        // Layers were collected before their linetypes had ids.
        for (auto& layer : layers_) {
            const auto it = layerLinetypes_.find(layer.name);
            const auto* linetype = it != layerLinetypes_.end() ? doc.findLinetypeByName(it->second) : nullptr;
            layer.linetype = linetype != nullptr ? linetype->id : model::LinetypeId::continuous();
        }
        doc.setLineSettings({linetypeId(doc, activeLinetype_), activeLineweight_, linetypeScale_});
        doc.setUnits(units_);
        doc.setUcsState(raw_.ucs.state);
        doc.setViewRotation(raw_.viewRotation);
        doc.setNamedViews(raw_.views);
        doc.setScreenParts(raw_.screenParts.current);
        doc.setNamedScreenParts(raw_.screenParts.named);
        for (std::size_t i = 0; i < raw_.ucs.tilted; ++i) {
            skip(std::string{shown("UCS (3D)")});
        }

        std::vector<model::Layer> layers;
        layers.push_back(layers_[layerIndex_.at("0")]);
        for (const auto& layer : layers_) {
            if (layer.name != "0") {
                layers.push_back(layer);
            }
        }
        model::LayerId active = layers.front().id;
        if (const auto it = layerIndex_.find(activeLayerName_); it != layerIndex_.end()) {
            active = layers_[it->second].id;
        }
        doc.setLayers(std::move(layers), active);
        doc.setLayerStates(layerStates(doc));
        doc.setDataSets(raw_.dataSets);
        doc.setCoordinateSystem(raw_.coordinateSystem);
        auto maps = raw_.maps;
        for (auto& layer : maps.layers) {
            if (layer.isFile()) {
                const auto file = referencePath(layer.file, raw_.folder).generic_u8string();
                layer.file.assign(file.begin(), file.end());
            }
        }
        doc.setMapContents(std::move(maps));

        makeTables();
        for (std::size_t i = 0; i < textStyles_.styles.size(); ++i) {
            if (sameName(textStyles_.styles[i].name, activeTextStyle_)) {
                textStyles_.current = i;
            }
        }
        doc.setTextStyles(std::move(textStyles_));
        if (!tableStyles_.empty()) {
            model::TableStyles styles;
            styles.styles = std::move(tableStyles_);
            const bool standard = std::ranges::any_of(styles.styles, [](const auto& s) { return sameName(s.name, "Standard"); });
            if (!standard) {
                styles.styles.insert(styles.styles.begin(), geo::TableStyle{});
            }
            doc.setTableStyles(std::move(styles));
        }
        setDimensionStyles(doc);
        setLeaderStyles(doc);
        setMultilineStyles(doc);
        doc.setPointStyle(points_);
        doc.setImageSettings(raw_.imageSettings);
        doc.setScales(raw_.annotations.scales);
        sortAsDrawn();
        clipViews(entities_);
        joinNotes(entities_);
        for (auto& block : blocks_) {
            joinNotes(block.entities);
        }
        const auto measureOwnWay = [&doc](std::vector<PendingEntity>& entities) {
            for (auto& e : entities) {
                if (auto* d = std::get_if<geo::Dimension>(&e.geometry);
                    d != nullptr && e.lengthFactor && *e.lengthFactor != 0.0 && (*e.lengthFactor > 0.0 || !e.sheet.empty())) {
                    const auto* style = doc.findDimensionStyle(d->style.name);
                    d->viewFactor = std::abs(*e.lengthFactor) / (style != nullptr ? style->lengthFactor : 1.0);
                }
            }
        };
        measureOwnWay(entities_);
        for (auto& block : blocks_) {
            measureOwnWay(block.entities);
        }
        nameImages(entities_);
        for (auto& block : blocks_) {
            nameImages(block.entities);
        }
        for (std::size_t i = 0; i < blocks_.size(); ++i) {
            if (!raw_.dynamics.copies.contains(blocks_[i].name)) {
                defineBlock(doc, blocks_[i].name);
            }
        }
        const auto spaces = defineLayouts(doc);
        std::vector<model::EntityId> linked;
        std::vector<model::EntityId> broken; // dimensions of which only the gaps follow something
        std::unordered_map<std::uint64_t, model::EntityId> ids; // by handles
        for (auto& pending : entities_) {
            showOwnValues(doc, pending);
            if (auto* insert = std::get_if<model::Insert>(&pending.geometry);
                insert != nullptr && !(defineBlock(doc, insert->blockName()) && resolveInsert(doc, *insert))) {
                skip(std::string{shown("INSERT (missing block)")});
                continue;
            }
            const auto space = std::ranges::find_if(spaces, [&](const auto& s) { return sameName(s.first, pending.sheet); });
            doc.setCurrentSpace(space != spaces.end() ? space->second : model::SpaceId::model());
            const auto id = doc.addEntity(
                std::move(pending.geometry), pending.layer, pending.color,
                linetypeId(doc, pending.linetype), pending.lineweight, pending.linetypeScale
            );
            if (pending.hyperlink || pending.data) {
                auto own = *doc.findEntity(id);
                own.hyperlink = std::move(pending.hyperlink);
                own.data = std::move(pending.data);
                doc.updateEntity(own);
            }
            if (!raw_.dynamics.drawing.spaces.empty() || !raw_.groups.empty()) {
                ids.try_emplace(pending.handle, id);
            }
            if (pending.ordered) {
                doc.setDrawPlaces(std::vector{model::DrawPlace{id, id.value, true}});
            }
            // Strokes of slopes have no mark: between their edges they are found.
            const auto* insert = std::get_if<model::Insert>(&doc.findEntity(id)->geometry);
            const bool slope = insert != nullptr && insert->block->name.starts_with(model::kSlopeBlock);
            // Neither have gaps in dimensions nor viewports with the shape of an object.
            const auto& shape = doc.findEntity(id)->geometry;
            const auto* view = std::get_if<model::SheetView>(&shape);
            const auto* dimension = std::get_if<geo::Dimension>(&shape);
            if (dimension != nullptr && !dimension->breaks.empty() && !pending.linked) {
                broken.push_back(id);
            }
            if (pending.linked || slope || (view != nullptr && view->isClipped())) {
                linked.push_back(id);
            }
        }
        for (const auto id : linked) {
            doc.setLinks(id, model::linksOf(doc, *doc.findEntity(id)));
        }
        for (const auto id : broken) {
            model::Links links;
            links.crossed = model::crossersOf(doc, *doc.findEntity(id));
            doc.setLinks(id, links.crossed.empty() ? nullptr : std::make_shared<const model::Links>(std::move(links)));
        }
        doc.setCurrentSpace(model::SpaceId::model());
        for (const auto& raw : raw_.groups) {
            groupObjects(doc, raw, ids);
        }
        if (!raw_.dynamics.drawing.spaces.empty()) {
            doc.setTies(tiesOf(raw_.dynamics.drawing, doc, ids));
        }
        model::completeDataSets(doc);
        report_.importedEntities = doc.entityCount();
        result.report = std::move(report_);
        return result;
    }

private:
    static void groupObjects(model::Document& doc, const RawGroup& raw, const std::unordered_map<std::uint64_t, model::EntityId>& ids) {
        std::vector<model::Entity> members;
        for (const auto handle : raw.objects) {
            const auto id = ids.find(handle);
            const auto* entity = id != ids.end() ? doc.findEntity(id->second) : nullptr;
            if (entity != nullptr && !entity->group) {
                members.push_back(*entity);
            }
        }
        if (members.size() < 2) {
            return;
        }
        const auto group = std::make_shared<const model::ObjectGroup>(raw.name, raw.description);
        for (auto& member : members) {
            member.group = group;
            doc.updateEntity(member);
        }
    }

    struct PendingEntity {
        model::EntityGeometry geometry;
        model::LayerId layer;
        model::ColorRgb color;
        std::string linetype;
        model::Lineweight lineweight;
        double linetypeScale{1.0};
        std::string sheet; ///< the block of its layout; empty in the model
        std::uint64_t handle{0};
        std::uint64_t note{0}; ///< handle of the text of a leader
        bool hooked{false};    ///< a leader drawn with a line by its text
        bool branch{false};    ///< see kBranchMark
        std::uint64_t viewClip{0}; ///< handle of the object with the outline of a viewport
        std::optional<PackedTable> table{}; ///< what an insert is the picture of
        bool linked{false};    ///< a dimension or hatch that follows what it is on
        std::optional<double> lengthFactor{}; ///< of a dimension, instead of that of its style
        bool ordered{false};   ///< see model::Entity
        std::shared_ptr<const model::Hyperlink> hyperlink{};
        model::ObjectDataPtr data{};
    };

    struct PendingBlock {
        std::string name;
        geo::Vec2 base;
        std::vector<PendingEntity> entities;
        bool used{false};
    };

    [[nodiscard]] std::uint64_t handleOf(const DRW_Entity& e) const { return e.handle != 0 ? e.handle : firstHandle_; }

    void nameImages(std::vector<PendingEntity>& entities) {
        std::erase_if(entities, [this](PendingEntity& entity) {
            auto* image = std::get_if<model::RasterImage>(&entity.geometry);
            if (image == nullptr || image->page > 0) {
                return false;
            }
            const auto file = imageFiles_.find(image->file);
            if (file == imageFiles_.end()) {
                skip(std::string{shown("IMAGE (missing file)")});
                return true;
            }
            image->file = file->second;
            return false;
        });
    }

    /// A name missing from the table falls back to the first style, usually
    /// "Standard".
    [[nodiscard]] const geo::TextStyle& textStyle(const std::string& name) const {
        const auto it = std::ranges::find_if(textStyles_.styles, [&](const auto& s) { return sameName(s.name, name); });
        return it != textStyles_.styles.end() ? *it : textStyles_.styles.front();
    }

    /// Dimension styles refer to the handle of the text style.
    [[nodiscard]] const geo::TextStyle& dimensionTextStyle(const std::string& handle) const {
        std::uint32_t value = 0;
        const auto read = std::from_chars(handle.data(), handle.data() + handle.size(), value, 16);
        const auto known = read.ec == std::errc{} && read.ptr == handle.data() + handle.size()
            ? textStyleHandles_.find(value)
            : textStyleHandles_.end();
        return textStyle(known != textStyleHandles_.end() ? known->second : handle);
    }

    static geo::Vec2 point(const DRW_Coord& c) { return geo::Vec2{c.x, c.y}; }

    /// Once the linetypes and layers are in the drawing.
    [[nodiscard]] std::vector<model::LayerState> layerStates(const model::Document& doc) const {
        std::vector<model::LayerState> out;
        for (const auto& raw : raw_.layerStates) {
            model::LayerState state{raw.name, raw.description, doc.layers().front().id, {}};
            if (const auto* active = doc.findLayerByName(raw.active)) {
                state.active = active->id;
            }
            for (const auto& saved : raw.layers) {
                const auto known = layerHandles_.find(saved.layer);
                const auto* now = known != layerHandles_.end() ? doc.findLayer(known->second) : nullptr;
                if (now == nullptr) {
                    continue;
                }
                model::Layer layer = *now;
                layer.visible = (saved.flags & 1) == 0;
                layer.frozen = (saved.flags & 2) != 0;
                layer.locked = (saved.flags & 4) != 0;
                layer.printed = (saved.flags & 8) != 0;
                layer.color = saved.trueColor ? fromTrueColor(*saved.trueColor) : aciToRgb(saved.aci);
                layer.lineweight = std::ranges::contains(model::kLineweights, saved.lineweight)
                    ? model::Lineweight{saved.lineweight}
                    : model::Lineweight::standard();
                const auto line = linetypeHandles_.find(saved.linetype);
                const auto* linetype = line != linetypeHandles_.end() ? doc.findLinetypeByName(line->second) : nullptr;
                layer.linetype = linetype != nullptr ? linetype->id : model::LinetypeId::continuous();
                state.layers.push_back(std::move(layer));
            }
            out.push_back(std::move(state));
        }
        return out;
    }

    model::LayerId upsertLayer(model::Layer layer) {
        if (const auto it = layerIndex_.find(layer.name); it != layerIndex_.end()) {
            layer.id = layers_[it->second].id;
            layers_[it->second] = std::move(layer);
            return layers_[it->second].id;
        }
        // "0" always gets id 1, like in a new PongoCAD drawing.
        layer.id = model::LayerId{layer.name == "0" ? 1 : nextLayerId_++};
        layerIndex_.emplace(layer.name, layers_.size());
        layers_.push_back(std::move(layer));
        return layers_.back().id;
    }

    /// DXF lets an entity name a layer that is missing from the layer table.
    model::LayerId layerFor(const std::string& name) {
        const std::string key = name.empty() ? "0" : name;
        if (const auto it = layerIndex_.find(key); it != layerIndex_.end()) {
            return layers_[it->second].id;
        }
        model::Layer created;
        created.name = key;
        created.color = aciToRgb(7);
        return upsertLayer(std::move(created));
    }

    /// `linked`: follows the objects it is on, as do those we marked.
    void addFilled(const DRW_Trace& data, const char* name) {
        if (auto area = geo::solidFill({point(data.basePoint), point(data.secPoint), point(data.thirdPoint), point(data.fourPoint)})) {
            add(data, std::move(*area));
        } else {
            skip(name);
        }
    }

    void add(const DRW_Entity& e, model::EntityGeometry geometry, bool linked = false) {
        if (inBlock_ && !collecting_ && sheet_.empty()) {
            return;
        }
        PendingEntity pending{
            std::move(geometry), layerFor(e.layer), entityColor(e),
            e.lineType, fromDxfWeight(e.lWeight), e.ltypeScale > 0.0 ? e.ltypeScale : 1.0, {}, handleOf(e)
        };
        if (const auto own = raw_.annotations.objects.find(handleOf(e)); own != raw_.annotations.objects.end()) {
            if (auto* annotation = model::annotationOf(pending.geometry)) {
                *annotation = own->second;
            }
        }
        pending.linked = linked || (model::canBeLinked(pending.geometry) && isMarked(e, kLinkedMark));
        pending.ordered = isMarked(e, kOrderedMark);
        pending.hyperlink = hyperlinkOf(e);
        pending.data = objectDataOf(e);
        if (std::holds_alternative<geo::Dimension>(pending.geometry)) {
            pending.lengthFactor = ownLengthFactor(e);
        }
        if (!collecting_) {
            if (!sheet_.empty()) {
                pending.sheet = sheet_;
            } else if (!inModelSpace(e)) {
                pending.sheet = kPaperSpace;
            }
            entities_.push_back(std::move(pending));
            return;
        }
        // Linetypes and weights have no "ByBlock" of their own here. The
        // layer is the closest: on layer "0" it is that of the insert.
        if (sameName(pending.linetype, "BYBLOCK")) {
            pending.linetype = "BYLAYER";
        }
        if (e.lWeight == DRW_LW_Conv::widthByBlock) {
            pending.lineweight = model::Lineweight::byLayer();
        }
        blocks_.back().entities.push_back(std::move(pending));
    }

    /// The layouts that have objects, by the names of their blocks. Moves
    /// those objects from the printable area to the corner of the sheet.
    std::vector<std::pair<std::string, model::SpaceId>> defineLayouts(model::Document& doc) {
        std::vector<std::pair<std::string, model::SpaceId>> spaces;
        std::vector<model::Layout> layouts;
        const auto define = [&](const std::string& block, const RawLayout* raw) {
            const auto onIt = [&](const PendingEntity& e) { return sameName(e.sheet, block); };
            const bool known = std::ranges::any_of(spaces, [&](const auto& s) { return sameName(s.first, block); });
            if (block.empty() || known || std::ranges::none_of(entities_, onIt)) {
                return;
            }
            auto layout = doc.makeLayout();
            if (raw != nullptr) {
                const bool taken = std::ranges::any_of(layouts, [&](const auto& l) { return sameName(l.name, raw->name); });
                if (!raw->name.empty() && !taken) {
                    layout.name = raw->name;
                }
                if (raw->width > 0.0 && raw->height > 0.0) {
                    layout.width = raw->quarterTurns % 2 == 0 ? raw->width : raw->height;
                    layout.height = raw->quarterTurns % 2 == 0 ? raw->height : raw->width;
                }
                const auto turns = static_cast<std::size_t>(raw->quarterTurns);
                const geo::Vec2 corner{raw->margins[turns], raw->margins[(turns + 1) % 4]};
                if (const double widest = std::ranges::max(raw->margins); widest > 0.0) {
                    layout.margin = widest;
                }
                layout.monochrome = raw->monochrome;
                constexpr double kInch = 25.4;
                for (auto& pending : entities_) {
                    if (onIt(pending)) {
                        if (raw->inches) {
                            pending.geometry = model::scaleGeometry(pending.geometry, {}, kInch);
                        }
                        pending.geometry = model::translateGeometry(pending.geometry, corner);
                    }
                }
            }
            spaces.emplace_back(block, layout.id);
            layouts.push_back(std::move(layout));
            doc.setLayouts(layouts);
        };
        std::ranges::stable_sort(raw_.layouts, {}, &RawLayout::order);
        for (const auto& raw : raw_.layouts) {
            const auto record = std::ranges::find(raw_.blockRecords, raw.block, &RawBlockRecord::handle);
            if (record != raw_.blockRecords.end()) {
                define(record->name, &raw);
            }
        }
        for (std::size_t i = 0; i < entities_.size(); ++i) { // files without LAYOUT objects
            define(std::string{entities_[i].sheet}, nullptr);
        }
        return spaces;
    }

    static constexpr std::string_view kHelperLayer = "Construction";
    /// Turned off: for lines that only constraints need.
    static model::LayerId helperLayer(model::Document& doc) {
        if (const auto* known = doc.findLayerByName(kHelperLayer)) {
            return known->id;
        }
        const auto id = doc.addLayer(std::string{kHelperLayer}, {128, 128, 128});
        auto layer = *doc.findLayer(id);
        layer.visible = false;
        doc.updateLayer(layer);
        return id;
    }

    /// Adds the named block to the document, those inside it first. False if
    /// the file has no such block or it cannot be drawn.
    bool defineBlock(model::Document& doc, const std::string& name, int depth = 0) {
        if (doc.findBlock(name)) {
            return true;
        }
        const auto it = std::ranges::find_if(blocks_, [&](const PendingBlock& b) { return !b.used && sameName(b.name, name); });
        constexpr int kDeepest = 64;
        if (it == blocks_.end() || depth > kDeepest) {
            return false;
        }
        it->used = true;
        std::vector<model::Entity> entities;
        std::vector<std::uint64_t> handles;
        const auto dynamic = raw_.dynamics.blocks.find(it->name);
        const auto* looks = dynamic != raw_.dynamics.blocks.end() && !dynamic->second.behavior.looks.empty() ? &dynamic->second : nullptr;
        for (auto& pending : it->entities) {
            const bool ofFile = dynamic != raw_.dynamics.blocks.end();
            if (ofFile && dynamic->second.helpers.contains(pending.handle)) {
                pending.layer = helperLayer(doc);
            } else if ((looks == nullptr && raw_.dynamics.hidden.contains(pending.handle))
                       || (ofFile && dynamic->second.signs.contains(pending.handle))) {
                continue;
            }
            showOwnValues(doc, pending, depth + 1);
            if (auto* insert = std::get_if<model::Insert>(&pending.geometry);
                insert != nullptr && !(defineBlock(doc, insert->blockName(), depth + 1) && resolveInsert(doc, *insert))) {
                skip(std::string{shown("INSERT (missing block)")});
                continue;
            }
            entities.push_back(model::Entity{
                {}, pending.layer, pending.color, std::move(pending.geometry),
                linetypeId(doc, pending.linetype), pending.lineweight, pending.linetypeScale, {}
            });
            entities.back().ordered = pending.ordered;
            entities.back().hyperlink = pending.hyperlink;
            entities.back().data = pending.data;
            entities.back().id = model::EntityId{entities.size()};
            if (looks != nullptr) {
                entities.back().hiddenIn = looks->hiddenIn(pending.handle);
            }
            handles.push_back(pending.handle);
        }
        auto traits = traitsOf(it->name);
        if (dynamic != raw_.dynamics.blocks.end()) {
            if (auto behavior = withFrames(dynamic->second, entities, handles)) {
                traits.behavior = std::move(*behavior);
            } else { // an ordinary block has just the look shown
                std::vector<model::Entity> seen;
                for (std::size_t i = 0; i < entities.size(); ++i) {
                    if (!raw_.dynamics.hidden.contains(handles[i])) {
                        seen.push_back(std::move(entities[i]));
                        seen.back().hiddenIn = 0;
                    }
                }
                entities = std::move(seen);
            }
        }
        return doc.defineBlock(model::makeBlock(it->name, it->base, std::move(entities), std::move(traits)));
    }

    /// The number of the look that one of the rows with these names shows.
    static std::optional<std::size_t> lookOfRow(const model::BlockBehavior& behavior, const std::vector<std::string>& names) {
        for (std::size_t i = 0; i < std::min(names.size(), behavior.choices.size()); ++i) {
            const auto& rows = behavior.choices[i].rows;
            const auto row = std::ranges::find(rows, names[i], &model::BlockChoice::Row::name);
            const auto look = row != rows.end() ? std::ranges::find(behavior.looks.all, row->look, &model::BlockLooks::Look::bit)
                                                : behavior.looks.all.end();
            if (look != behavior.looks.all.end()) {
                return static_cast<std::size_t>(look - behavior.looks.all.begin());
            }
        }
        return std::nullopt;
    }

    /// Makes an insert of a changed copy one of the dynamic block again, as long
    /// as it looks the same that way.
    void showOwnValues(model::Document& doc, PendingEntity& pending, int depth = 0) {
        auto* insert = std::get_if<model::Insert>(&pending.geometry);
        const auto own = insert != nullptr ? raw_.dynamics.inserts.find(pending.handle) : raw_.dynamics.inserts.end();
        if (own == raw_.dynamics.inserts.end() || !defineBlock(doc, own->second.block, depth)) {
            return;
        }
        const auto block = doc.findBlock(own->second.block);
        const auto& behavior = block->traits.behavior;
        const auto& known = behavior.looks.all;
        const auto found = std::ranges::find(known, own->second.look, &model::BlockLooks::Look::name);
        const auto copy = std::ranges::find_if(blocks_, [&](const PendingBlock& b) { return sameName(b.name, insert->blockName()); });
        if (behavior.empty() || copy == blocks_.end() || copy->used) {
            return;
        }
        auto look = found != known.end() ? static_cast<std::size_t>(found - known.begin()) : 0;
        if (!known.empty() && !own->second.look.empty() && found == known.end()) {
            // A look renamed since: the row of a table may tell which it was.
            look = lookOfRow(behavior, own->second.rows).value_or(0);
        }
        const auto values = model::valuesShownAs(behavior.workingIn(known.empty() ? 0U : known[look].bit), own->second.shown);
        const auto made = values ? model::withLook(model::withValues(block, *values), look) : nullptr;
        if (!made) {
            return;
        }
        const auto boxOf = [](const auto& entities) {
            geo::BoundingBox box;
            for (const auto& e : entities) {
                // The others are measured with fonts and styles.
                if (std::holds_alternative<geo::LineSegment>(e.geometry) || std::holds_alternative<geo::Polyline>(e.geometry)
                    || std::holds_alternative<geo::Circle>(e.geometry) || std::holds_alternative<geo::Arc>(e.geometry)) {
                    const auto its = model::Entity{{}, {}, {}, e.geometry, {}, {}, 1.0, {}}.boundingBox();
                    box.expandToInclude(its.min);
                    box.expandToInclude(its.max);
                }
            }
            return box;
        };
        auto seen = made->entities;
        const auto* helpers = doc.findLayerByName(kHelperLayer); // the copy has them hidden
        std::erase_if(seen, [&](const model::Entity& e) { return made->hides(e) || (helpers != nullptr && e.layerId == helpers->id); });
        const auto here = boxOf(seen);
        auto shown = copy->entities;
        std::erase_if(shown, [&](const PendingEntity& e) { return raw_.dynamics.hidden.contains(e.handle); });
        const auto there = boxOf(shown);
        const double slack = 1e-4 * std::max({1.0, there.width(), there.height()});
        if (here.isValid() == there.isValid()
            && (!here.isValid() || (here.min.distanceTo(there.min) < slack && here.max.distanceTo(there.max) < slack))) {
            insert->block = made;
        }
    }

    [[nodiscard]] model::BlockTraits traitsOf(const std::string& name) const {
        model::BlockTraits out;
        if (const auto record = std::ranges::find(raw_.blockRecords, name, &RawBlockRecord::name); record != raw_.blockRecords.end()) {
            out = record->traits;
        }
        out.annotative = raw_.annotations.blocks.contains(name);
        const auto told = std::ranges::find(raw_.blockDescriptions, name, &std::pair<std::string, std::string>::first);
        if (told != raw_.blockDescriptions.end()) {
            out.description = told->second;
        }
        const auto file = std::ranges::find(raw_.references, name, &std::pair<std::string, std::string>::first);
        if (file != raw_.references.end()) {
            out.file = file->second;
        }
        return out;
    }

    static model::LinetypeId linetypeId(const model::Document& doc, const std::string& name) {
        if (sameName(name, "BYLAYER") || name.empty()) {
            return model::LinetypeId::byLayer();
        }
        const auto* linetype = doc.findLinetypeByName(name);
        return linetype != nullptr ? linetype->id : model::LinetypeId::continuous();
    }

    /// The parts every DIMENSION has. The style is only named here: the
    /// document fills in its values from the table.
    [[nodiscard]] geo::Dimension dimension(const DRW_Dimension& data, geo::DimensionKind kind) const {
        geo::Dimension d;
        d.kind = kind;
        d.style.name = data.getStyle();
        if (const auto level = raw_.dimensionLevels.find(handleOf(data)); level != raw_.dimensionLevels.end()) {
            d.level = level->second;
        }
        d.text = plainFromMText(data.getText());
        if (d.text == "<>" || raw_.dynamics.drawing.named.contains(handleOf(data))) { // which has the name of its constraint
            d.text.clear();
        }
        if (data.getDir() != 0.0) {
            d.textAngle = (d.level + geo::Angle::fromDegrees(data.getDir())).normalizedTwoPi();
        }
        if (const auto gaps = raw_.breaks.find(handleOf(data)); gaps != raw_.breaks.end()) {
            d.breaks = gaps->second;
        }
        return d;
    }

    /// The extension lines lead to the point of the dimension line. AutoCAD
    /// tells of a slant only by this point; in other files it may be any point
    /// of the line, and then the text is elsewhere.
    static void slant(geo::Dimension& d, const DRW_Dimension& data, double oblique) {
        const auto way = d.linePoint - d.second;
        const auto axis = d.kind == geo::DimensionKind::Aligned ? (d.second - d.first).angle() : d.rotation;
        const auto along = geo::Vec2::fromPolar(1.0, axis);
        const double aside = way.dot(along);
        if (geo::isClose(aside, 0.0, 1e-6)) {
            if (oblique != 0.0) {
                d.slantTo(axis + geo::Angle::fromDegrees(oblique));
            }
            return;
        }
        const auto middle = geo::midpoint(d.first, d.second);
        const double wanted = middle.dot(along) + (d.linePoint - middle).dot(along.perpCcw()) * aside / way.dot(along.perpCcw());
        if (oblique != 0.0 || geo::isClose(point(data.getTextPoint()).dot(along), wanted, 1e-4)) {
            d.slantTo(way.angle());
        }
    }

    void addDimension(const DRW_Dimension& data, geo::Dimension d) {
        // Radii are always placed by their text, others when moved by hand.
        constexpr int kTextMoved = 128;
        if (d.isRadial() || (data.type & kTextMoved) != 0 || ownTextPlace(data)) {
            d.placeText(point(data.getTextPoint()));
        }
        add(data, std::move(d));
    }

    /// The styles of the file replace the default one. "Standard", which every
    /// file has, is kept only when something uses it.
    void setDimensionStyles(model::Document& doc) {
        const auto usedBy = [](const std::vector<PendingEntity>& entities, const std::string& name) {
            return std::ranges::any_of(entities, [&](const PendingEntity& e) {
                const auto* d = std::get_if<geo::Dimension>(&e.geometry);
                return d != nullptr && sameName(d->style.name, name);
            });
        };
        const auto used = [&](const std::string& name) {
            return sameName(name, activeDimensionStyle_) || usedBy(entities_, name)
                || std::ranges::any_of(blocks_, [&](const PendingBlock& b) { return usedBy(b.entities, name); });
        };
        model::DimensionStyles table;
        table.styles.clear();
        for (auto& style : dimensionStyles_) {
            if (sameName(style.name, "Standard") && !used(style.name)) {
                continue;
            }
            const auto known = std::ranges::find_if(table.styles, [&](const auto& s) { return sameName(s.name, style.name); });
            if (known != table.styles.end()) {
                *known = std::move(style);
            } else {
                table.styles.push_back(std::move(style));
            }
        }
        if (table.styles.empty()) {
            return; // the document keeps ISO-25
        }
        const auto active = std::ranges::find_if(
            table.styles, [this](const auto& s) { return sameName(s.name, activeDimensionStyle_); }
        );
        if (active != table.styles.end()) {
            table.current = static_cast<std::size_t>(active - table.styles.begin());
        }
        doc.setDimensionStyles(std::move(table));
    }

    /// Our files have them, the current one first. In others new leaders look
    /// like those of the current dimension style.
    void setMultilineStyles(model::Document& doc) {
        model::MultilineStyles table{{}, 0};
        for (auto& raw : raw_.multilines.styles) {
            if (std::ranges::any_of(table.styles, [&](const auto& s) { return sameName(s.name, raw.style.name); })) {
                continue;
            }
            for (std::size_t i = 0; i < raw.style.elements.size(); ++i) {
                raw.style.elements[i].linetype = linetypeId(doc, raw.linetypes[i]);
            }
            if (sameName(raw.style.name, raw_.multilines.current)) {
                table.current = table.styles.size();
            }
            table.styles.push_back(std::move(raw.style));
        }
        if (!table.styles.empty()) {
            doc.setMultilineStyles(std::move(table));
        }
    }

    void setLeaderStyles(model::Document& doc) {
        model::LeaderStyles table{std::move(leaderStyles_), 0};
        if (!ownLeaderStyles_) {
            const auto first = geo::firstLeaderStyle(doc.currentDimensionStyle());
            const auto known = std::ranges::find_if(table.styles, [&](const auto& s) { return sameName(s.name, first.name); });
            if (known != table.styles.end()) {
                table.current = static_cast<std::size_t>(known - table.styles.begin());
            } else {
                table.styles.insert(table.styles.begin(), first);
            }
        }
        doc.setLeaderStyles(std::move(table));
    }

    /// The boundary path as one closed polyline; nullopt when it makes no sense.
    /// `splines` are those of the whole hatch: libdxfrw only tells where one is.
    static std::optional<geo::Polyline> hatchLoop(
        const DRW_HatchLoop& loop,
        const std::vector<geo::Spline>& splines,
        std::size_t& splinesSeen
    ) {
        geo::Polyline outline;
        outline.closed = true;
        std::vector<geo::Polyline> sides;
        for (const auto& object : loop.objlist) {
            switch (object->eType) {
                case DRW::LWPOLYLINE:
                    for (const auto& v : static_cast<const DRW_LWPolyline&>(*object).vertlist) {
                        outline.vertices.emplace_back(geo::Vec2{v->x, v->y}, v->bulge);
                    }
                    if (outline.vertices.size() > 2 && distance(outline.vertices.front(), outline.vertices.back()) <= 1e-9) {
                        outline.vertices.pop_back();
                    }
                    return outline;
                case DRW::LINE: {
                    const auto& line = static_cast<const DRW_Line&>(*object);
                    sides.push_back(*model::boundaryCurve(geo::LineSegment{point(line.basePoint), point(line.secPoint)}));
                    break;
                }
                case DRW::ARC: {
                    const auto& arc = static_cast<const DRW_Arc&>(*object);
                    // The angles of a clockwise arc are measured clockwise.
                    const bool clockwise = arc.isccw == 0;
                    const geo::Circle whole{point(arc.basePoint), arc.radious};
                    if (geo::isClose(std::abs(arc.endangle - arc.staangle), geo::kTwoPi, 1e-6)) {
                        sides.push_back(*model::boundaryCurve(whole));
                        break;
                    }
                    sides.push_back(*model::boundaryCurve(geo::Arc{
                        whole.center, whole.radius,
                        geo::Angle::fromRadians(clockwise ? -arc.endangle : arc.staangle).normalizedTwoPi(),
                        geo::Angle::fromRadians(clockwise ? -arc.staangle : arc.endangle).normalizedTwoPi()
                    }));
                    break;
                }
                case DRW::ELLIPSE: {
                    const auto& e = static_cast<const DRW_Ellipse&>(*object);
                    geo::Ellipse ellipse{point(e.basePoint), point(e.secPoint), e.ratio, {}, {}};
                    if (ellipse.majorAxis.length() <= 0.0 || ellipse.ratio <= 0.0) {
                        return std::nullopt;
                    }
                    if (!geo::isClose(std::abs(e.endparam - e.staparam), geo::kTwoPi, 1e-6)) {
                        ellipse.startParam = geo::Angle::fromRadians(e.staparam);
                        ellipse.endParam = geo::Angle::fromRadians(e.endparam);
                    }
                    // libdxfrw drops the direction flag. A clockwise arc has
                    // its parameters measured clockwise: take whichever
                    // reading joins the side before.
                    auto turned = ellipse;
                    turned.startParam = geo::Angle::fromRadians(-e.endparam);
                    turned.endParam = geo::Angle::fromRadians(-e.staparam);
                    auto side = *model::boundaryCurve(ellipse);
                    auto other = *model::boundaryCurve(turned);
                    if (!ellipse.isFull() && !sides.empty() && gapTo(sides.back(), other) < gapTo(sides.back(), side)) {
                        side = std::move(other);
                    }
                    sides.push_back(std::move(side));
                    break;
                }
                case DRW::SPLINE: {
                    if (splinesSeen >= splines.size() || !splines[splinesSeen].isValid()) {
                        return std::nullopt;
                    }
                    sides.push_back(splines[splinesSeen++].toArcs());
                    break;
                }
                default:
                    return std::nullopt;
            }
        }
        if (sides.size() == 1 && sides.front().closed) {
            return std::move(sides.front());
        }
        // Chain the sides, turning round those stored the other way.
        for (std::size_t i = 0; i < sides.size(); ++i) {
            auto& side = sides[i];
            const bool turn = i > 0
                ? distance(outline.vertices.back(), side.vertices.back()) < distance(outline.vertices.back(), side.vertices.front())
                : sides.size() > 1 && endGap(side.vertices.front(), sides[1]) < endGap(side.vertices.back(), sides[1]);
            if (turn) {
                side = reversed(side);
            }
            if (i > 0) {
                outline.vertices.pop_back(); // the end of the side before
            }
            outline.vertices.insert(outline.vertices.end(), side.vertices.begin(), side.vertices.end());
        }
        if (outline.vertices.size() > 2
            && distance(outline.vertices.front(), outline.vertices.back()) <= 1e-6) {
            outline.vertices.pop_back();
        }
        return outline;
    }

    static double distance(const geo::PolylineVertex& a, const geo::PolylineVertex& b) {
        return a.position.distanceTo(b.position);
    }
    /// From a point to the nearer end of an open curve.
    static double endGap(const geo::PolylineVertex& v, const geo::Polyline& curve) {
        return std::min(distance(v, curve.vertices.front()), distance(v, curve.vertices.back()));
    }
    static double gapTo(const geo::Polyline& a, const geo::Polyline& b) {
        return std::min(endGap(a.vertices.front(), b), endGap(a.vertices.back(), b));
    }
    static geo::Polyline reversed(const geo::Polyline& open) {
        geo::Polyline out;
        const std::size_t n = open.vertices.size();
        for (std::size_t i = n; i-- > 0;) {
            out.vertices.emplace_back(open.vertices[i].position, i > 0 ? -open.vertices[i - 1].bulge : 0.0);
        }
        return out;
    }

    /// The object read just before, if it is a region.
    void addPolylineEntity(const DRW_Entity& e, geo::Polyline polyline, const char* typeName) {
        if (polyline.vertices.size() < 2) {
            skip(typeName);
            return;
        }
        add(e, std::move(polyline));
    }

    /// `leader` with `note` as its text; nullopt when the note would move or
    /// look different, as it may in files of other programs.
    static std::optional<geo::Leader> withNote(geo::Leader leader, const geo::Text& note, bool hooked) {
        if (note.widthFactor || note.oblique) {
            return std::nullopt;
        }
        leader.text = note.content;
        leader.rotation = note.rotation;
        const auto fits = [&](const geo::Leader& candidate) {
            const auto shown = candidate.parts().text;
            const bool sameSides = shown.alignH == note.alignH || note.content.find('\n') == std::string::npos;
            return sameSides && shown.style.name == note.style.name
                && std::abs(shown.height - note.height) <= 1e-6 * note.height
                && distance(shown.frameCenter(), note.frameCenter()) <= 0.25 * note.height;
        };
        // Our files, and some others, end with the line by the text.
        if (auto shorter = leader; shorter.points.size() > 2) {
            const auto end = shorter.points.back();
            shorter.points.pop_back();
            if (distance(shorter.landingEnd(), end) <= 1e-6 * note.height && fits(shorter)) {
                return shorter;
            }
        }
        // Without an arrow there is no such line.
        return (hooked || leader.style.arrowSize == 0.0) && fits(leader) ? std::optional{std::move(leader)} : std::nullopt;
    }

    /// For tables of other programs, which keep their styles elsewhere.
    static void styleFromPicture(geo::Table& table, const std::vector<const geo::Text*>& texts, bool lines) {
        if (texts.empty()) {
            return;
        }
        auto& style = table.style;
        style.textStyle = texts.back()->style; // cells come after the title
        style.name = "Tabela " + style.textStyle.name;
        style.dataHeight = style.headerHeight = texts.back()->height;
        style.titleHeight = table.title ? texts.front()->height : style.dataHeight;
        style.margin = 0.4 * style.dataHeight;
        style.align = table.align.value_or(texts.back()->alignH);
        table.align.reset();
        if (!lines) {
            style.borders = geo::TableBorders::None;
        }
        // A row of centred or higher texts above other ones names the columns.
        const std::size_t row = table.title ? 1 : 0;
        if (row + 1 >= table.rows.size()) {
            return;
        }
        const double top = table.title ? -table.rows.front() : 0.0;
        const double bottom = top - table.rows[row];
        std::vector<const geo::Text*> names;
        std::ranges::copy_if(texts, std::back_inserter(names), [&](const geo::Text* text) {
            const double y = text->frameCenter().y;
            return y < top && y > bottom;
        });
        const auto differs = [&](const geo::Text* text) {
            return text->alignH == geo::TextAlignH::Center
                && (style.align != geo::TextAlignH::Center || !geo::isClose(text->height, style.dataHeight, 1e-6));
        };
        if (!names.empty() && names.size() < texts.size() && std::ranges::all_of(names, differs)) {
            table.header = true;
            style.headerHeight = names.front()->height;
        }
    }

    /// Styles by name; two of the same name and different values both stay.
    void keepTableStyle(geo::TableStyle& style) {
        const auto name = style.name;
        for (int n = 2;; ++n) {
            const auto known = std::ranges::find_if(tableStyles_, [&](const auto& s) { return sameName(s.name, style.name); });
            if (known == tableStyles_.end()) {
                tableStyles_.push_back(style);
                return;
            }
            if (style.name = known->name; style == *known) {
                return;
            }
            style.name = std::format("{} ({})", name, n);
        }
    }

    /// The table that `insert` of a block with its picture stands for; nullopt
    /// when it would look different, as after a change in another program.
    [[nodiscard]] std::optional<geo::Table> tableOf(
        const PackedTable& packed, const model::Insert& insert, const PendingBlock& block
    ) const {
        if (!geo::isClose(insert.scaleX, insert.scaleY, 1e-9 * std::abs(insert.scaleX)) || insert.scaleX <= 0.0) {
            return std::nullopt;
        }
        geo::Table table = packed.table;
        table.style.textStyle = textStyle(packed.table.style.textStyle.name);
        for (auto& cell : table.cells) {
            cell = plainFromMText(cell);
        }
        const auto letters = [](const std::string& text) {
            std::string out;
            std::ranges::copy_if(text, std::back_inserter(out), [](char c) { return static_cast<unsigned char>(c) > 0x20; });
            return out;
        };
        std::vector<const geo::Text*> texts;
        std::vector<std::string> shown;
        geo::BoundingBox frame;
        for (const auto& e : block.entities) {
            if (const auto* text = std::get_if<geo::Text>(&e.geometry)) {
                texts.push_back(text);
                shown.push_back(letters(text->content));
            } else if (const auto* line = std::get_if<geo::LineSegment>(&e.geometry)) {
                frame.expandToInclude(line->boundingBox());
            } else if (const auto* outline = std::get_if<geo::Polyline>(&e.geometry)) {
                frame.expandToInclude(outline->boundingBox());
            }
        }
        if (!packed.styled) {
            styleFromPicture(table, texts, frame.isValid());
        }
        if (!table.isValid()) {
            return std::nullopt;
        }
        std::vector<std::string> expected;
        for (const auto parts = table.parts(); const auto& text : parts.texts) {
            expected.push_back(letters(text.content));
        }
        std::ranges::sort(shown);
        std::ranges::sort(expected);
        const double off = table.textHeight();
        const auto box = geo::BoundingBox::fromTwoPoints({0.0, 0.0}, {table.width(), -table.height()});
        const bool moved = frame.isValid() && (distance(frame.min, box.min) > off || distance(frame.max, box.max) > off);
        if (shown != expected || moved) {
            return std::nullopt;
        }
        table.position = -block.base;
        const auto scaled = model::rotateGeometry(
            model::scaleGeometry(table, {0.0, 0.0}, insert.scaleX), {0.0, 0.0}, insert.rotation
        );
        return std::get<geo::Table>(model::translateGeometry(scaled, insert.position));
    }

    /// Turns inserts back into tables and drops the blocks only they used.
    void makeTables() {
        std::set<std::string> pictures;
        const auto make = [&](std::vector<PendingEntity>& entities) {
            for (auto& e : entities) {
                const auto* insert = std::get_if<model::Insert>(&e.geometry);
                if (insert == nullptr || !e.table) {
                    continue;
                }
                const std::string name = insert->blockName();
                const auto block = std::ranges::find_if(blocks_, [&](const auto& b) { return sameName(b.name, name); });
                if (block == blocks_.end()) {
                    continue;
                }
                if (auto table = tableOf(*e.table, *insert, *block)) {
                    keepTableStyle(table->style);
                    e.geometry = std::move(*table);
                    pictures.insert(name);
                }
            }
        };
        make(entities_);
        for (auto& block : blocks_) {
            make(block.entities);
        }
        const auto shows = [](const std::vector<PendingEntity>& entities, const std::string& name) {
            return std::ranges::any_of(entities, [&](const PendingEntity& e) {
                const auto* insert = std::get_if<model::Insert>(&e.geometry);
                return insert != nullptr && sameName(insert->blockName(), name);
            });
        };
        for (const auto& name : pictures) {
            const bool used = shows(entities_, name)
                || std::ranges::any_of(blocks_, [&](const auto& b) { return shows(b.entities, name); });
            if (!used && name.starts_with('*')) {
                std::erase_if(blocks_, [&](const auto& b) { return sameName(b.name, name); });
            }
        }
    }

    /// Puts the objects in the order in which AutoCAD draws them, where the file tells it.
    void sortAsDrawn() {
        const auto keyOf = [this](const PendingEntity& e) {
            const auto known = raw_.sortHandles.find(e.handle);
            return known != raw_.sortHandles.end() ? known->second : e.handle;
        };
        /// Those that are not `wanted` stay where they are.
        const auto sort = [&](std::vector<PendingEntity>& entities, const auto& wanted) {
            std::vector<std::size_t> at;
            std::vector<PendingEntity> sorted;
            for (std::size_t i = 0; i < entities.size(); ++i) {
                if (wanted(entities[i])) {
                    at.push_back(i);
                    sorted.push_back(std::move(entities[i]));
                }
            }
            std::ranges::stable_sort(sorted, {}, keyOf);
            for (std::size_t i = 0; i < at.size(); ++i) {
                const bool hatch = std::holds_alternative<geo::Hatch>(sorted[i].geometry);
                sorted[i].ordered = sorted[i].ordered || hatch;
                entities[at[i]] = std::move(sorted[i]);
            }
        };
        for (const auto& [handle, name, traits] : raw_.blockRecords) {
            if (!std::ranges::contains(raw_.sortedRecords, handle)) {
                continue;
            }
            if (sameName(name, "*Model_Space")) {
                sort(entities_, [](const PendingEntity& e) { return e.sheet.empty(); });
                continue;
            }
            sort(entities_, [&](const PendingEntity& e) { return sameName(e.sheet, name); });
            for (auto& block : blocks_) {
                if (sameName(block.name, name)) {
                    sort(block.entities, [](const PendingEntity&) { return true; });
                }
            }
        }
    }

    /// The outline of a viewport is an object of its own there.
    static void clipViews(std::vector<PendingEntity>& entities) {
        std::vector<std::uint64_t> used;
        for (auto& e : entities) {
            auto* view = std::get_if<model::SheetView>(&e.geometry);
            const auto outline = view != nullptr && e.viewClip != 0 ? std::ranges::find(entities, e.viewClip, &PendingEntity::handle) : entities.end();
            if (outline == entities.end()) {
                continue;
            }
            const auto corners = model::outlineOf(outline->geometry);
            if (geo::isSimpleOutline(corners)) {
                *view = view->clippedTo(corners);
                used.push_back(e.viewClip);
            }
        }
        std::erase_if(entities, [&](const PendingEntity& e) { return e.handle != 0 && std::ranges::contains(used, e.handle); });
    }

    /// After joinNotes(): the lines of ours that end at the same text.
    static void joinBranches(std::vector<PendingEntity>& entities) {
        std::vector<bool> joined(entities.size());
        std::optional<std::size_t> main;
        for (std::size_t i = 0; i < entities.size(); ++i) {
            const auto* line = std::get_if<geo::Leader>(&entities[i].geometry);
            if (line == nullptr) {
                continue;
            }
            if (!entities[i].branch) {
                main = i;
                continue;
            }
            if (!main || entities[*main].sheet != entities[i].sheet) {
                continue;
            }
            auto& whole = std::get<geo::Leader>(entities[*main].geometry);
            if (geo::areClose(whole.points.back(), line->points.back(), 1e-6)) {
                whole.branches.emplace_back(line->points.begin(), line->points.end() - 1);
                joined[i] = true;
            }
        }
        std::size_t i = 0;
        std::erase_if(entities, [&](const PendingEntity&) { return joined[i++]; });
    }

    /// Joins leaders with the MTEXT they point at.
    static void joinNotes(std::vector<PendingEntity>& entities) {
        std::unordered_map<std::uint64_t, std::size_t> texts;
        for (std::size_t i = 0; i < entities.size(); ++i) {
            if (entities[i].handle != 0 && std::holds_alternative<geo::Text>(entities[i].geometry)) {
                texts.emplace(entities[i].handle, i);
            }
        }
        std::vector<bool> joined(entities.size());
        for (auto& e : entities) {
            auto* leader = std::get_if<geo::Leader>(&e.geometry);
            const auto it = leader != nullptr && e.note != 0 ? texts.find(e.note) : texts.end();
            if (it == texts.end() || joined[it->second]) {
                continue;
            }
            const auto& note = entities[it->second];
            const auto& text = std::get<geo::Text>(note.geometry);
            if (note.sheet != e.sheet || note.layer != e.layer || note.color != e.color || text.attribute) {
                continue;
            }
            if (auto whole = withNote(*leader, text, e.hooked)) {
                *leader = std::move(*whole);
                joined[it->second] = true;
            }
        }
        std::size_t i = 0;
        std::erase_if(entities, [&](const PendingEntity&) { return joined[i++]; });
        joinBranches(entities);
    }

    /// Values follow the INSERT they belong to.
    void addAttributeValue(const PackedAttribute& attribute) {
        auto& entities = collecting_ ? blocks_.back().entities : entities_;
        const std::size_t copies = std::min(insertCopies_, entities.size());
        for (std::size_t i = entities.size() - copies; i < entities.size(); ++i) {
            if (auto* insert = std::get_if<model::Insert>(&entities[i].geometry)) {
                model::setAttributeValue(*insert, plainFromText(attribute.tag), plainFromText(attribute.value));
            }
        }
    }

    /// Reports and drops the values that `block` has no place for.
    void matchAttributes(model::Insert& insert, const model::BlockDefinition& block) {
        const auto definitions = model::attributesOf(block);
        std::erase_if(insert.attributes, [&](const model::AttributeValue& value) {
            const bool known = std::ranges::any_of(definitions, [&](const auto* d) { return sameName(d->content, value.tag); });
            if (!known) {
                skip(std::string{shown("ATTRIB (not defined in the block)")});
            }
            return !known;
        });
    }

    /// Looks for the block and drops the values it has no place for.
    bool resolveInsert(const model::Document& doc, model::Insert& insert) {
        const auto block = doc.findBlock(insert.blockName());
        if (block) {
            matchAttributes(insert, *block);
        }
        return block != nullptr;
    }

    void addTextEntity(const DRW_Entity& e, model::EntityGeometry geometry, const char* typeName) {
        const auto& text = std::get<geo::Text>(geometry);
        if (text.height <= 0.0 || text.content.find_first_not_of(" \n") == std::string::npos) {
            skip(typeName);
            return;
        }
        add(e, std::move(geometry));
    }

    void skip(const std::string& typeName) {
        if (inBlock_ && !collecting_ && sheet_.empty()) {
            return;
        }
        ++report_.skippedEntities;
        ++report_.skippedByType[typeName];
    }

    std::vector<model::Layer> layers_;
    std::unordered_map<std::string, std::size_t> layerIndex_;
    std::unordered_map<std::uint64_t, model::LayerId> layerHandles_;
    std::unordered_map<std::uint64_t, std::string> linetypeHandles_;
    model::Document lookTable_; ///< only for the numbers of linetypes
    std::uint64_t nextLayerId_{2};
    std::string activeLayerName_;
    std::vector<model::Linetype> linetypes_;
    std::unordered_map<std::string, std::string> layerLinetypes_;
    double linetypeScale_{1.0};
    model::DrawingUnits units_{.insertUnit = 0}; ///< a file that names no unit has none
    std::string activeLinetype_{"BYLAYER"};
    model::Lineweight activeLineweight_{};
    /// Tables come before entities, so texts find their styles here. Starts
    /// with "Standard" for files without styles.
    model::TextStyles textStyles_;
    std::vector<geo::TableStyle> tableStyles_; ///< of the tables made
    std::string activeTextStyle_;
    std::unordered_map<std::uint32_t, std::string> textStyleHandles_;
    std::vector<geo::DimensionStyle> dimensionStyles_;
    std::string activeDimensionStyle_;
    std::vector<geo::LeaderStyle> leaderStyles_;
    bool ownLeaderStyles_{false}; ///< the file was written with them
    model::PointStyle points_{};
    std::vector<PendingEntity> entities_;
    ImportReport report_;
    std::vector<PendingBlock> blocks_;
    std::unordered_map<std::string, model::BlockPtr> namedBlocks_; ///< empty stand-ins
    std::unordered_map<std::string, std::string> imageFiles_;      ///< by handles of their definitions
    bool inBlock_{false};
    bool collecting_{false}; ///< the contents of this block are kept
    std::vector<RawHatch> rawHatches_;
    std::size_t insertCopies_{0}; ///< objects the last INSERT gave
    std::size_t hatchesSeen_{0};
    RawFile raw_;
    std::size_t viewportsSeen_{0};
    std::size_t blocksSeen_{0};
    std::uint64_t firstHandle_{0}; ///< see RawFile::firstHandles
    std::string sheet_; ///< the paper space block being read
    bool sheetsOwnView_{false}; ///< no viewport of it has been read yet
};

std::string readErrorText(DRW::error error) {
    switch (error) {
        case DRW::BAD_OPEN: return std::string{shown("The DXF file cannot be opened")};
        case DRW::BAD_VERSION: return std::string{shown("Unsupported version of the DXF file")};
        case DRW::BAD_READ_HEADER: return std::string{shown("Damaged header of the DXF file")};
        case DRW::BAD_READ_TABLES: return std::string{shown("Damaged tables in the DXF file")};
        case DRW::BAD_READ_BLOCKS: return std::string{shown("Damaged blocks in the DXF file")};
        case DRW::BAD_READ_ENTITIES: return std::string{shown("Damaged objects in the DXF file")};
        default: return std::string{shown("This is not a valid DXF file")};
    }
}

/// The file without the groups for which `drops(code, value)` is true. ASCII DXF only.
template <typename Drops>
std::string withoutGroups(const std::string& dxf, Drops drops) {
    std::string out;
    out.reserve(dxf.size());
    std::size_t at = 0;
    const auto trimmed = [](std::string_view s) {
        const auto first = s.find_first_not_of(" \t\r\n");
        return first == std::string_view::npos ? std::string_view{}
                                               : s.substr(first, s.find_last_not_of(" \t\r\n") - first + 1);
    };
    const auto nextLine = [&] {
        const auto end = std::min(dxf.find('\n', at), dxf.size() - 1);
        const auto line = std::string_view{dxf}.substr(at, end - at + 1);
        at = end + 1;
        return line;
    };
    while (at < dxf.size()) {
        const auto code = nextLine();
        const auto value = at < dxf.size() ? nextLine() : std::string_view{};
        // Read as libdxfrw does, which takes "01" for 1 and letters for 0.
        if (!drops(std::atoi(std::string{code}.c_str()), trimmed(value))) {
            out += code;
            out += value;
        }
    }
    return out;
}

/// AutoCAD 2018+ appends an "Embedded Object" (group 101) to MTEXT whose
/// groups 10, 11, 40... libdxfrw would take for the text's own. Drops each
/// one, from its 101 to the next group 0.
std::string withoutEmbeddedObjects(const std::string& dxf) {
    return withoutGroups(dxf, [dropping = false](int code, std::string_view value) mutable {
        if (code == 101 && value == "Embedded Object") {
            dropping = true;
        } else if (code == 0) {
            dropping = false;
        }
        return dropping;
    });
}

/// An MTEXT ends its contents with one group 1. At each further one libdxfrw recodes all it has so far once more,
/// so letters outside ASCII grow without end.
std::string withOneTextInEach(const std::string& dxf) {
    return withoutGroups(dxf, [inside = false, seen = false](int code, std::string_view value) mutable {
        if (code == 0) {
            inside = value == "MTEXT";
            seen = false;
        }
        return inside && code == 1 && std::exchange(seen, true);
    });
}

double numberOf(std::string_view value) {
    return std::strtod(std::string{value}.c_str(), nullptr);
}

std::uint64_t handleOf(std::string_view value) {
    std::uint64_t handle = 0;
    std::from_chars(value.data(), value.data() + value.size(), handle, 16);
    return handle;
}

void readRaw(RawViewport& viewport, std::string_view code, std::string_view value) {
    if (code == "45") {
        viewport.viewHeight = numberOf(value);
    } else if (code == "17") {
        viewport.target.x = numberOf(value);
    } else if (code == "27") {
        viewport.target.y = numberOf(value);
    } else if (code == "16") {
        viewport.direction.x = numberOf(value);
    } else if (code == "26") {
        viewport.direction.y = numberOf(value);
    } else if (code == "51") {
        viewport.twist = numberOf(value);
    } else if ((code == "331" || code == "341") && !viewport.flagsSeen) { // later ones are something else
        viewport.frozenLayers.push_back(handleOf(value));
    } else if (code == "340" && viewport.clip == 0) {
        viewport.clip = handleOf(value);
    } else if (code == "90") {
        viewport.flagsSeen = true;
    }
}

void readRaw(RawLayout& layout, std::string_view subclass, std::string_view code, std::string_view value) {
    if (subclass == "AcDbLayout") {
        if (code == "1") {
            layout.name = plainFromText(value);
        } else if (code == "71") {
            layout.order = wholeOf<int>(numberOf(value));
        } else if (code == "330") {
            layout.block = value;
        }
    } else if (subclass == "AcDbPlotSettings") {
        constexpr std::array<std::string_view, 4> kMargins{"40", "41", "42", "43"};
        if (const auto margin = std::ranges::find(kMargins, code); margin != kMargins.end()) {
            layout.margins[static_cast<std::size_t>(margin - kMargins.begin())] = std::max(numberOf(value), 0.0);
        } else if (code == "44") {
            layout.width = numberOf(value);
        } else if (code == "45") {
            layout.height = numberOf(value);
        } else if (code == "72") {
            layout.inches = numberOf(value) == 0.0;
        } else if (code == "73") {
            layout.quarterTurns = std::clamp(wholeOf<int>(numberOf(value)), 0, 3);
        } else if (code == "7") {
            layout.monochrome = value.contains("monochrome");
        }
    }
}

/// Pattern lines (as written: turned and scaled) and spline edges of every
/// HATCH, in file order. libdxfrw skips them.
/// ASCII DXF only.
RawFile rawFileOf(const std::string& dxf) {
    RawFile file;
    auto& all = file.hatches;
    std::size_t at = 0;
    const auto nextLine = [&] {
        const auto end = std::min(dxf.find('\n', at), dxf.size());
        auto line = std::string_view{dxf}.substr(at, end - at);
        at = end + 1;
        line.remove_prefix(std::min(line.find_first_not_of(" \t"), line.size()));
        line.remove_suffix(line.size() - (line.find_last_not_of(" \t\r") + 1));
        return line;
    };
    std::string_view record;
    std::string_view subclass;
    std::uint64_t sorted = 0; // the object whose place comes next
    std::uint64_t image = 0;  // being read
    bool inHatch = false;
    bool inPattern = false; // from group 78, the number of lines
    bool polyline = false;  // the current outline has no edges
    bool inSpline = false;
    while (at < dxf.size()) {
        const auto code = nextLine();
        const auto value = at < dxf.size() ? nextLine() : std::string_view{};
        if (code == "0") {
            record = value;
            subclass = {};
            if (value == "VIEWPORT") {
                file.viewports.emplace_back();
            } else if (value == "LAYOUT") {
                file.layouts.emplace_back();
            } else if (value == "BLOCK_RECORD") {
                file.blockRecords.emplace_back();
            } else if (value == "LTYPE") {
                file.linetypes.emplace_back();
            } else if (value == "IMAGE") {
                image = {};
            }
        } else if (code == "100") {
            subclass = value;
        } else if (record == "LTYPE") {
            file.linetypes.back().read(code, value);
        } else if (record == "BLOCK_RECORD") {
            if (code == "5") {
                file.blockRecords.back().handle = value;
            } else if (code == "2") {
                file.blockRecords.back().name = value;
            } else if (code == "70") {
                const model::DrawingUnits units{.insertUnit = wholeOf<int>(numberOf(value))};
                file.blockRecords.back().traits.insertUnit = units.isValid() ? units.insertUnit : 0;
            } else if (code == "280") {
                file.blockRecords.back().traits.explodable = value != "0";
            } else if (code == "281") {
                file.blockRecords.back().traits.uniformScale = value == "1";
            }
        } else if (record == "BLOCK" && code == "2") {
            file.blockDescriptions.emplace_back(value, std::string{});
        } else if (record == "BLOCK" && code == "4" && !file.blockDescriptions.empty()) {
            file.blockDescriptions.back().second = blockDescriptionOf(value);
        } else if (record == "SORTENTSTABLE" && subclass == "AcDbSortentsTable") {
            if (code == "330") {
                file.sortedRecords.emplace_back(value);
            } else if (code == "331") {
                sorted = handleOf(value);
            } else if (code == "5") {
                file.sortHandles[sorted] = handleOf(value);
            }
        } else if (record == "IMAGE") {
            constexpr int kTransparent = 8;
            if (code == "5") {
                image = handleOf(value);
            } else if (code == "13") {
                file.wideImages.insert(image);
            } else if (code == "23") {
                file.highImages.insert(image);
            } else if (code == "70" && subclass == "AcDbRasterImage" && (wholeOf<int>(numberOf(value)) & kTransparent) == 0) {
                file.opaqueImages.insert(image);
            }
        } else if (record == "RASTERVARIABLES" && subclass == "AcDbRasterVariables") {
            const int number = wholeOf<int>(numberOf(value));
            if (code == "70" && number >= 0 && number <= 2) { // 3: every image has its own
                file.imageSettings.imageFrames = static_cast<model::FrameMode>(number);
            } else if (code == "71") {
                file.imageSettings.draft = number == 0;
            }
        } else if (record == "VIEWPORT") {
            readRaw(file.viewports.back(), code, value);
        } else if (record == "LAYOUT") {
            readRaw(file.layouts.back(), subclass, code, value);
        }
        if (code == "0") {
            inHatch = value == "HATCH";
            inPattern = polyline = inSpline = false; // the one before can be cut short
            if (inHatch) {
                all.emplace_back();
            }
            continue;
        }
        if (!inHatch) {
            continue;
        }
        const double number = std::strtod(std::string{value}.c_str(), nullptr);
        auto& lines = all.back().lines;
        auto& splines = all.back().splines;
        all.back().gradient.read(code, value, number);
        if (code == "92") {
            polyline = (wholeOf<int>(number) & 2) != 0;
            inSpline = false;
        } else if (code == "72" && !polyline && !inPattern) {
            inSpline = number == 4.0;
            if (inSpline) {
                splines.emplace_back();
            }
        } else if (code == "97" || code == "75") {
            inSpline = false; // what follows are fit points or the end of the outline
        } else if (inSpline) {
            auto& spline = splines.back();
            if (code == "94") {
                spline.degree = wholeOf<int>(number);
            } else if (code == "40") {
                spline.knots.push_back(number);
            } else if (code == "10") {
                spline.controls.push_back({number, 0.0});
            } else if (code == "20" && !spline.controls.empty()) {
                spline.controls.back().y = number;
            } else if (code == "42") {
                spline.weights.push_back(number);
            }
            continue;
        }
        if (code == "78") {
            inPattern = true;
        } else if (code == "98") {
            inPattern = false;
        } else if (inPattern && code == "53") {
            lines.push_back(geo::HatchLine{geo::Angle::fromDegrees(number), {}, {}, {}});
        } else if (inPattern && !lines.empty()) {
            auto& line = lines.back();
            if (code == "43") {
                line.base.x = number;
            } else if (code == "44") {
                line.base.y = number;
            } else if (code == "45") {
                line.offset.x = number;
            } else if (code == "46") {
                line.offset.y = number;
            } else if (code == "49") {
                line.dashes.push_back(number);
            }
        }
    }
    return file;
}

/// Makes `codec` turn the texts of the file into UTF-8.
void setCodec(DRW_TextCodec& codec, const std::string& dxf) {
    const auto variable = [&](std::string_view name) {
        std::istringstream lines{dxf.substr(std::min(dxf.find(name), dxf.size()), 200)};
        std::string line;
        for (int i = 0; i < 3; ++i) { // the name, the group code, the value
            std::getline(lines, line);
        }
        const auto last = line.find_last_not_of(" \t\r");
        return line.substr(0, last == std::string::npos ? 0 : last + 1);
    };
    codec.setVersion(variable("$ACADVER"), true);
    codec.setCodePage(variable("$DWGCODEPAGE"), true);
}

/// Cleans the scratch copy of what libdxfrw would misread and collects what
/// it would miss.
RawFile prepareFile(const std::filesystem::path& path) {
    std::string content;
    {
        std::ifstream in{path, std::ios::binary};
        content.assign(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
    }
    if (content.starts_with("AutoCAD Binary DXF")) {
        return {};
    }
    auto complete = withDetailsOfDwg(content);
    bool changed = complete != content;
    content = std::move(complete);
    if (!referencesIn(content).empty()) {
        content = stylesOnTheirOwn(content);
        changed = true;
    }
    auto cleaned = content.find("Embedded Object") != std::string::npos ? withoutEmbeddedObjects(content) : content;
    if (cleaned.find("MTEXT") != std::string::npos) {
        cleaned = withOneTextInEach(cleaned);
    }
    std::vector<Multileader> multileaders;
    std::vector<geo::Region> regions;
    std::vector<geo::Hatch> wipeouts;
    cleaned = regionsAsTexts(tablesAsTexts(attributesAsTexts(multileadersAsTexts(widthsAtVertices(cleaned), multileaders))), regions);
    cleaned = wipeoutsAsTexts(cleaned, wipeouts);
    DRW_TextCodec codec;
    setCodec(codec, content);
    RawMultilines multilines;
    cleaned = multilinesAsTexts(cleaned, multilines, [&](std::string_view name) {
        return plainFromText(codec.toUtf8(std::string{name}));
    });
    std::vector<RawPdfUnderlay> underlays;
    cleaned = pdfUnderlaysAsTexts(cleaned, underlays, [&](std::string_view name) {
        return plainFromText(codec.toUtf8(std::string{name}));
    });
    RoundDimensions rounds;
    cleaned = unknownAsTexts(roundDimensionsAsUsual(cleaned, rounds));
    if (changed || cleaned != content) {
        std::ofstream out{path, std::ios::binary | std::ios::trunc};
        out.write(cleaned.data(), static_cast<std::streamsize>(cleaned.size()));
    }
    auto file = rawFileOf(content);
    file.multileaders = std::move(multileaders);
    file.regions = std::move(regions);
    file.wipeouts = std::move(wipeouts);
    file.multilines = std::move(multilines);
    file.underlays = std::move(underlays);
    file.rounds = std::move(rounds);
    file.breaks = dimensionBreaksIn(content);
    file.layerStates = layerStatesIn(content);
    file.dataSets = dataSetsIn(content);
    file.coordinateSystem = coordinateSystemIn(content);
    file.coordinateSystem.name = codec.toUtf8(file.coordinateSystem.name);
    file.maps = mapContentsIn(content);
    for (auto& layer : file.maps.layers) {
        layer.name = codec.toUtf8(layer.name);
        layer.file = codec.toUtf8(layer.file);
        layer.table = codec.toUtf8(layer.table);
        layer.style = codec.toUtf8(layer.style);
    }
    for (auto& set : file.dataSets) {
        set.name = codec.toUtf8(set.name);
        for (auto& field : set.fields) {
            field.name = codec.toUtf8(field.name);
            std::ranges::for_each(field.options, [&](auto& option) { option = codec.toUtf8(option); });
        }
    }
    file.layerLooks = layerLooksIn(content);
    file.annotations = annotationsIn(content);
    file.dynamics = dynamicBlocksIn(content);
    file.groups = groupsIn(content);
    for (auto& own : file.groups) {
        own.name = plainFromText(codec.toUtf8(own.name));
        own.description = plainFromText(codec.toUtf8(own.description));
    }
    file.references = referencesIn(content);
    for (auto& [name, target] : file.references) {
        name = plainFromText(codec.toUtf8(name));
        target = plainFromText(codec.toUtf8(target));
    }
    file.ucs = ucsIn(content, [&](std::string_view name) { return codec.toUtf8(std::string{name}); });
    file.viewRotation = viewRotationIn(content);
    file.views = viewsIn(content, [&](std::string_view name) { return codec.toUtf8(std::string{name}); });
    file.screenParts = screenPartsIn(content, [&](std::string_view name) { return codec.toUtf8(std::string{name}); });
    file.dimensionLevels = dimensionLevelsIn(content);
    file.clips = clipsIn(content);
    file.imageClips = imageClipsIn(content);
    if (!file.clips.empty() || !file.groups.empty() || !file.imageClips.empty() || !file.sortHandles.empty() || !file.annotations.objects.empty()
        || !file.rounds.empty() || !file.breaks.empty() || !file.dynamics.blocks.empty() || !file.dynamics.drawing.spaces.empty() || !file.dimensionLevels.empty()) {
        file.firstHandles = firstHandlesOfBlocks(content);
    }
    return file;
}

class LibDxfrwReader final : public IDxfReader {
public:
    explicit LibDxfrwReader(PageSizes pageSizes) : pageSizes_{std::move(pageSizes)} {}

    std::expected<ImportResult, DxfError> readFile(const std::filesystem::path& filePath, const std::filesystem::path& folder) override {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(filePath, ec)) {
            return fail(std::string{shown("The file does not exist: ")} + utf8(filePath));
        }
        const ScratchFile scratch;
        std::filesystem::copy_file(filePath, scratch.path(), std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            return fail(std::string{shown("The file cannot be read: ")} + ec.message());
        }

        auto raw = prepareFile(scratch.path());
        raw.folder = folder.empty() ? std::filesystem::absolute(filePath, ec).parent_path() : folder;
        for (auto& reference : raw.references) {
            const auto file = referencePath(reference.second, raw.folder).generic_u8string();
            reference.second = {file.begin(), file.end()};
        }
        for (auto& underlay : raw.underlays) {
            const auto file = referencePath(underlay.image.file, raw.folder).generic_u8string();
            underlay.image.file = {file.begin(), file.end()};
            givePageSize(underlay, pageSizes_ ? pageSizes_(underlay.image.file, underlay.image.page) : std::nullopt);
        }
        Collector collector{std::move(raw)};
        dxfRW reader{scratch.narrow().c_str()};
        if (!reader.read(&collector, true)) {
            return fail(readErrorText(reader.getError()));
        }
        return collector.finish(utf8(filePath.stem()));
    }

private:
    PageSizes pageSizes_;
};

// ---------------------------------------------------------------------------
// Writing
// ---------------------------------------------------------------------------
/// The block with the objects of a layout.
std::string sheetBlock(std::size_t index) {
    return std::string{kPaperSpace} + (index == 0 ? std::string{} : std::to_string(index - 1));
}

/// What only we read, for a hatch or dimension.
struct Marks {
    bool linked{false};
    bool ordered{false};
    double lengthFactor{0.0}; ///< of a dimension, when not that of its style
    geo::Angle level{};       ///< Dimension::level
    const geo::Dimension* dimension{nullptr};
};

/// What a VIEWPORT shows, which libdxfrw does not write.
struct WrittenLeader {
    geo::Leader leader;
    bool branch; ///< one more line of the one before it
};

struct ViewContents {
    double height; ///< of the model
    std::vector<model::LayerId> frozenLayers;
    std::vector<model::LayerLook> looks;
    bool clipped{false}; ///< to the polyline before it
};

class Emitter final : public DRW_Interface {
public:
    /// `entities`: those of the drawing in the order of drawing, which other programs
    /// take from the order of the file.
    Emitter(const model::Document& document, const std::vector<model::Entity>& entities, dxfRW& writer)
        : document_{document}, entities_{entities}, writer_{writer} {
        nameTableBlocks();
    }

    /// Scale of every entity written, in file order.
    [[nodiscard]] const std::vector<double>& linetypeScales() const noexcept { return linetypeScales_; }
    /// The same for the looks that leave the entity out.
    [[nodiscard]] const std::vector<std::uint32_t>& hiddenIn() const noexcept { return hiddenIn_; }
    [[nodiscard]] const std::vector<std::shared_ptr<const model::Hyperlink>>& hyperlinks() const noexcept { return hyperlinks_; }
    [[nodiscard]] const std::vector<model::ObjectDataPtr>& data() const noexcept { return data_; }
    /// The same for the ids of the objects of the drawing.
    [[nodiscard]] const std::vector<std::optional<model::EntityId>>& ids() const noexcept { return ids_; }
    /// The same for the numbers of annotative objects.
    [[nodiscard]] const std::vector<std::optional<std::size_t>>& annotated() const noexcept { return annotated_; }
    [[nodiscard]] const std::vector<WrittenAnnotation>& annotations() const noexcept { return annotations_; }
    /// Every hatch written, in file order.
    [[nodiscard]] const std::vector<const geo::Hatch*>& hatches() const noexcept { return hatches_; }
    /// For every hatch and dimension written, in file order: what to add to it.
    [[nodiscard]] const std::vector<Marks>& marks() const noexcept { return marks_; }
    /// For every LWPOLYLINE written, in file order: the region it stands for, or null.
    [[nodiscard]] const std::vector<const geo::Region*>& regions() const noexcept { return regions_; }
    [[nodiscard]] const std::vector<const geo::Spline*>& splines() const noexcept { return splines_; }
    [[nodiscard]] const std::vector<WrittenLeader>& leaders() const noexcept { return leaders_; }
    /// For every INSERT written, in file order: null for the pictures of tables.
    [[nodiscard]] const std::vector<const model::Insert*>& inserts() const noexcept { return inserts_; }
    [[nodiscard]] const std::vector<const model::RasterImage*>& images() const noexcept { return images_; }
    [[nodiscard]] const std::vector<const model::Multiline*>& multilines() const noexcept { return multilines_; }
    [[nodiscard]] const std::vector<const model::RasterImage*>& underlays() const noexcept { return underlays_; }
    /// Height of the model shown by every viewport written, in file order.
    [[nodiscard]] const std::vector<ViewContents>& views() const noexcept { return views_; }

    void writeHeader(DRW_Header& data) override {
        if (const auto* active = document_.findLayer(document_.activeLayerId())) {
            data.addStr("$CLAYER", active->name, 8);
        }
        const auto& settings = document_.lineSettings();
        data.addDouble("$LTSCALE", settings.linetypeScale, 40);
        // Only yes or no in this version of the format: AutoCAD refuses a file with 2.
        data.addInt("$XCLIPFRAME", document_.imageSettings().clipFrames == model::FrameMode::Hidden ? 0 : 1, 290);
        if (document_.multilineStyles() != model::MultilineStyles{}) {
            data.addStr("$CMLSTYLE", document_.currentMultilineStyle().name, 2);
        }
        data.addInt("$PDMODE", document_.pointStyle().mode, 70);
        data.addDouble("$PDSIZE", document_.pointStyle().size, 40);
        const auto& units = document_.units();
        data.addInt("$LUNITS", static_cast<int>(units.length), 70);
        data.addInt("$LUPREC", units.lengthPrecision, 70);
        data.addInt("$AUNITS", static_cast<int>(units.angle), 70);
        data.addInt("$AUPREC", units.anglePrecision, 70);
        data.addDouble("$ANGBASE", units.zeroDirection, 50);
        data.addInt("$ANGDIR", units.clockwise ? 1 : 0, 70);
        data.addInt("$INSUNITS", units.insertUnit, 70);
        const auto& system = document_.ucsState().current;
        const auto xAxis = system.directionToWorld({1.0, 0.0});
        const auto yAxis = system.directionToWorld({0.0, 1.0});
        data.addStr("$UCSNAME", textFromPlain(document_.ucsState().nameOfCurrent()), 2);
        data.addCoord("$UCSORG", coord(system.origin), 10);
        data.addCoord("$UCSXDIR", coord(xAxis), 10);
        data.addCoord("$UCSYDIR", coord(yAxis), 10);
        data.addInt("$ATTMODE", 1, 70); // libdxfrw would write 0, which hides all attributes
        data.addInt("$CELWEIGHT", settings.lineweight.hundredths, 370);
        data.addStr("$DIMSTYLE", document_.currentDimensionStyle().name, 2);
        data.addStr("$TEXTSTYLE", document_.currentTextStyle().name, 7);
        data.addStr("$DIMTXSTY", document_.currentDimensionStyle().textStyle.name, 7);
        if (const auto* linetype = document_.findLinetype(settings.linetype)) {
            data.addStr("$CELTYPE", linetype->name, 6);
        }
    }

    void writeLayers() override {
        for (const auto& layer : document_.layers()) {
            DRW_Layer out;
            out.name = layer.name;
            setColor(out.color, out.color24, layer.color);
            if (!layer.visible) {
                out.color = -out.color;
            }
            constexpr int kOfReference = 0x10 | 0x20;
            out.flags = (layer.frozen ? 0x01 : 0) | (layer.locked ? 0x04 : 0)
                | (model::isReferenceLayer(document_, layer.name) ? kOfReference : 0);
            out.plotF = layer.printed;
            const auto* linetype = document_.findLinetype(layer.linetype);
            out.lineType = linetype != nullptr ? linetype->name : "Continuous";
            out.lWeight = DRW_LW_Conv::dxfInt2lineWidth(layer.lineweight.hundredths);
            writer_.writeLayer(&out);
        }
    }

    /// The first layout shares this section with the model; the others are
    /// in blocks.
    void writeEntities() override {
        const auto& layouts = document_.layouts();
        if (!layouts.empty()) {
            writeSheet(layouts.front());
        }
        for (const auto& entity : entities_) {
            if (entity.space.isModel() || (!layouts.empty() && entity.space == layouts.front().id)) {
                std::visit([&](const auto& g) { write(entity, g); }, entity.geometry);
            }
        }
    }

    /// Viewport number 1: the sheet itself, which every layout must have.
    void writeSheet(const model::Layout& layout) {
        viewportNumber_ = 0;
        model::Entity sheet;
        sheet.layerId = document_.layers().front().id;
        sheet.space = layout.id;
        write(sheet, model::SheetView{layout.sheet().center(), layout.width, layout.height, layout.sheet().center(), 1.0});
    }

    void write(const model::Entity& entity, const model::SheetView& g) {
        if (g.isClipped()) {
            writeOutline(entity, g.outline(), nullptr);
        }
        DRW_Viewport out;
        setCommon(out, entity);
        out.basePoint = coord(g.center);
        out.pswidth = g.width;
        out.psheight = g.height;
        out.centerPX = g.viewCenter.x;
        out.centerPY = g.viewCenter.y;
        out.vpstatus = out.vpID = ++viewportNumber_;
        writer_.writeViewport(&out);
        views_.push_back({g.height / g.scale, g.frozenLayers, g.looks, g.isClipped()}); // completeFile() adds them
    }

    void writeLTypes() override {
        for (const auto& linetype : document_.linetypes()) {
            DRW_LType out;
            out.name = linetype.name;
            out.desc = linetype.description;
            out.path = writtenDashes(linetype.pattern);
            writer_.writeLineType(&out); // skips "Continuous", which it adds itself
        }
    }

    /// Programs draw a DIMENSION from an anonymous block with its picture:
    /// *D1, *D2... in the order in which the dimensions are written.
    template <typename Visit>
    void eachDimension(Visit visit) const {
        const auto among = [&](const std::vector<model::Entity>& entities, auto wanted) {
            for (const auto& entity : entities) {
                if (const auto* d = std::get_if<geo::Dimension>(&entity.geometry); d != nullptr && wanted(entity.space)) {
                    visit(*d);
                }
            }
        };
        for (const auto& block : document_.blocks()) {
            among(block->entities, [](model::SpaceId) { return true; });
        }
        const auto& layouts = document_.layouts();
        for (std::size_t i = 1; i < layouts.size(); ++i) {
            among(entities_, [&](model::SpaceId space) { return space == layouts[i].id; });
        }
        among(entities_, [&](model::SpaceId space) {
            return space.isModel() || (!layouts.empty() && space == layouts.front().id);
        });
    }

    /// The pictures of all dimensions, then those of annotative ones for their other scales.
    template <typename Visit>
    void eachPicture(Visit visit) const {
        int index = 0;
        eachDimension([&](const geo::Dimension& d) { visit(dimensionBlock(++index), d); });
        eachDimension([&](const geo::Dimension& d) {
            for (const double scale : d.annotation.scales) {
                if (!geo::isSameScale(scale, d.annotation.shown)) {
                    auto other = d;
                    other.annotation.shown = scale;
                    visit(dimensionBlock(++index), other);
                }
            }
        });
    }

    void writeBlockRecords() override {
        eachPicture([&](const std::string& name, const geo::Dimension&) { writer_.writeBlockRecord(name); });
        for (const auto* table : tables_) {
            writer_.writeBlockRecord(tableBlocks_.at(table));
        }
        for (const auto& block : document_.blocks()) {
            writer_.writeBlockRecord(block->name);
        }
        for (std::size_t i = 1; i < document_.layouts().size(); ++i) {
            writer_.writeBlockRecord(sheetBlock(i));
        }
    }

    void writeBlocks() override {
        eachPicture([&](const std::string& name, const geo::Dimension& d) { writeDimensionBlock(name, d); });
        for (const auto* table : tables_) {
            writeTableBlock(tableBlocks_.at(table), *table);
        }
        for (const auto& block : document_.blocks()) {
            DRW_Block out;
            out.name = block->name;
            out.flags = (block->name.starts_with('*') ? 1 : 0) // anonymous
                | (model::attributesOf(*block).empty() ? 0 : 2)
                | (model::isReference(*block) ? 4 | 32 : 0);
            out.basePoint = coord(block->base);
            writer_.writeBlock(&out);
            std::vector<const model::Entity*> drawn;
            for (const auto& entity : block->entities) {
                drawn.push_back(&entity);
            }
            model::sortForDrawing(drawn);
            for (const auto* entity : drawn) {
                std::visit([&](const auto& g) { write(*entity, g); }, entity->geometry);
            }
        }
        const auto& layouts = document_.layouts();
        for (std::size_t i = 1; i < layouts.size(); ++i) {
            DRW_Block out;
            out.name = sheetBlock(i);
            writer_.writeBlock(&out);
            writeSheet(layouts[i]);
            for (const auto& entity : entities_) {
                if (entity.space == layouts[i].id) {
                    std::visit([&](const auto& g) { write(entity, g); }, entity.geometry);
                }
            }
        }
    }

    void writeDimstyles() override {
        for (const auto& style : dimensionStylesInDxf(document_)) {
            const bool ticks = style.arrow == geo::DimensionArrow::Oblique;
            DRW_Dimstyle out;
            out.name = style.name;
            out.dimtxt = style.textHeight;
            out.dimtxsty = style.textStyle.name; // completeFile() turns it into a handle
            out.dimasz = style.arrowSize;
            out.dimtsz = ticks ? style.arrowSize : 0.0;
            out.dimexo = style.extensionOffset;
            out.dimexe = style.extensionBeyond;
            out.dimgap = style.textGap;
            out.dimdli = style.baselineSpacing;
            out.dimcen = 2.5;
            out.dimscale = style.scale;
            out.dimlfac = style.lengthFactor;
            out.dimdec = out.dimtdec = style.decimals;
            out.dimadec = style.angleDecimals;
            out.dimdsep = style.decimalSeparator;
            out.dimzin = style.trimZeros ? 8 : 0;
            out.dimazin = style.trimZeros ? 2 : 0;
            out.dimtad = 1;             // text above the line...
            out.dimtih = out.dimtoh = 0; // ...and along it
            out.dimtofl = 1;            // line between the arrows even when they are outside
            writer_.writeDimstyle(&out);
        }
    }

    void writeTextstyles() override {
        for (const auto& style : document_.textStyles().styles) {
            DRW_Textstyle out;
            out.name = style.name;
            out.font = fontFileOf(style.font);
            out.height = style.fixedHeight;
            out.lastHeight = style.fixedHeight > 0.0 ? style.fixedHeight : 2.5;
            out.width = style.widthFactor;
            out.oblique = style.oblique.degrees();
            writer_.writeTextstyle(&out);
        }
    }

    // Nothing else to write: libdxfrw adds the required default tables.
    void writeVports() override {}
    void writeObjects() override {}
    void writeAppId() override {
        const auto isMarked = [](const model::Entity& e) {
            const auto* leader = std::get_if<geo::Leader>(&e.geometry);
            return e.links != nullptr || e.ordered || (leader != nullptr && !leader->branches.empty());
        };
        const bool marked = std::ranges::any_of(entities_, isMarked)
            || std::ranges::any_of(document_.blocks(), [&](const auto& b) { return std::ranges::any_of(b->entities, isMarked); });
        const bool symbols = std::ranges::any_of(document_.linetypes(), [](const auto& l) { return !patternData(l.pattern).empty(); });
        const auto opens = [](const model::Entity& e) { return e.hyperlink != nullptr; };
        if (std::ranges::any_of(entities_, opens)
            || std::ranges::any_of(document_.blocks(), [&](const auto& b) { return std::ranges::any_of(b->entities, opens); })) {
            DRW_AppId application;
            application.name = kHyperlinkApplication;
            writer_.writeAppId(&application);
        }
        const auto told = [](const model::Entity& e) { return e.data != nullptr; };
        if (std::ranges::any_of(entities_, told)
            || std::ranges::any_of(document_.blocks(), [&](const auto& b) { return std::ranges::any_of(b->entities, told); })) {
            DRW_AppId application;
            application.name = kDataApplication;
            writer_.writeAppId(&application);
        }
        const auto isPage = [](const model::Entity& e) {
            const auto* image = std::get_if<model::RasterImage>(&e.geometry);
            return image != nullptr && image->page > 0;
        };
        if (std::ranges::any_of(entities_, isPage)
            || std::ranges::any_of(document_.blocks(), [&](const auto& b) { return std::ranges::any_of(b->entities, isPage); })) {
            DRW_AppId application;
            application.name = kPdfApplication;
            writer_.writeAppId(&application);
        }
        if (!tableBlocks_.empty() || marked || symbols) {
            DRW_AppId application;
            application.name = kTableApplication;
            writer_.writeAppId(&application);
        }
    }

    // Writing only.
    void addHeader(const DRW_Header*) override {}
    void addLType(const DRW_LType&) override {}
    void addLayer(const DRW_Layer&) override {}
    void addDimStyle(const DRW_Dimstyle&) override {}
    void addVport(const DRW_Vport&) override {}
    void addTextStyle(const DRW_Textstyle&) override {}
    void addAppId(const DRW_AppId&) override {}
    void addBlock(const DRW_Block&) override {}
    void setBlock(const int) override {}
    void endBlock() override {}
    void addPoint(const DRW_Point&) override {}
    void addLine(const DRW_Line&) override {}
    void addRay(const DRW_Ray&) override {}
    void addXline(const DRW_Xline&) override {}
    void addArc(const DRW_Arc&) override {}
    void addCircle(const DRW_Circle&) override {}
    void addEllipse(const DRW_Ellipse&) override {}
    void addLWPolyline(const DRW_LWPolyline&) override {}
    void addPolyline(const DRW_Polyline&) override {}
    void addSpline(const DRW_Spline*) override {}
    void addKnot(const DRW_Entity&) override {}
    void addInsert(const DRW_Insert&) override {}
    void addTrace(const DRW_Trace&) override {}
    void add3dFace(const DRW_3Dface&) override {}
    void addSolid(const DRW_Solid&) override {}
    void addMText(const DRW_MText&) override {}
    void addText(const DRW_Text&) override {}
    void addDimAlign(const DRW_DimAligned*) override {}
    void addDimLinear(const DRW_DimLinear*) override {}
    void addDimRadial(const DRW_DimRadial*) override {}
    void addDimDiametric(const DRW_DimDiametric*) override {}
    void addDimAngular(const DRW_DimAngular*) override {}
    void addDimAngular3P(const DRW_DimAngular3p*) override {}
    void addDimOrdinate(const DRW_DimOrdinate*) override {}
    void addLeader(const DRW_Leader*) override {}
    void addHatch(const DRW_Hatch*) override {}
    void addViewport(const DRW_Viewport&) override {}
    void addImage(const DRW_Image*) override {}
    void linkImage(const DRW_ImageDef*) override {}
    void addComment(const char*) override {}
    void addPlotSettings(const DRW_PlotSettings*) override {}

private:
    /// ACI when the colour is in the palette; otherwise true colour plus the
    /// nearest ACI for programs that ignore true colour.
    static void setColor(int& aci, int& color24, const model::ColorRgb& color) {
        aci = nearestAci(color);
        color24 = isAciColor(color) ? -1 : toTrueColor(color);
    }

    /// Objects of blocks have ids of their own.
    [[nodiscard]] bool isOfDrawing(const model::Entity& entity) const {
        const auto* first = entities_.data();
        return !std::less<>{}(&entity, first) && std::less<>{}(&entity, first + entities_.size());
    }

    void setCommon(DRW_Entity& out, const model::Entity& entity) {
        const auto* layer = document_.findLayer(entity.layerId);
        out.layer = layer != nullptr ? layer->name : "0";
        out.space = entity.space.isModel() ? DRW::ModelSpace : DRW::PaperSpace;
        if (entity.color.byLayer) {
            out.color = DRW::ColorByLayer;
            out.color24 = -1;
        } else {
            setColor(out.color, out.color24, entity.color);
        }
        if (entity.color.byBlock) {
            out.color = DRW::ColorByBlock;
            out.color24 = -1;
        }
        if (const auto* linetype = document_.findLinetype(entity.linetype)) {
            out.lineType = linetype->name; // "BYLAYER" otherwise
        }
        out.lWeight = DRW_LW_Conv::dxfInt2lineWidth(entity.lineweight.hundredths);
        linetypeScales_.push_back(entity.linetypeScale);
        hiddenIn_.push_back(entity.space.isModel() ? entity.hiddenIn : 0U);
        hyperlinks_.push_back(entity.hyperlink);
        data_.push_back(entity.data);
        ids_.push_back(isOfDrawing(entity) ? std::optional{entity.id} : std::nullopt);
        annotated_.emplace_back();
    }

    /// After setCommon(): the entity is annotative like `geometry`; `shapeOf`
    /// gives what is written of it.
    template <typename ShapeOf>
    void annotate(const model::EntityGeometry& geometry, ShapeOf shapeOf) {
        const auto* annotation = model::annotationOf(geometry);
        if (annotation == nullptr || !annotation->isOn()) {
            return;
        }
        annotated_.back() = annotations_.size();
        auto& written = annotations_.emplace_back(*annotation);
        for (const double scale : annotation->scales) {
            auto shown = geometry;
            model::showAtScale(shown, scale);
            written.shapes.push_back(shapeOf(shown));
        }
    }
    void annotate(const model::EntityGeometry& geometry) {
        annotate(geometry, [](const auto& shown) { return shown; });
    }

    static DRW_Coord coord(const geo::Vec2& p) { return DRW_Coord{p.x, p.y, 0.0}; }

    void write(const model::Entity& entity, const geo::LineSegment& g) {
        DRW_Line out;
        setCommon(out, entity);
        out.basePoint = coord(g.start);
        out.secPoint = coord(g.end);
        writer_.writeLine(&out);
    }

    void write(const model::Entity& entity, const geo::ConstructionLine& g) {
        const auto fill = [&](auto& out) {
            setCommon(out, entity);
            out.basePoint = coord(g.base);
            out.secPoint = coord(g.direction);
        };
        if (g.ray) {
            DRW_Ray out;
            fill(out);
            writer_.writeRay(&out);
        } else {
            DRW_Xline out;
            fill(out);
            writer_.writeXline(&out);
        }
    }

    void write(const model::Entity& entity, const geo::Circle& g) {
        DRW_Circle out;
        setCommon(out, entity);
        out.basePoint = coord(g.center);
        out.radious = g.radius;
        writer_.writeCircle(&out);
    }

    static void fill(DRW_Arc& out, const geo::Arc& g) {
        out.basePoint = coord(g.center);
        out.radious = g.radius;
        out.staangle = g.startAngle.radians();
        out.endangle = g.endAngle.radians();
    }

    void write(const model::Entity& entity, const geo::Arc& g) {
        DRW_Arc out;
        setCommon(out, entity);
        fill(out, g);
        writer_.writeArc(&out);
    }

    void write(const model::Entity& entity, const geo::Polyline& g) { writeOutline(entity, g, nullptr); }

    /// completeFile() makes a REGION of it.
    void write(const model::Entity& entity, const geo::Region& g) {
        writeOutline(entity, g.loops.front(), &g);
    }

    void writeOutline(const model::Entity& entity, const geo::Polyline& g, const geo::Region* region) {
        regions_.push_back(region);
        DRW_LWPolyline out;
        setCommon(out, entity);
        out.flags = g.closed ? 0x01 : 0;
        if (document_.resolveEntityLinetype(entity).pattern.runsThroughCorners()) {
            out.flags |= 0x80; // PLINEGEN
        }
        const auto width = geo::commonWidth(g);
        out.width = width.value_or(0.0);
        for (const auto& v : g.vertices) {
            DRW_Vertex2D vertex{v.position.x, v.position.y, v.bulge};
            if (!width) {
                vertex.stawidth = v.startWidth;
                vertex.endwidth = v.endWidth;
            }
            out.addVertex(vertex);
        }
        out.vertexnum = static_cast<int>(out.vertlist.size());
        writer_.writeLWPolyline(&out);
    }

    void write(const model::Entity& entity, const geo::Point& g) {
        DRW_Point out;
        setCommon(out, entity);
        out.basePoint = coord(g.position);
        writer_.writePoint(&out);
    }

    void write(const model::Entity& entity, const geo::Ellipse& g) {
        DRW_Ellipse out;
        setCommon(out, entity);
        out.basePoint = coord(g.center);
        out.secPoint = coord(g.majorAxis);
        out.ratio = g.ratio;
        out.staparam = g.isFull() ? 0.0 : g.startParam.normalizedTwoPi().radians();
        out.endparam = out.staparam + g.sweepRadians();
        writer_.writeEllipse(&out);
    }

    /// libdxfrw does not write the fit points; completeFile() adds them.
    void write(const model::Entity& entity, const geo::Spline& g) {
        DRW_Spline out;
        setCommon(out, entity);
        const auto p = static_cast<std::size_t>(g.degree);
        const bool clamped = g.knots.front() == g.knots[p];
        // Closed, periodic, rational, planar.
        out.flags = (g.closed ? 1 : 0) | (g.closed && !clamped ? 2 : 0) | (g.weights.empty() ? 0 : 4) | 8;
        out.normalVec = DRW_Coord{0.0, 0.0, 1.0};
        out.degree = g.degree;
        out.knotslist = g.knots;
        out.weightlist = g.weights;
        for (const auto& c : g.controls) {
            out.controllist.push_back(std::make_shared<DRW_Coord>(c.x, c.y, 0.0));
        }
        out.nknots = static_cast<int>(out.knotslist.size());
        out.ncontrol = static_cast<int>(out.controllist.size());
        writer_.writeSpline(&out);
        splines_.push_back(&g);
    }

    static void fill(DRW_Text& out, const geo::Text& g) {
        out.basePoint = coord(g.lineOrigin(0));
        out.secPoint = coord(g.position);
        out.height = g.height;
        out.text = writeText(g);
        out.style = g.style.name;
        out.widthscale = g.shownWidthFactor();
        out.oblique = g.shownOblique().degrees();
        out.angle = g.rotation.degrees();
        out.alignH = static_cast<DRW_Text::HAlign>(g.alignH);
        out.alignV = static_cast<DRW_Text::VAlign>(g.alignV);
    }

    /// For text of many lines or formats.
    static void fill(DRW_MText& out, const geo::Text& g) {
        // MTEXT has no baseline alignment: hang it from the top of line one.
        auto position = g.position;
        int row = 0;
        switch (g.alignV) {
            case geo::TextAlignV::Baseline:
                position += geo::Vec2{0.0, g.layout().front().ascent}.rotated(g.rotation);
                break;
            case geo::TextAlignV::Top: break;
            case geo::TextAlignV::Middle: row = 1; break;
            case geo::TextAlignV::Bottom: row = 2; break;
        }
        out.basePoint = coord(position);
        out.height = g.height;
        out.widthscale = g.columnWidth; // group 41; 0: no wrapping
        out.interlin = g.spacingFactor;
        out.text = writeMText(g);
        out.style = g.style.name;
        out.angle = g.rotation.degrees();
        out.textgen = row * 3 + static_cast<int>(g.alignH) + 1; // group 71, attachment
        out.alignH = DRW_Text::HCenter; // group 72 = 1: left to right
    }

    /// A text that textsAsAttributes() turns into an attribute.
    /// `annotate`: after setCommon().
    template <typename Annotate>
    void writeAttribute(const model::Entity& entity, const geo::Text& text, const PackedAttribute& attribute, Annotate annotate) {
        DRW_Text out;
        setCommon(out, entity);
        annotate();
        fill(out, text);
        out.text = packAttribute(attribute);
        writer_.writeText(&out);
    }

    void write(const model::Entity& entity, const geo::Text& g) {
        if (g.attribute) {
            auto shown = g;
            shown.content = g.attribute->defaultValue; // its width gives the first point
            writeAttribute(entity, shown, {
                PackedAttribute::Kind::Definition, textFromPlain(g.content), textFromPlain(g.attribute->prompt),
                textFromPlain(g.attribute->defaultValue), g.attribute->hidden
            }, [&] { annotate(g); });
            return;
        }
        if (model::hasFields(entity.geometry)) { // DXF gets the letters
            auto plain = entity;
            model::dropFields(plain.geometry);
            write(plain, std::get<geo::Text>(plain.geometry));
            return;
        }
        if (!fitsText(g)) {
            DRW_MText out;
            setCommon(out, entity);
            annotate(g);
            fill(out, g);
            writer_.writeMText(&out);
        } else {
            DRW_Text out;
            setCommon(out, entity);
            annotate(g);
            fill(out, g);
            writer_.writeText(&out);
        }
    }

    /// The text goes as an MTEXT right after its leader; completeFile() ties
    /// them together.
    void write(const model::Entity& entity, const geo::Leader& g) {
        writeLeader(entity, g, false);
        for (const auto& line : g.lines() | std::views::drop(1)) {
            auto branch = g;
            branch.points = line;
            branch.branches.clear();
            branch.text.clear();
            writeLeader(entity, branch, true);
        }
    }

    void writeLeader(const model::Entity& entity, const geo::Leader& g, bool isBranch) {
        const auto end = g.landingEnd();
        const auto text = g.parts().text;
        DRW_Leader out;
        setCommon(out, entity);
        annotate(g);
        out.style = std::string{kLeaderStyle} + g.style.name;
        out.flag = g.text.empty() ? 3 : 0;
        out.hookline = 1;
        out.textheight = text.height;
        out.textwidth = text.lineWidth(text.lines().front());
        for (const auto& p : g.points) {
            out.vertexlist.push_back(std::make_shared<DRW_Coord>(p.x, p.y, 0.0));
        }
        if (!geo::areClose(end, g.points.back())) {
            out.vertexlist.push_back(std::make_shared<DRW_Coord>(end.x, end.y, 0.0));
        }
        writer_.writeLeader(&out);
        leaders_.push_back({g, isBranch});
        if (!g.text.empty()) {
            DRW_MText note;
            setCommon(note, entity);
            annotate(g, [](const auto& shown) { return model::EntityGeometry{std::get<geo::Leader>(shown).parts().text}; });
            fill(note, text);
            writer_.writeMText(&note);
        }
    }

    void write(const model::Entity& entity, const model::Insert& g) {
        DRW_Insert out;
        setCommon(out, entity);
        annotate(g);
        out.name = g.blockName();
        out.basePoint = coord(g.position);
        out.xscale = g.scaleX;
        out.yscale = g.scaleY;
        out.zscale = 1.0;
        out.angle = g.rotation.radians();
        writer_.writeInsert(&out);
        inserts_.push_back(&g);
        const auto attributes = model::attributesOf(*g.block);
        if (attributes.empty()) {
            return;
        }
        const auto texts = model::attributeTextsOf(entity);
        for (std::size_t i = 0; i < texts.size(); ++i) {
            const auto& text = std::get<geo::Text>(texts[i].geometry);
            writeAttribute(texts[i], text, {
                PackedAttribute::Kind::Value, textFromPlain(attributes[i]->content), {},
                textFromPlain(text.content), text.attribute->hidden
            }, [&] {
                annotate(g, [&](const auto& shown) {
                    auto whole = entity;
                    whole.geometry = shown;
                    return model::attributeTextsOf(whole)[i].geometry;
                });
            });
        }
        writeAttribute(entity, {}, {.kind = PackedAttribute::Kind::End}, [] {});
    }

    void write(const model::Entity& entity, const model::RasterImage& g) {
        if (g.page > 0) {
            DRW_Text mark; // withPdfUnderlays() puts the PDFUNDERLAY in its place
            setCommon(mark, entity);
            mark.text = pdfUnderlayMark(underlays_.size());
            writer_.writeText(&mark);
            underlays_.push_back(&g);
            return;
        }
        DRW_Image out;
        setCommon(out, entity);
        out.basePoint = coord(g.position);
        out.secPoint = coord(g.u / g.pixelsWide);
        out.vVector = coord(g.v / g.pixelsHigh);
        out.sizeu = g.pixelsWide;
        out.sizev = g.pixelsHigh;
        out.clip = g.isClipped() ? 1 : 0;
        out.brightness = g.brightness;
        out.contrast = g.contrast;
        out.fade = g.fade;
        if (auto* definition = writer_.writeImage(&out, textFromPlain(g.file))) {
            definition->u = g.pixelsWide;
            definition->v = g.pixelsHigh;
            definition->up = definition->vp = 1.0;
            definition->loaded = 1;
            definition->resolution = 0;
            images_.push_back(&g); // completeFile() adds the clip
        }
    }

    /// An insert of the picture; textsAsTables() adds the cells to it.
    void write(const model::Entity& entity, const geo::Table& g) {
        DRW_Insert out;
        setCommon(out, entity);
        out.name = tableBlocks_.at(&g);
        out.basePoint = coord(g.position);
        out.xscale = out.yscale = out.zscale = 1.0;
        out.angle = g.rotation.radians();
        writer_.writeInsert(&out);
        inserts_.push_back(nullptr);

        PackedTable packed{.table = g};
        for (auto& cell : packed.table.cells) {
            cell = mtextFromPlain(cell);
        }
        DRW_Text data;
        setCommon(data, entity);
        data.text = packTable(packed);
        writer_.writeText(&data);
    }

    void write(const model::Entity& entity, const model::Multiline& g) {
        DRW_Text mark; // withMultilines() puts the MLINE in its place
        setCommon(mark, entity);
        mark.text = multilineMark(multilines_.size());
        writer_.writeText(&mark);
        multilines_.push_back(&g);
    }

    /// Names the blocks with the pictures of tables: *T1, *T2...
    void nameTableBlocks() {
        int index = 0;
        const auto name = [&](const std::vector<model::Entity>& entities) {
            for (const auto& entity : entities) {
                if (const auto* table = std::get_if<geo::Table>(&entity.geometry)) {
                    std::string free;
                    do {
                        free = "*T" + std::to_string(++index);
                    } while (document_.findBlock(free));
                    tables_.push_back(table);
                    tableBlocks_.emplace(table, std::move(free));
                }
            }
        };
        for (const auto& block : document_.blocks()) {
            name(block->entities);
        }
        name(entities_);
    }

    void writeTableBlock(const std::string& name, geo::Table table) {
        DRW_Block block;
        block.name = name;
        block.flags = 1; // anonymous
        writer_.writeBlock(&block);
        table.position = {};
        table.rotation = {};
        table.fields.clear();
        const auto parts = table.parts();
        for (const auto& line : parts.lines) {
            DRW_Line out;
            setByBlock(out);
            out.basePoint = coord(line.start);
            out.secPoint = coord(line.end);
            writer_.writeLine(&out);
        }
        for (const auto& text : parts.texts) {
            DRW_MText out;
            setByBlock(out);
            fill(out, text);
            writer_.writeMText(&out);
        }
    }

    static std::string dimensionBlock(int index) { return "*D" + std::to_string(index); }

    /// Everything in a picture takes the look of the object ("ByBlock").
    void setByBlock(DRW_Entity& out) {
        out.layer = "0";
        out.color = DRW::ColorByBlock;
        out.lineType = "BYBLOCK";
        out.lWeight = DRW_LW_Conv::widthByBlock;
        linetypeScales_.push_back(1.0);
        hiddenIn_.push_back(0);
        hyperlinks_.emplace_back();
        data_.emplace_back();
        ids_.emplace_back();
        annotated_.emplace_back();
    }

    /// After annotate(): the blocks from eachPicture(), one for each scale.
    void namePictures(const geo::Dimension& d, const std::string& own) {
        if (!d.annotation.isOn()) {
            return;
        }
        if (scaledPictures_ == 0) { // they come after those of all dimensions
            eachDimension([&](const geo::Dimension&) { ++scaledPictures_; });
        }
        for (const double scale : d.annotation.scales) {
            annotations_.back().pictures.push_back(
                geo::isSameScale(scale, d.annotation.shown) ? own : dimensionBlock(++scaledPictures_)
            );
        }
    }

    void writeDimensionBlock(const std::string& name, const geo::Dimension& d) {
        DRW_Block block;
        block.name = name;
        block.flags = 1; // anonymous
        writer_.writeBlock(&block);

        const auto parts = d.parts();
        for (const auto& line : parts.lines) {
            DRW_Line out;
            setByBlock(out);
            out.basePoint = coord(line.start);
            out.secPoint = coord(line.end);
            writer_.writeLine(&out);
        }
        for (const auto& arc : parts.arcs) {
            DRW_Arc out;
            setByBlock(out);
            fill(out, arc);
            writer_.writeArc(&out);
        }
        for (const auto& [tip, left, right] : parts.arrows) {
            DRW_Solid out;
            setByBlock(out);
            out.basePoint = coord(left);
            out.secPoint = coord(right);
            out.thirdPoint = out.fourPoint = coord(tip);
            writer_.writeSolid(&out);
        }
        if (parts.text.content.find('\n') != std::string::npos) {
            DRW_MText out;
            setByBlock(out);
            fill(out, parts.text);
            writer_.writeMText(&out);
        } else {
            DRW_Text out;
            setByBlock(out);
            fill(out, parts.text);
            writer_.writeText(&out);
        }
    }

    /// libdxfrw writes neither polyline outlines nor pattern lines, so the
    /// entity goes out without them and completeFile() fills them in.
    void write(const model::Entity& entity, const geo::Hatch& g) {
        DRW_Hatch out;
        setCommon(out, entity);
        out.name = g.pattern.name;
        out.solid = g.pattern.isSolid() ? 1 : 0;
        out.associative = 0;
        out.hstyle = 0; // even-odd
        out.hpattern = g.pattern.isSolid() || geo::isStandardHatchPattern(g.pattern.name) ? 1 : 2;
        out.angle = g.rotation.degrees();
        out.scale = g.scale;
        writer_.writeHatch(&out);
        marks_.push_back({entity.links != nullptr, entity.ordered});
        hatches_.push_back(&g);
    }

    void write(const model::Entity& entity, const geo::Dimension& g) {
        const auto finish = [&](DRW_Dimension& out, int type) {
            setCommon(out, entity);
            annotate(g);
            out.type = type | (g.textShift ? 128 : 0);
            const auto picture = dimensionBlock(++dimensionsWritten_);
            namePictures(g, picture);
            out.setName(picture);
            out.setTextPoint(coord(g.parts().text.position));
            out.setStyle(g.style.name);
            out.setText(mtextFromPlain(g.text));
            if (g.textAngle) {
                out.setDir((*g.textAngle - (g.kind == geo::DimensionKind::Ordinate ? ordinateLevel(g) : g.level)).normalizedTwoPi().degrees());
            }
            writer_.writeDimension(&out);
            double factor = 0.0;
            if (!geo::isClose(g.viewFactor, 1.0)) {
                factor = g.style.lengthFactor * g.viewFactor * (entity.space.isModel() ? 1.0 : -1.0);
            }
            marks_.push_back({entity.links != nullptr, entity.ordered, factor, g.kind == geo::DimensionKind::Ordinate ? ordinateLevel(g) : g.level, &g});
        };
        switch (g.kind) {
            case geo::DimensionKind::Linear: {
                DRW_DimLinear out;
                out.setDef1Point(coord(g.first));
                out.setDef2Point(coord(g.second));
                out.setDimPoint(coord(g.lineEnds()[1]));
                out.setAngle(g.rotation.degrees());
                finish(out, 0);
                break;
            }
            case geo::DimensionKind::Aligned: {
                DRW_DimAligned out;
                out.setDef1Point(coord(g.first));
                out.setDef2Point(coord(g.second));
                out.setDimPoint(coord(g.lineEnds()[1]));
                finish(out, 1);
                break;
            }
            case geo::DimensionKind::Ordinate: {
                DRW_DimOrdinate out;
                out.setOriginPoint(coord(g.vertex));
                out.setFirstLine(coord(g.first));
                out.setSecondLine(coord(g.linePoint));
                constexpr int kAlongX = 64;
                finish(out, geo::isClose(std::abs((g.rotation - ordinateLevel(g)).normalizedSymmetric().radians()), 0.0) ? 6 | kAlongX : 6);
                break;
            }
            case geo::DimensionKind::JoggedRadius: // completeFile() adds the rest
            case geo::DimensionKind::Radius: {
                DRW_DimRadial out;
                out.setCenterPoint(coord(g.first));
                out.setDiameterPoint(coord(g.second));
                out.setLeaderLength(0.0);
                finish(out, 4);
                break;
            }
            case geo::DimensionKind::Diameter: {
                DRW_DimDiametric out;
                out.setDiameter1Point(coord(g.first));
                out.setDiameter2Point(coord(g.second));
                out.setLeaderLength(0.0);
                finish(out, 3);
                break;
            }
            case geo::DimensionKind::ArcLength: // completeFile() changes it
            case geo::DimensionKind::Angular: {
                DRW_DimAngular3p out;
                out.setFirstLine(coord(g.first));
                out.setSecondLine(coord(g.second));
                out.SetVertexPoint(coord(g.vertex));
                out.setDimPoint(coord(g.linePoint));
                finish(out, 5);
                break;
            }
        }
    }

    const model::Document& document_;
    const std::vector<model::Entity>& entities_;
    dxfRW& writer_;
    std::vector<double> linetypeScales_;
    std::vector<std::optional<std::size_t>> annotated_;
    std::vector<WrittenAnnotation> annotations_;
    std::vector<const geo::Hatch*> hatches_;
    std::vector<Marks> marks_;
    std::vector<std::uint32_t> hiddenIn_;
    std::vector<std::shared_ptr<const model::Hyperlink>> hyperlinks_;
    std::vector<model::ObjectDataPtr> data_;
    std::vector<std::optional<model::EntityId>> ids_;
    std::vector<const geo::Region*> regions_;
    std::vector<const geo::Spline*> splines_;
    std::vector<WrittenLeader> leaders_;
    std::vector<const model::Insert*> inserts_;
    std::vector<const model::RasterImage*> images_;
    std::vector<const model::Multiline*> multilines_;
    std::vector<const model::RasterImage*> underlays_;
    std::vector<const geo::Table*> tables_;
    std::unordered_map<const geo::Table*, std::string> tableBlocks_;
    int dimensionsWritten_{0};
    int scaledPictures_{0}; ///< number of the last one; see namePictures()
    std::vector<ViewContents> views_;
    int viewportNumber_{0};
};

std::string group(int code, double value) {
    return std::format("{:3}\n{}\n", code, value);
}

std::string group(int code, std::size_t value) {
    return std::format("{:3}\n{}\n", code, value);
}

/// Groups 91 to 97 of a HATCH: the outlines as polylines.
std::string hatchLoopGroups(const geo::Hatch& hatch) {
    std::string out = group(91, hatch.loops.size());
    const auto hole = hatch.holes();
    for (std::size_t i = 0; i < hatch.loops.size(); ++i) {
        const auto& vertices = hatch.loops[i].vertices;
        out += group(92, std::size_t{hole[i] ? 2U : 3U}); // 2: polyline, 1: external
        out += group(72, std::size_t{1});               // has bulges
        out += group(73, std::size_t{1});               // closed
        out += group(93, vertices.size());
        for (const auto& v : vertices) {
            out += group(10, v.position.x) + group(20, v.position.y) + group(42, v.bulge);
        }
        out += group(97, std::size_t{0}); // no source objects
    }
    return out;
}

/// Group 78 and the lines of the pattern, turned and scaled.
std::string hatchPatternGroups(const geo::Hatch& hatch) {
    std::string out = group(78, hatch.pattern.lines.size());
    for (const auto& line : hatch.pattern.lines) {
        const auto angle = hatch.rotation + line.angle;
        const auto base = hatch.origin + (line.base * hatch.scale).rotated(hatch.rotation);
        const auto offset = (line.offset * hatch.scale).rotated(angle);
        out += group(53, angle.degrees());
        out += group(43, base.x) + group(44, base.y) + group(45, offset.x) + group(46, offset.y);
        out += group(79, line.dashes.size());
        for (const double dash : line.dashes) {
            out += group(49, dash * hatch.scale);
        }
    }
    return out;
}

/// Groups 450 to 470, which end a HATCH.
std::string hatchGradientGroups(const geo::Hatch& hatch) {
    const auto& gradient = *hatch.gradient;
    std::string out = group(450, std::size_t{1}) + group(451, std::size_t{0}) + group(460, hatch.rotation.radians())
        + group(461, gradient.centered ? 0.0 : 1.0) + group(452, std::size_t{0}) + group(462, 1.0)
        + group(453, std::size_t{2});
    double at = 0.0;
    for (const auto& c : {gradient.first, gradient.second}) {
        out += group(463, at) + group(63, static_cast<std::size_t>(nearestAci(model::ColorRgb{c.r, c.g, c.b})));
        out += group(421, (std::size_t{c.r} << 16U) | (std::size_t{c.g} << 8U) | std::size_t{c.b});
        at = 1.0;
    }
    return out + std::format("470\n{}\n", kGradientNames[static_cast<std::size_t>(gradient.shape)]);
}

std::string handleText(std::uint64_t handle) {
    return std::format("{:X}", handle);
}

/// The largest handle in the file.
std::uint64_t lastHandle(const std::string& dxf) {
    std::uint64_t last = 0;
    std::size_t at = 0;
    const auto nextLine = [&] {
        const auto end = std::min(dxf.find('\n', at), dxf.size());
        auto line = std::string_view{dxf}.substr(at, end - at);
        at = end + 1;
        line.remove_prefix(std::min(line.find_first_not_of(' '), line.size()));
        line.remove_suffix(line.ends_with('\r') ? 1 : 0);
        return line;
    };
    bool seed = false;
    while (at < dxf.size()) {
        const auto code = nextLine();
        const auto value = at < dxf.size() ? nextLine() : std::string_view{};
        if ((code == "5" || code == "105") && !seed) {
            std::uint64_t handle = 0;
            const auto read = std::from_chars(value.data(), value.data() + value.size(), handle, 16);
            if (read.ec == std::errc{} && read.ptr == value.data() + value.size()) {
                last = std::max(last, handle);
            }
        }
        seed = code == "9" && value == "$HANDSEED";
    }
    return last;
}

/// libdxfrw gives every layer the plot style F but does not write it. As AutoCAD
/// has it: a dictionary with one style, used by all that ask for no other.
constexpr std::string_view kPlotStyles =
    "  0\nACDBDICTIONARYWDFLT\n  5\nE\n330\nC\n100\nAcDbDictionary\n281\n1\n  3\nNormal\n350\nF\n"
    "100\nAcDbDictionaryWithDefault\n340\nF\n"
    "  0\nACDBPLACEHOLDER\n  5\nF\n330\nE\n";

/// The LAYOUT objects and their dictionary, for the end of the OBJECTS
/// section. `first` is the handle of the dictionary; the layouts follow it,
/// the model before the others. `records`: their block records.
std::string layoutObjects(
    const std::vector<model::Layout>& layouts, std::uint64_t first, const std::vector<std::string>& records
) {
    const auto text = [](int code, std::string_view value) { return std::format("{:3}\n{}\n", code, value); };
    const auto point = [](int code, double x, double y, double z) {
        return group(code, x) + group(code + 10, y) + group(code + 20, z);
    };
    std::vector<model::Layout> all(1);
    all.front().name = "Model";
    all.insert(all.end(), layouts.begin(), layouts.end());

    std::string out = text(0, "DICTIONARY") + text(5, handleText(first)) + text(330, "C") + text(100, "AcDbDictionary")
        + text(281, "1");
    for (std::size_t i = 0; i < all.size(); ++i) {
        out += text(3, all[i].name) + text(350, handleText(first + 1 + i));
    }
    for (std::size_t i = 0; i < all.size(); ++i) {
        const auto& layout = all[i];
        out += text(0, "LAYOUT") + text(5, handleText(first + 1 + i)) + text(330, handleText(first));
        out += text(100, "AcDbPlotSettings") + text(1, "") + text(2, "none_device") + text(4, "") + text(6, "");
        // No margins: our objects are measured from the corner of the sheet.
        for (const int code : {40, 41, 42, 43}) {
            out += group(code, 0.0);
        }
        out += group(44, layout.width) + group(45, layout.height);
        for (const int code : {46, 47, 48, 49, 140, 141}) {
            out += group(code, 0.0);
        }
        out += group(142, 1.0) + group(143, 1.0);
        out += text(70, i == 0 ? "1712" : "688") + text(72, "1") + text(73, "0") + text(74, "5");
        out += text(7, layout.monochrome ? "monochrome.ctb" : "") + text(75, "16") + group(147, 1.0);
        out += group(148, 0.0) + group(149, 0.0);
        out += text(100, "AcDbLayout") + text(1, layout.name) + text(70, "1") + group(71, i);
        out += group(10, 0.0) + group(20, 0.0) + group(11, layout.width) + group(21, layout.height);
        out += point(12, 0.0, 0.0, 0.0) + point(14, 0.0, 0.0, 0.0) + point(15, layout.width, layout.height, 0.0);
        out += group(146, 0.0) + point(13, 0.0, 0.0, 0.0) + point(16, 1.0, 0.0, 0.0) + point(17, 0.0, 1.0, 0.0);
        out += text(76, "0") + text(330, records[i]);
    }
    return out;
}

/// The groups of a VIEWPORT after its centres: seen from above, on.
/// `clip`: handle of the outline, if it is not a rectangle.
std::string viewportGroups(double viewHeight, const std::vector<std::string_view>& frozenLayers, std::string_view clip) {
    std::string out;
    for (const int code : {13, 23}) {
        out += group(code, 0.0);
    }
    for (const int code : {14, 24, 15, 25}) {
        out += group(code, 10.0);
    }
    out += group(16, 0.0) + group(26, 0.0) + group(36, 1.0) + group(17, 0.0) + group(27, 0.0) + group(37, 0.0);
    out += group(42, 50.0) + group(43, 0.0) + group(44, 0.0) + group(45, viewHeight) + group(50, 0.0) + group(51, 0.0);
    out += group(72, std::size_t{100});
    for (const auto handle : frozenLayers) {
        out += std::format("331\n{}\n", handle);
    }
    // 32768: on, seen from above; 65536: clipped
    out += group(90, std::size_t{clip.empty() ? 32768U : 32768U + 65536U});
    if (!clip.empty()) {
        out += std::format("340\n{}\n", clip);
    }
    return out + "  1\n\n281\n0\n 71\n1\n";
}

std::string markGroups(const Marks& marks) {
    std::string out;
    const bool alongArc = marks.dimension != nullptr && marks.dimension->kind == geo::DimensionKind::ArcLength;
    if (marks.lengthFactor != 0.0 || alongArc) {
        out += "1001\nACAD\n1000\nDSTYLE\n1002\n{\n";
        if (marks.lengthFactor != 0.0) {
            out += std::format("1070\n{}\n1040\n{}\n", kLengthFactor, marks.lengthFactor);
        }
        if (alongArc) {
            out += "1070\n90\n1070\n1\n"; // DIMARCSYM: the sign is over the text
        }
        out += "1002\n}\n";
    }
    if (marks.linked || marks.ordered) {
        out += std::format("1001\n{}\n", kTableApplication);
    }
    for (const auto& [set, text] : {std::pair{marks.linked, kLinkedMark}, std::pair{marks.ordered, kOrderedMark}}) {
        if (set) {
            out += std::format("1000\n{}\n", text);
        }
    }
    return out;
}

/// Text styles come after linetypes, which need the handle.
std::string_view handleOfTextStyle(std::string_view dxf, std::string_view name) {
    const auto lineAfter = [&](std::size_t from) {
        const auto start = dxf.find('\n', from) + 1;
        auto line = dxf.substr(start, dxf.find('\n', start) - start);
        line.remove_suffix(line.ends_with('\r') ? 1 : 0);
        return line;
    };
    for (auto at = dxf.find("\nSTYLE"); at != std::string_view::npos; at = dxf.find("\nSTYLE", at + 1)) {
        const auto end = std::min(dxf.find("\n  0", at), dxf.size());
        const auto handle = dxf.find("\n  5", at);
        const auto named = dxf.find("\n  2", at);
        if (handle < end && named < end && sameName(lineAfter(named + 1), name)) {
            return lineAfter(handle + 1);
        }
    }
    return {};
}

/// Finishes the file libdxfrw wrote:
/// - adds the linetype scale of each entity (group 48), which it reads but
///   never writes; `scales` are in file order;
/// - fills in the outlines, pattern lines and gradients of hatches;
/// - adds the fit points of splines;
/// - marks the dimensions and hatches that follow what they are on;
/// - marks the outlines of regions;
/// - ties leaders to their texts and writes the number of their points once;
/// - adds what a VIEWPORT shows and the objects describing layouts;
/// - adds the groups of objects;
/// - adds the saved states of layers and their looks in viewports;
/// - corrects the next free handle ($HANDSEED), which it writes as a constant;
/// - turns packed texts into block attributes;
/// - puts the texts and symbols into linetypes;
/// - adds the scales of annotative objects;
/// - adds the named coordinate systems and the current one with the view of the whole model;
/// - names the subclass of three-point angular dimensions, which it forgets;
/// - names the font of TrueType text styles the way AutoCAD does;
/// - puts the handle of the text style in group 340 of dimension styles and
///   drops their group 341: it writes names there,
///   while the format wants handles.
void completeFile(
    const std::filesystem::path& path,
    const model::Document& document,
    const std::vector<double>& scales,
    const std::vector<std::uint32_t>& hiddenIn,
    const std::vector<std::shared_ptr<const model::Hyperlink>>& hyperlinks,
    const std::vector<model::ObjectDataPtr>& data,
    const std::vector<std::optional<model::EntityId>>& ids,
    const std::vector<std::optional<std::size_t>>& annotated,
    const std::vector<WrittenAnnotation>& annotations,
    const std::vector<const geo::Hatch*>& hatches,
    const std::vector<Marks>& marks,
    const std::vector<const geo::Region*>& regions,
    const std::vector<const geo::Spline*>& splines,
    const std::vector<WrittenLeader>& leaders,
    const std::vector<const model::Insert*>& inserts,
    const std::vector<const model::RasterImage*>& images,
    const std::vector<const model::Multiline*>& multilines,
    const std::vector<const model::RasterImage*>& underlays,
    const std::vector<ViewContents>& views,
    const std::vector<ChangedCopy>& copies,
    const std::vector<TiedSpace>& tied
) {
    std::set<model::EntityId> marked;
    for (const auto& space : tied) {
        marked.insert(space.objects.begin(), space.objects.end());
    }
    std::string content;
    {
        std::ifstream in{path, std::ios::binary};
        content.assign(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
    }
    const auto trimmed = [](std::string_view s) {
        const auto first = s.find_first_not_of(" \r\n");
        return first == std::string_view::npos ? std::string_view{}
                                               : s.substr(first, s.find_last_not_of(" \r\n") - first + 1);
    };
    std::size_t at = 0;
    const auto nextLine = [&] {
        const auto end = std::min(content.find('\n', at), content.size() - 1);
        const auto line = std::string_view{content}.substr(at, end - at + 1);
        at = end + 1;
        return line;
    };
    std::string out;
    out.reserve(content.size() + content.size() / 16);
    std::string_view record;
    bool inEntities = false;
    bool threePoint = false;
    bool pointsCounted = false;
    using NameAndHandle = std::pair<std::string_view, std::string_view>;
    std::vector<NameAndHandle> styleHandles; // of text styles
    std::string_view styleName;
    std::string_view styleHandle;
    std::size_t next = 0;
    std::size_t hatch = 0; // how many have begun
    std::size_t mark = 0;
    std::size_t outline = 0;
    const geo::Region* region = nullptr; // being written in place of a polyline
    bool ownGroups = false; // those of the polyline have begun
    std::size_t spline = 0;
    std::size_t leader = 0;
    std::uint64_t leaderHandle = 0;
    std::size_t viewport = 0;
    std::string_view section;
    std::string_view variable;
    const auto& layouts = document.layouts();
    // The dictionary of layouts, then the layouts, the model first.
    const std::uint64_t firstLayoutHandle = lastHandle(content) + 1;
    std::vector<std::string> layoutRecords(layouts.size() + 1);
    std::string_view recordHandle;
    std::unordered_map<std::string_view, std::string_view> layerHandles; // by names
    std::vector<NameAndHandle> linetypeHandles;
    std::string_view tableName;
    const model::Linetype* linetype = nullptr; // being written
    std::size_t dash = 0;
    const auto standardStyle = std::string{handleOfTextStyle(content, "Standard")};
    std::string_view layerTable; // its handle
    model::BlockPtr block; // of a BLOCK or its record
    const std::uint64_t firstStateHandle = firstLayoutHandle + (layouts.empty() ? 0 : layouts.size() + 2);
    std::size_t image = 0;
    std::string_view imageDictionary; // its handle
    std::string_view outlineHandle; // of the last polyline
    bool inImages = false;            // the next one is that handle
    std::vector<std::string> imageNames; // in it: two files may have the same name
    std::set<std::string_view> imageFiles;
    for (const auto* one : images) {
        imageFiles.insert(one->file);
    }
    std::size_t insert = 0;
    const auto hasClip = [](const model::Insert* one) { return one != nullptr && one->clip.isSet(); };
    const auto clipCount = static_cast<std::size_t>(std::ranges::count_if(inserts, hasClip));
    const std::uint64_t firstClipHandle = firstStateHandle + layerStateHandles(document) + 1;
    std::uint64_t nextClipHandle = firstClipHandle;
    std::string clips; // for the OBJECTS section
    std::vector<std::vector<model::LayerLook>> viewLooks;
    std::ranges::transform(views, std::back_inserter(viewLooks), &ViewContents::looks);
    LayerLookWriter looks{content, document, std::move(viewLooks)};
    looks.setFirstHandle(firstClipHandle + clipCount * kClipHandles);
    const auto& ucs = document.ucsState();
    const ActiveView activeView{document};
    const std::uint64_t firstUcsHandle = firstClipHandle + clipCount * kClipHandles + looks.handleCount();
    const std::uint64_t firstViewHandle = firstUcsHandle + ucs.named.size();
    auto modelViews = document.namedViews();
    std::erase_if(modelViews, [](const auto& view) { return !view.space.isModel(); });
    const std::uint64_t firstPartHandle = firstViewHandle + modelViews.size();
    const std::uint64_t variablesHandle = firstPartHandle + screenPartCount(document);
    const std::uint64_t firstMultilineHandle = variablesHandle + 1;
    const bool hasVariables = !images.empty() || document.imageSettings() != model::ImageSettings{};
    const auto handleOfLinetype = [&](std::string_view name) {
        const auto known = std::ranges::find_if(linetypeHandles, [&](const auto& l) { return sameName(l.first, name); });
        return known != linetypeHandles.end() ? known->second : std::string_view{};
    };
    VertexWidths widths;
    while (at < content.size()) {
        const auto codeLine = nextLine();
        const auto valueLine = at < content.size() ? nextLine() : std::string_view{};
        const auto code = trimmed(codeLine);
        const auto value = trimmed(valueLine);
        if (record == "LWPOLYLINE" && region == nullptr) {
            out += widths.before(code);
        }
        if (record == "SECTION" && code == "2") {
            section = value;
        }
        if ((record == "BLOCK_RECORD" || record == "BLOCK") && code == "2") {
            block = document.findBlock(value);
        }
        if (code == "0") {
            if (record == "STYLE") {
                const auto* style = document.findTextStyle(styleName);
                if (style != nullptr && !fontFileOf(style->font).ends_with(".shx")) {
                    // 34: a proportional sans serif, as AutoCAD writes for Arial.
                    out += std::format("1001\nACAD\n1000\n{}\n1071\n34\n", style->font);
                }
            }
            if (record == "BLOCK" && block && !block->traits.description.empty()) {
                out += "  4\n" + rawBlockDescription(block->traits.description) + '\n';
            }
            block = nullptr;
            if (linetype != nullptr) {
                out += patternData(linetype->pattern);
                linetype = nullptr;
            }
            if (record == "HATCH" && hatch <= hatches.size() && hatches[hatch - 1]->gradient) {
                out += hatchGradientGroups(*hatches[hatch - 1]);
            }
            if (record == "DIMENSION" && mark < marks.size()) {
                if (marks[mark].dimension->kind == geo::DimensionKind::ArcLength) {
                    out += arcLengthGroups(*marks[mark].dimension);
                }
                out += breakMarks(*marks[mark].dimension);
            }
            if ((record == "HATCH" || record == "DIMENSION") && mark < marks.size()) {
                out += markGroups(marks[mark++]);
            }
            if (record == "LINE" && next > 0 && next <= ids.size() && ids[next - 1]) {
                const auto* line = document.findEntity(*ids[next - 1]);
                out += markGroups({.linked = line != nullptr && line->links != nullptr});
            }
            if (region != nullptr) {
                out += regionGroups(*region);
                region = nullptr;
            }
            if (record == "SPLINE" && spline <= splines.size()) {
                for (const auto& p : splines[spline - 1]->fitPoints) {
                    out += group(11, p.x) + group(21, p.y) + group(31, 0.0);
                }
            }
            if (record == "IMAGE" && image <= images.size()) {
                out += imageClipGroups(*images[image - 1]);
            }
            if (record == "LEADER" && leader > 0 && leader <= leaders.size()) {
                const auto& [written, isBranch] = leaders[leader - 1];
                const auto along = geo::Vec2::fromPolar(1.0, written.parts().text.rotation);
                if (!written.text.empty()) {
                    out += "340\n" + handleText(leaderHandle + 1) + '\n'; // the MTEXT that follows
                }
                out += group(210, 0.0) + group(220, 0.0) + group(230, 1.0);
                out += group(211, along.x) + group(221, along.y) + group(231, 0.0);
                if (isBranch) {
                    out += std::format("1001\n{}\n1000\n{}\n", kTableApplication, kBranchMark);
                }
                if (!written.text.empty()) {
                    // DIMTAD 0: the text is beside the line, or AutoCAD would lead the line under it.
                    out += "1001\nACAD\n1000\nDSTYLE\n1002\n{\n1070\n77\n1070\n0\n1002\n}\n";
                }
            }
            if (value == "ENDTAB" && tableName == "UCS") {
                out += ucsRecords(ucs.named, firstUcsHandle);
            }
            if (value == "ENDTAB" && tableName == "VPORT") {
                out += screenPartRecords(document, firstPartHandle);
            }
            if (value == "ENDTAB" && tableName == "VIEW") {
                out += viewRecords(modelViews, firstViewHandle);
            }
            if (section == "CLASSES" && value == "ENDSEC" && clipCount > 0) {
                out += clipClass(clipCount);
            }
            if (section == "CLASSES" && value == "ENDSEC" && !images.empty()) {
                out += imageClasses(images.size(), imageFiles.size());
            }
            if (section == "CLASSES" && value == "ENDSEC" && hasVariables) {
                out += imageVariablesClass();
            }
            if (section == "OBJECTS" && value == "ENDSEC") {
                if (hasVariables) {
                    out += imageVariables(document.imageSettings(), handleText(variablesHandle));
                }
                out += clips;
                out += kPlotStyles;
            }
            if (section == "OBJECTS" && value == "ENDSEC" && !layouts.empty()) {
                out += layoutObjects(layouts, firstLayoutHandle, layoutRecords);
            }
            if (section == "OBJECTS" && value == "ENDSEC") {
                out += layerStateObjects(
                    document, firstStateHandle, layerTable,
                    [&](std::string_view name) {
                        const auto known = layerHandles.find(name);
                        return known != layerHandles.end() ? known->second : std::string_view{};
                    },
                    handleOfLinetype
                );
                out += looks.objects(handleOfLinetype);
            }
            if (value == "LWPOLYLINE" && outline < regions.size()) {
                region = regions[outline++];
            }
            viewport += value == "VIEWPORT" ? 1U : 0U;
            record = value;
            threePoint = false;
            inEntities = inEntities && value != "ENDSEC";
            hatch += value == "HATCH" ? 1U : 0U;
            spline += value == "SPLINE" ? 1U : 0U;
            leader += value == "LEADER" ? 1U : 0U;
            insert += value == "INSERT" ? 1U : 0U;
            image += value == "IMAGE" ? 1U : 0U;
            pointsCounted = false;
            if (region != nullptr) {
                out += "  0\nREGION\n";
                ownGroups = false;
                continue;
            }
        } else if (region != nullptr && (ownGroups = ownGroups || (code == "100" && value == "AcDbPolyline"))) {
            continue; // of the polyline
        } else if (record == "LWPOLYLINE" && code == "43" && value == "0") {
            continue; // with a common width AutoCAD does not look at those of vertices
        } else if (record == "SECTION" && code == "9") {
            variable = value;
        } else if (record == "SECTION" && code == "5" && variable == "$HANDSEED") {
            out += codeLine;
            out += handleText(firstMultilineHandle + multilineHandles(document, multilines.size())) + '\n';
            variable = {};
            continue;
        } else if (record == "TABLE" && code == "2") {
            tableName = value;
        } else if (record == "TABLE" && code == "70" && tableName == "UCS") {
            out += codeLine;
            out += std::format("{:6}\n", ucs.named.size());
            continue;
        } else if (record == "TABLE" && code == "70" && tableName == "VPORT") {
            out += codeLine;
            out += std::format("{:6}\n", 1 + screenPartCount(document));
            continue;
        } else if (record == "TABLE" && code == "70" && tableName == "VIEW") {
            out += codeLine;
            out += std::format("{:6}\n", modelViews.size());
            continue;
        } else if (const auto system = record == "VPORT" ? activeView.group(code) : std::nullopt) {
            out += *system;
            continue;
        } else if (record == "DIMENSION" && code == "3" && mark < marks.size()) {
            // Before the style, as in AutoCAD, which takes a slant nowhere else.
            if (const double slant = marks[mark].dimension->slant.degrees(); slant != 0.0) {
                out += std::format(" 52\n{}\n", slant);
            }
            out += dimensionLevelGroup(marks[mark].level);
        } else if (record == "TABLE" && code == "5" && tableName == "LAYER" && !document.layerStates().empty()) {
            layerTable = value;
            out += codeLine;
            out += valueLine;
            out += "102\n{ACAD_XDICTIONARY\n360\n" + handleText(firstStateHandle) + "\n102\n}\n";
            continue;
        } else if (record == "LTYPE" && (code == "5" || code == "2")) {
            if (code == "5") {
                recordHandle = value;
            } else {
                linetypeHandles.emplace_back(value, recordHandle);
                linetype = document.findLinetypeByName(value);
                dash = 0;
            }
        } else if (record == "LTYPE" && code == "74" && linetype != nullptr) {
            out += dashGroups(linetype->pattern, dash++, standardStyle);
            continue;
        } else if (record == "LAYER" && (code == "5" || code == "2")) {
            if (code == "5") {
                recordHandle = value;
                out += codeLine;
                out += valueLine;
                out += looks.layerLink(value);
                continue;
            }
            layerHandles[value] = recordHandle;
        } else if (record == "LWPOLYLINE" && code == "5") {
            outlineHandle = value;
        } else if (record == "VIEWPORT" && code == "5" && viewport > 0) {
            looks.addViewport(viewport - 1, value);
        } else if (record == "INSERT" && code == "5" && insert <= inserts.size() && hasClip(inserts[insert - 1])) {
            out += codeLine;
            out += valueLine;
            out += clipLink(nextClipHandle);
            clips += clipObjects(inserts[insert - 1]->clip, nextClipHandle, value);
            nextClipHandle += kClipHandles;
            continue;
        } else if (record == "BLOCK" && code == "1" && block && model::isReference(*block)) {
            out += "  1\n" + textFromPlain(block->traits.file) + '\n';
            continue;
        } else if (record == "BLOCK_RECORD" && code == "5") {
            recordHandle = value;
        } else if (record == "BLOCK_RECORD" && block && (code == "70" || code == "280" || code == "281")) {
            const auto& traits = block->traits;
            out += codeLine;
            out += std::format("{:6}\n", code == "70" ? traits.insertUnit : (code == "280" ? traits.explodable : traits.uniformScale) ? 1 : 0);
            continue;
        } else if (record == "BLOCK_RECORD" && code == "2" && !layouts.empty()) {
            const auto isSheet = [&](std::size_t i) { return value == (i == 0 ? "*Model_Space" : sheetBlock(i - 1)); };
            for (std::size_t i = 0; i < layoutRecords.size(); ++i) {
                if (isSheet(i)) {
                    layoutRecords[i] = recordHandle;
                    out += codeLine;
                    out += valueLine;
                    out += "340\n" + handleText(firstLayoutHandle + 1 + i) + '\n';
                }
            }
            if (std::ranges::contains(layoutRecords, recordHandle)) {
                continue;
            }
        } else if (record == "IMAGE" && code == "70") {
            // 7: shown, also when turned, and clipped; 8: transparent
            out += image <= images.size() && images[image - 1]->transparent ? " 70\n    15\n" : " 70\n     7\n";
            continue;
        } else if (record == "DICTIONARY" && (code == "5" || (code == "350" && inImages))) {
            if (code == "350") {
                imageDictionary = value;
                inImages = false;
            }
            recordHandle = value;
        } else if (record == "DICTIONARY" && code == "3" && value == "ACAD_IMAGE_DICT") {
            inImages = true;
        } else if (record == "DICTIONARY" && code == "3" && !imageDictionary.empty() && recordHandle == imageDictionary) {
            std::string name{value};
            for (int i = 2; std::ranges::contains(imageNames, name); ++i) {
                name = std::format("{}_{}", value, i);
            }
            out += "  3\n" + name + '\n';
            imageNames.push_back(std::move(name));
            continue;
        } else if (record == "DICTIONARY" && code == "3" && value == "ACAD_GROUP") {
            out += "  3\nACAD_PLOTSTYLENAME\n350\nE\n";
            if (hasVariables) {
                out += "  3\nACAD_IMAGE_VARS\n350\n" + handleText(variablesHandle) + '\n';
            }
            if (!layouts.empty()) {
                out += "  3\nACAD_LAYOUT\n350\n" + handleText(firstLayoutHandle) + '\n';
            }
        } else if (record == "VIEWPORT" && code == "22" && viewport <= views.size()) {
            out += codeLine;
            out += valueLine;
            std::vector<std::string_view> frozen;
            for (const auto id : views[viewport - 1].frozenLayers) {
                const auto* layer = document.findLayer(id);
                const auto known = layer != nullptr ? layerHandles.find(layer->name) : layerHandles.end();
                if (known != layerHandles.end()) {
                    frozen.push_back(known->second);
                }
            }
            out += viewportGroups(views[viewport - 1].height, frozen, views[viewport - 1].clipped ? outlineHandle : std::string_view{});
            continue;
        } else if (record == "SECTION" && code == "2" && (value == "BLOCKS" || value == "ENTITIES")) {
            inEntities = true;
        } else if (record == "STYLE" && (code == "5" || code == "2")) {
            (code == "5" ? styleHandle : styleName) = value;
            if (code == "2") {
                styleHandles.emplace_back(styleName, styleHandle);
            }
        } else if (record == "DIMSTYLE" && code == "340") {
            const auto known = std::ranges::find(styleHandles, value, &NameAndHandle::first);
            if (known != styleHandles.end()) {
                out += std::format("340\n{}\n", known->second);
            }
            continue;
        } else if (record == "DIMSTYLE" && code == "341") {
            continue;
        } else if (record == "HATCH" && hatch <= hatches.size() && (code == "91" || code == "78")) {
            out += code == "91" ? hatchLoopGroups(*hatches[hatch - 1]) : hatchPatternGroups(*hatches[hatch - 1]);
            continue;
        } else if (record == "SPLINE" && code == "74" && spline <= splines.size()) {
            out += group(74, splines[spline - 1]->fitPoints.size());
            continue;
        } else if (record == "LEADER" && code == "5") {
            std::from_chars(value.data(), value.data() + value.size(), leaderHandle, 16);
        } else if (record == "LEADER" && code == "76") {
            if (!std::exchange(pointsCounted, true)) {
                continue; // libdxfrw writes it twice
            }
            out += group(76, static_cast<std::size_t>(std::atoi(std::string{value}.c_str())));
            continue;
        } else if (record == "DIMENSION" && code == "70") {
            const int type = std::atoi(std::string{value}.c_str());
            threePoint = (type & 0x0f) == 5;
            if (mark < marks.size() && marks[mark].dimension->kind == geo::DimensionKind::JoggedRadius) {
                out += codeLine;
                out += std::format("{:6}\n", (type & ~0x0f) | kJoggedRadiusType);
                continue;
            }
        } else if (record == "DIMENSION" && code == "100" && value == "AcDbRadialDimension" && mark < marks.size()
                   && marks[mark].dimension->kind == geo::DimensionKind::JoggedRadius) {
            out += joggedRadiusGroups(*marks[mark].dimension);
            continue;
        } else if (threePoint && code == "13") {
            const bool alongArc = mark < marks.size() && marks[mark].dimension->kind == geo::DimensionKind::ArcLength;
            out += alongArc ? "100\nAcDbArcDimension\n" : "100\nAcDb3PointAngularDimension\n";
        }
        out += codeLine;
        out += valueLine;
        // Group 6, the linetype, appears once in every entity.
        if (inEntities && code == "6" && next < scales.size()) {
            const double scale = scales[next];
            if (hiddenIn[next] != 0) {
                out += std::format("{}\n{}\n", kLooksGroup, hiddenIn[next]); // until withDynamicBlocks()
            }
            if (ids[next] && marked.contains(*ids[next])) {
                out += tieMark(*ids[next]);
            }
            if (ids[next] && document.findEntity(*ids[next])->group) {
                out += groupMark(*ids[next]);
            }
            if (hyperlinks[next]) {
                out += hyperlinkMark(next);
            }
            if (data[next]) {
                out += objectDataMark(next);
            }
            if (annotated[next]) {
                out += annotationMark(*annotated[next]);
            }
            ++next;
            if (!geo::isClose(scale, 1.0)) {
                out += " 48\n" + std::format("{}", scale) + '\n';
            }
        }
    }
    out = withMultilines(std::move(out), document, multilines, firstMultilineHandle);
    out = withHyperlinks(withWipeouts(std::move(out), hatches), hyperlinks);
    out = withAnnotations(textsAsTables(textsAsAttributes(out)), document, annotations);
    out = withGroups(withDimensionBreaks(withRoundDimensions(withDynamicBlocks(out, document, copies, tied))), document);
    out = withObjectData(std::move(out), document, data);
    out = withPdfUnderlays(std::move(out), underlays, [](const std::string& file) { return textFromPlain(file); });
    std::ofstream file{path, std::ios::binary | std::ios::trunc};
    file.write(out.data(), static_cast<std::streamsize>(out.size()));
}

class LibDxfrwWriter final : public IDxfWriter {
public:
    std::expected<void, DxfError> writeFile(
        const model::Document& drawing,
        const std::filesystem::path& filePath
    ) override {
        const auto bound = model::withOwnReferences(drawing);
        const auto marked = withSymbolsOfLines(bound ? *bound : drawing);
        const auto& prepared = marked ? *marked : bound ? *bound : drawing;
        std::vector<ChangedCopy> copies;
        const auto stretched = withChangedCopies(prepared, copies);
        const auto& document = stretched ? *stretched : prepared;
        const ScratchFile scratch;
        const auto entities = model::copiesInDrawOrder(document);
        std::vector<double> linetypeScales;
        std::vector<std::uint32_t> hiddenIn;
        std::vector<std::shared_ptr<const model::Hyperlink>> hyperlinks;
        std::vector<model::ObjectDataPtr> data;
        std::vector<std::optional<model::EntityId>> ids;
        std::vector<std::optional<std::size_t>> annotated;
        std::vector<WrittenAnnotation> annotations;
        std::vector<const geo::Hatch*> hatches;
        std::vector<Marks> marks;
        std::vector<const geo::Region*> regions;
        std::vector<const geo::Spline*> splines;
        std::vector<WrittenLeader> leaders;
        std::vector<const model::Insert*> inserts;
        std::vector<const model::RasterImage*> images;
        std::vector<const model::Multiline*> multilines;
        std::vector<const model::RasterImage*> underlays;
        std::vector<ViewContents> views;
        {
            dxfRW writer{scratch.narrow().c_str()};
            Emitter emitter{document, entities, writer};
            // AutoCAD 2007 ASCII: text is UTF-8, so Polish layer names survive.
            if (!writer.write(&emitter, DRW::AC1021, false)) {
                return fail(std::string{shown("The DXF file cannot be saved")});
            }
            linetypeScales = emitter.linetypeScales();
            hiddenIn = emitter.hiddenIn();
            hyperlinks = emitter.hyperlinks();
            data = emitter.data();
            ids = emitter.ids();
            annotated = emitter.annotated();
            annotations = emitter.annotations();
            hatches = emitter.hatches();
            marks = emitter.marks();
            regions = emitter.regions();
            splines = emitter.splines();
            leaders = emitter.leaders();
            inserts = emitter.inserts();
            images = emitter.images();
            multilines = emitter.multilines();
            underlays = emitter.underlays();
            views = emitter.views();
        }
        // dxfRW::write reports success even when it could not open the file.
        std::error_code ec;
        if (!std::filesystem::exists(scratch.path(), ec) || std::filesystem::file_size(scratch.path(), ec) == 0) {
            return fail(std::string{shown("A temporary DXF file cannot be created")});
        }
        completeFile(scratch.path(), document, linetypeScales, hiddenIn, hyperlinks, data, ids, annotated, annotations, hatches, marks, regions, splines, leaders, inserts, images, multilines, underlays, views, copies, tiedSpaces(document, sheetBlock));
        // Next to the old file, then in its place: it stays whole if this fails.
        // (copy_file() of the runtime that comes with Qt cannot overwrite.)
        auto fresh = filePath;
        fresh += ".tmp";
        std::filesystem::remove(fresh, ec);
        std::filesystem::copy_file(scratch.path(), fresh, ec);
        if (!ec) {
            std::filesystem::rename(fresh, filePath, ec);
        }
        if (ec) {
            std::error_code ignored;
            std::filesystem::remove(fresh, ignored);
            return fail(std::string{shown("The file cannot be saved: ")} + ec.message());
        }
        return {};
    }

    std::expected<void, DxfError> writeFileForDwg(
        const model::Document& drawing,
        const std::filesystem::path& filePath
    ) override {
        if (auto written = writeFile(withPlainBlocks(drawing), filePath); !written) {
            return written;
        }
        std::string dxf;
        {
            std::ifstream in{filePath, std::ios::binary};
            dxf.assign(std::istreambuf_iterator<char>{in}, {});
        }
        dxf = withDetailsForDwg(dxf);
        std::ofstream out{filePath, std::ios::binary | std::ios::trunc};
        out.write(dxf.data(), static_cast<std::streamsize>(dxf.size()));
        if (!out.flush()) {
            return fail(std::string{shown("The DXF file cannot be saved")});
        }
        return {};
    }
};

} // namespace

std::unique_ptr<IDxfReader> makeDxfReader(PageSizes pageSizes) {
    return std::make_unique<LibDxfrwReader>(std::move(pageSizes));
}

std::unique_ptr<IDxfWriter> makeDxfWriter() {
    return std::make_unique<LibDxfrwWriter>();
}

} // namespace pongocad::io::dxf
