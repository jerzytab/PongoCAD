// libdxfrw adapter. This is the only file that includes libdxfrw; the rest of
// MicroCAD sees IDxfReader / IDxfWriter (see DxfFactory.hpp).

#include <opencad2d/io/dxf/AciColors.hpp>
#include <opencad2d/io/dxf/DxfFactory.hpp>
#include <opencad2d/io/dxf/DxfText.hpp>

#include <opencad2d/core/geometry/Ellipse.hpp>
#include <opencad2d/core/geometry/Primitives.hpp>
#include <opencad2d/core/geometry/Text.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>

#include <drw_interface.h>
#include <libdxfrw.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace opencad2d::io::dxf {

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
        / ("microcad-dxf-" + std::to_string(stamp) + "-" + std::to_string(counter++) + ".dxf");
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

/// True colour wins over ACI. ByLayer (256) and ByBlock (0; blocks are not
/// supported) both follow the layer.
model::ColorRgb entityColor(const DRW_Entity& e) {
    if (e.color24 >= 0) {
        return fromTrueColor(e.color24);
    }
    if (e.color <= 0 || e.color >= 256) {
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
    // ByBlock (-2): blocks are not supported, so nothing overrides the default.
    return value == -2 ? model::Lineweight::standard() : model::Lineweight{value};
}

// ---------------------------------------------------------------------------
// Reading
// ---------------------------------------------------------------------------

class Collector final : public DRW_Interface {
public:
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
        if (const auto weight = data->vars.find("$CELWEIGHT");
            weight != data->vars.end() && weight->second->type() == DRW_Variant::INTEGER) {
            activeLineweight_ = fromDxfWeight(DRW_LW_Conv::dxfInt2lineWidth(weight->second->content.i));
        }
    }

    void addLType(const DRW_LType& data) override {
        // Text and shapes inside complex linetypes are lost; the dashes stay.
        if (!sameName(data.name, "BYLAYER") && !sameName(data.name, "BYBLOCK")) {
            linetypes_.push_back(model::Linetype{{}, data.name, data.desc, data.path});
        }
    }

    void addLayer(const DRW_Layer& data) override {
        model::Layer layer;
        layer.name = data.name;
        layer.color = data.color24 >= 0 ? fromTrueColor(data.color24) : aciToRgb(std::abs(data.color));
        layer.visible = data.color >= 0;
        layer.frozen = (data.flags & 0x01) != 0;
        layer.locked = (data.flags & 0x04) != 0;
        layer.lineweight = data.lWeight == DRW_LW_Conv::widthByLayer ? model::Lineweight::standard()
                                                                     : fromDxfWeight(data.lWeight);
        layerLinetypes_[data.name] = data.lineType;
        upsertLayer(std::move(layer));
    }

    // Block definitions: their contents only appear through INSERT.
    void addBlock(const DRW_Block&) override { inBlock_ = true; }
    void setBlock(const int) override {}
    void endBlock() override { inBlock_ = false; }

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
            polyline.vertices.emplace_back(geo::Vec2{v->x, v->y}, v->bulge * bulgeSign);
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
            polyline.vertices.emplace_back(point(v->basePoint), v->bulge);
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
        geo::Text text;
        text.content = plainFromText(data.text);
        text.height = data.height;
        text.rotation = geo::Angle::fromDegrees(data.angle);
        switch (data.alignV) {
            case DRW_Text::VBaseLine: text.alignV = geo::TextAlignV::Baseline; break;
            case DRW_Text::VBottom: text.alignV = geo::TextAlignV::Bottom; break;
            case DRW_Text::VMiddle: text.alignV = geo::TextAlignV::Middle; break;
            case DRW_Text::VTop: text.alignV = geo::TextAlignV::Top; break;
        }
        // Everything but plain left-baseline text is placed by its second point.
        bool bySecondPoint = data.alignV != DRW_Text::VBaseLine;
        switch (data.alignH) {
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
        text.content = geo::wrapText(plainFromMText(data.text), data.height, width);
        addTextEntity(data, std::move(text), "MTEXT");
    }

    // Not supported yet: counted so the import report can name them.
    void addRay(const DRW_Ray&) override { skip("RAY"); }
    void addXline(const DRW_Xline&) override { skip("XLINE"); }
    void addSpline(const DRW_Spline*) override { skip("SPLINE"); }
    void addInsert(const DRW_Insert&) override { skip("INSERT"); }
    void addTrace(const DRW_Trace&) override { skip("TRACE"); }
    void add3dFace(const DRW_3Dface&) override { skip("3DFACE"); }
    void addSolid(const DRW_Solid&) override { skip("SOLID"); }
    void addDimAlign(const DRW_DimAligned*) override { skip("DIMENSION"); }
    void addDimLinear(const DRW_DimLinear*) override { skip("DIMENSION"); }
    void addDimRadial(const DRW_DimRadial*) override { skip("DIMENSION"); }
    void addDimDiametric(const DRW_DimDiametric*) override { skip("DIMENSION"); }
    void addDimAngular(const DRW_DimAngular*) override { skip("DIMENSION"); }
    void addDimAngular3P(const DRW_DimAngular3p*) override { skip("DIMENSION"); }
    void addDimOrdinate(const DRW_DimOrdinate*) override { skip("DIMENSION"); }
    void addLeader(const DRW_Leader*) override { skip("LEADER"); }
    void addHatch(const DRW_Hatch*) override { skip("HATCH"); }
    void addImage(const DRW_Image*) override { skip("IMAGE"); }

    // Tables and objects MicroCAD has no use for yet.
    void addViewport(const DRW_Viewport&) override {}
    void addDimStyle(const DRW_Dimstyle&) override {}
    void addVport(const DRW_Vport&) override {}
    void addTextStyle(const DRW_Textstyle&) override {}
    void addAppId(const DRW_AppId&) override {}
    void addKnot(const DRW_Entity&) override {}
    void linkImage(const DRW_ImageDef*) override {}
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

    [[nodiscard]] ImportResult finish(std::string documentName) {
        ImportResult result;
        auto& doc = result.document;
        doc.setName(std::move(documentName));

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
        const auto linetypeId = [&doc](const std::string& name) {
            if (sameName(name, "BYLAYER") || name.empty()) {
                return model::LinetypeId::byLayer();
            }
            const auto* linetype = doc.findLinetypeByName(name);
            return linetype != nullptr ? linetype->id : model::LinetypeId::continuous();
        };
        doc.setLineSettings({linetypeId(activeLinetype_), activeLineweight_, linetypeScale_});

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

        for (auto& pending : entities_) {
            doc.addEntity(
                std::move(pending.geometry), pending.layer, pending.color,
                linetypeId(pending.linetype), pending.lineweight, pending.linetypeScale
            );
        }
        report_.importedEntities = entities_.size();
        result.report = std::move(report_);
        return result;
    }

private:
    struct PendingEntity {
        model::EntityGeometry geometry;
        model::LayerId layer;
        model::ColorRgb color;
        std::string linetype;
        model::Lineweight lineweight;
        double linetypeScale{1.0};
    };

    static geo::Vec2 point(const DRW_Coord& c) { return geo::Vec2{c.x, c.y}; }

    model::LayerId upsertLayer(model::Layer layer) {
        if (const auto it = layerIndex_.find(layer.name); it != layerIndex_.end()) {
            layer.id = layers_[it->second].id;
            layers_[it->second] = std::move(layer);
            return layers_[it->second].id;
        }
        // "0" always gets id 1, like in a new MicroCAD drawing.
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

    void add(const DRW_Entity& e, model::EntityGeometry geometry) {
        if (inBlock_) {
            return;
        }
        if (e.space != DRW::ModelSpace) {
            skip("obiekt w arkuszu (paper space)");
            return;
        }
        entities_.push_back(PendingEntity{
            std::move(geometry), layerFor(e.layer), entityColor(e),
            e.lineType, fromDxfWeight(e.lWeight), e.ltypeScale > 0.0 ? e.ltypeScale : 1.0
        });
    }

    void addPolylineEntity(const DRW_Entity& e, geo::Polyline polyline, const char* typeName) {
        if (polyline.vertices.size() < 2) {
            skip(typeName);
            return;
        }
        add(e, std::move(polyline));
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
        if (inBlock_) {
            return;
        }
        ++report_.skippedEntities;
        ++report_.skippedByType[typeName];
    }

    std::vector<model::Layer> layers_;
    std::unordered_map<std::string, std::size_t> layerIndex_;
    std::uint64_t nextLayerId_{2};
    std::string activeLayerName_;
    std::vector<model::Linetype> linetypes_;
    std::unordered_map<std::string, std::string> layerLinetypes_;
    double linetypeScale_{1.0};
    std::string activeLinetype_{"BYLAYER"};
    model::Lineweight activeLineweight_{};
    std::vector<PendingEntity> entities_;
    ImportReport report_;
    bool inBlock_{false};
};

std::string readErrorText(DRW::error error) {
    switch (error) {
        case DRW::BAD_OPEN: return "Nie można otworzyć pliku DXF";
        case DRW::BAD_VERSION: return "Nieobsługiwana wersja pliku DXF";
        case DRW::BAD_READ_HEADER: return "Uszkodzony nagłówek pliku DXF";
        case DRW::BAD_READ_TABLES: return "Uszkodzone tabele w pliku DXF";
        case DRW::BAD_READ_BLOCKS: return "Uszkodzone bloki w pliku DXF";
        case DRW::BAD_READ_ENTITIES: return "Uszkodzone obiekty w pliku DXF";
        default: return "To nie jest poprawny plik DXF";
    }
}

/// AutoCAD 2018+ appends an "Embedded Object" (group 101) to MTEXT whose
/// groups 10, 11, 40... libdxfrw would take for the text's own. Drops each
/// one, from its 101 to the next group 0. ASCII DXF only.
std::string withoutEmbeddedObjects(const std::string& dxf) {
    std::string out;
    out.reserve(dxf.size());
    bool dropping = false;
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
        if (trimmed(code) == "101" && trimmed(value) == "Embedded Object") {
            dropping = true;
        } else if (trimmed(code) == "0") {
            dropping = false;
        }
        if (!dropping) {
            out += code;
            out += value;
        }
    }
    return out;
}

/// Rewrites the scratch copy only when it has embedded objects.
void dropEmbeddedObjects(const std::filesystem::path& path) {
    std::string content;
    {
        std::ifstream in{path, std::ios::binary};
        content.assign(std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{});
    }
    if (content.starts_with("AutoCAD Binary DXF") || content.find("Embedded Object") == std::string::npos) {
        return;
    }
    const std::string cleaned = withoutEmbeddedObjects(content);
    std::ofstream out{path, std::ios::binary | std::ios::trunc};
    out.write(cleaned.data(), static_cast<std::streamsize>(cleaned.size()));
}

class LibDxfrwReader final : public IDxfReader {
public:
    std::expected<ImportResult, DxfError> readFile(const std::filesystem::path& filePath) override {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(filePath, ec)) {
            return fail("Plik nie istnieje: " + utf8(filePath));
        }
        const ScratchFile scratch;
        std::filesystem::copy_file(filePath, scratch.path(), std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            return fail("Nie można odczytać pliku: " + ec.message());
        }

        dropEmbeddedObjects(scratch.path());

        Collector collector;
        dxfRW reader{scratch.narrow().c_str()};
        if (!reader.read(&collector, true)) {
            return fail(readErrorText(reader.getError()));
        }
        return collector.finish(utf8(filePath.stem()));
    }
};

// ---------------------------------------------------------------------------
// Writing
// ---------------------------------------------------------------------------

class Emitter final : public DRW_Interface {
public:
    Emitter(const model::Document& document, dxfRW& writer) : document_{document}, writer_{writer} {}

    /// Scale of every entity written, in file order.
    [[nodiscard]] const std::vector<double>& linetypeScales() const noexcept { return linetypeScales_; }

    void writeHeader(DRW_Header& data) override {
        if (const auto* active = document_.findLayer(document_.activeLayerId())) {
            data.addStr("$CLAYER", active->name, 8);
        }
        const auto& settings = document_.lineSettings();
        data.addDouble("$LTSCALE", settings.linetypeScale, 40);
        data.addInt("$CELWEIGHT", settings.lineweight.hundredths, 370);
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
            out.flags = (layer.frozen ? 0x01 : 0) | (layer.locked ? 0x04 : 0);
            const auto* linetype = document_.findLinetype(layer.linetype);
            out.lineType = linetype != nullptr ? linetype->name : "Continuous";
            out.lWeight = DRW_LW_Conv::dxfInt2lineWidth(layer.lineweight.hundredths);
            writer_.writeLayer(&out);
        }
    }

    void writeEntities() override {
        for (const auto& entity : document_.entities()) {
            std::visit([&](const auto& g) { write(entity, g); }, entity.geometry);
        }
    }

    void writeLTypes() override {
        for (const auto& linetype : document_.linetypes()) {
            DRW_LType out;
            out.name = linetype.name;
            out.desc = linetype.description;
            out.path = linetype.pattern;
            writer_.writeLineType(&out); // skips "Continuous", which it adds itself
        }
    }

    // Nothing else to write: libdxfrw adds the required default tables.
    void writeBlocks() override {}
    void writeBlockRecords() override {}
    void writeTextstyles() override {}
    void writeVports() override {}
    void writeDimstyles() override {}
    void writeObjects() override {}
    void writeAppId() override {}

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

    void setCommon(DRW_Entity& out, const model::Entity& entity) {
        const auto* layer = document_.findLayer(entity.layerId);
        out.layer = layer != nullptr ? layer->name : "0";
        if (entity.color.byLayer) {
            out.color = DRW::ColorByLayer;
            out.color24 = -1;
        } else {
            setColor(out.color, out.color24, entity.color);
        }
        if (const auto* linetype = document_.findLinetype(entity.linetype)) {
            out.lineType = linetype->name; // "BYLAYER" otherwise
        }
        out.lWeight = DRW_LW_Conv::dxfInt2lineWidth(entity.lineweight.hundredths);
        linetypeScales_.push_back(entity.linetypeScale);
    }

    static DRW_Coord coord(const geo::Vec2& p) { return DRW_Coord{p.x, p.y, 0.0}; }

    void write(const model::Entity& entity, const geo::LineSegment& g) {
        DRW_Line out;
        setCommon(out, entity);
        out.basePoint = coord(g.start);
        out.secPoint = coord(g.end);
        writer_.writeLine(&out);
    }

    void write(const model::Entity& entity, const geo::Circle& g) {
        DRW_Circle out;
        setCommon(out, entity);
        out.basePoint = coord(g.center);
        out.radious = g.radius;
        writer_.writeCircle(&out);
    }

    void write(const model::Entity& entity, const geo::Arc& g) {
        DRW_Arc out;
        setCommon(out, entity);
        out.basePoint = coord(g.center);
        out.radious = g.radius;
        out.staangle = g.startAngle.radians();
        out.endangle = g.endAngle.radians();
        writer_.writeArc(&out);
    }

    void write(const model::Entity& entity, const geo::Polyline& g) {
        DRW_LWPolyline out;
        setCommon(out, entity);
        out.flags = g.closed ? 0x01 : 0;
        for (const auto& v : g.vertices) {
            out.addVertex(DRW_Vertex2D{v.position.x, v.position.y, v.bulge});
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

    void write(const model::Entity& entity, const geo::Text& g) {
        if (g.content.find('\n') != std::string::npos) {
            writeMultiline(entity, g);
            return;
        }
        DRW_Text out;
        setCommon(out, entity);
        out.basePoint = coord(g.lineOrigin(0));
        out.secPoint = coord(g.position);
        out.height = g.height;
        out.text = textFromPlain(g.content);
        out.angle = g.rotation.degrees();
        out.alignH = static_cast<DRW_Text::HAlign>(g.alignH);
        out.alignV = static_cast<DRW_Text::VAlign>(g.alignV);
        writer_.writeText(&out);
    }

    void writeMultiline(const model::Entity& entity, const geo::Text& g) {
        DRW_MText out;
        setCommon(out, entity);
        // MTEXT has no baseline alignment: hang it from the top of line one.
        auto position = g.position;
        int row = 0;
        switch (g.alignV) {
            case geo::TextAlignV::Baseline:
                position += geo::Vec2{0.0, g.height}.rotated(g.rotation);
                break;
            case geo::TextAlignV::Top: break;
            case geo::TextAlignV::Middle: row = 1; break;
            case geo::TextAlignV::Bottom: row = 2; break;
        }
        out.basePoint = coord(position);
        out.height = g.height;
        out.widthscale = 0.0; // group 41, column width: no wrapping
        out.text = mtextFromPlain(g.content);
        out.angle = g.rotation.degrees();
        out.textgen = row * 3 + static_cast<int>(g.alignH) + 1; // group 71, attachment
        out.alignH = DRW_Text::HCenter; // group 72 = 1: left to right
        writer_.writeMText(&out);
    }

    const model::Document& document_;
    dxfRW& writer_;
    std::vector<double> linetypeScales_;
};

/// libdxfrw reads the linetype scale of an entity (group 48) but never writes
/// it, so this adds it to our own finished file. `scales` are in file order.
void insertLinetypeScales(const std::filesystem::path& path, const std::vector<double>& scales) {
    if (std::ranges::all_of(scales, [](double s) { return geo::isClose(s, 1.0); })) {
        return;
    }
    std::vector<std::string> lines;
    {
        std::ifstream in{path, std::ios::binary};
        for (std::string line; std::getline(in, line);) {
            lines.push_back(std::move(line));
        }
    }
    const auto trimmed = [](std::string_view s) {
        const auto first = s.find_first_not_of(" \r");
        return first == std::string_view::npos ? std::string_view{} : s.substr(first, s.find_last_not_of(" \r") - first + 1);
    };
    std::ofstream out{path, std::ios::binary | std::ios::trunc};
    bool inEntities = false;
    std::size_t next = 0;
    for (std::size_t i = 0; i + 1 < lines.size(); i += 2) {
        const auto code = trimmed(lines[i]);
        const auto value = trimmed(lines[i + 1]);
        out << lines[i] << '\n' << lines[i + 1] << '\n';
        if (code == "2" && value == "ENTITIES") {
            inEntities = true;
        } else if (code == "0" && value == "ENDSEC") {
            inEntities = false;
        } else if (inEntities && code == "6" && next < scales.size()) {
            // Group 6, the linetype, appears once in every entity.
            const double scale = scales[next++];
            if (!geo::isClose(scale, 1.0)) {
                out << " 48\n" << std::format("{}", scale) << '\n';
            }
        }
    }
}

class LibDxfrwWriter final : public IDxfWriter {
public:
    std::expected<void, DxfError> writeFile(
        const model::Document& document,
        const std::filesystem::path& filePath
    ) override {
        const ScratchFile scratch;
        std::vector<double> linetypeScales;
        {
            dxfRW writer{scratch.narrow().c_str()};
            Emitter emitter{document, writer};
            // AutoCAD 2007 ASCII: text is UTF-8, so Polish layer names survive.
            if (!writer.write(&emitter, DRW::AC1021, false)) {
                return fail("Nie można zapisać pliku DXF");
            }
            linetypeScales = emitter.linetypeScales();
        }
        // dxfRW::write reports success even when it could not open the file.
        std::error_code ec;
        if (!std::filesystem::exists(scratch.path(), ec) || std::filesystem::file_size(scratch.path(), ec) == 0) {
            return fail("Nie można utworzyć pliku tymczasowego DXF");
        }
        insertLinetypeScales(scratch.path(), linetypeScales);
        std::filesystem::copy_file(scratch.path(), filePath, std::filesystem::copy_options::overwrite_existing, ec);
        if (ec) {
            return fail("Nie można zapisać pliku: " + ec.message());
        }
        return {};
    }
};

} // namespace

std::unique_ptr<IDxfReader> makeDxfReader() {
    return std::make_unique<LibDxfrwReader>();
}

std::unique_ptr<IDxfWriter> makeDxfWriter() {
    return std::make_unique<LibDxfrwWriter>();
}

} // namespace opencad2d::io::dxf
