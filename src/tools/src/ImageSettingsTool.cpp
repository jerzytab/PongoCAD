// IMAGEFRAME, XCLIPFRAME and IMAGEQUALITY for the whole drawing, TRANSPARENCY
// for the selected images.

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/model/ImageSettings.hpp>
#include <microcad/core/model/RasterImage.hpp>

#include <cmath>
#include <string_view>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

/// Asks once and ends.
class ImageSettingsTool final : public Tool {
public:
    explicit ImageSettingsTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return kind_ == ToolKind::ImageTransparency; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return false; }
    void onPoint(ToolHost& host, const geo::Vec2& /*point*/) override { ask(host); }

    void start(ToolHost& host) override {
        if (kind_ == ToolKind::ImageTransparency && images(host).empty()) {
            host.prompt("TRANSPARENCY There are no images among the selected objects.");
            markFinished();
            return;
        }
        ask(host);
    }

    /// As in AutoCAD, where these are numbers.
    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        for (const int mode : {0, 1, 2}) {
            if (asksForFrames() && value == static_cast<double>(mode)) {
                setFrames(host, static_cast<model::FrameMode>(mode));
                return true;
            }
        }
        return false;
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (asksForFrames()) {
            if (keyword != "H" && keyword != "P" && keyword != "S") {
                return false;
            }
            setFrames(host, keyword == "H" ? model::FrameMode::Hidden : keyword == "P" ? model::FrameMode::Printed : model::FrameMode::ScreenOnly);
        } else if (kind_ == ToolKind::ImageQuality) {
            if (keyword != "H" && keyword != "D") {
                return false;
            }
            auto settings = host.document().imageSettings();
            settings.draft = keyword == "D";
            set(host, settings);
        } else {
            if (keyword != "Y" && keyword != "N") {
                return false;
            }
            setTransparent(host, keyword == "Y");
        }
        return true;
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& /*document*/, std::span<const model::EntityId> /*selection*/, const geo::Vec2& /*target*/
    ) const override {
        return {};
    }

private:
    [[nodiscard]] bool asksForFrames() const noexcept {
        return kind_ == ToolKind::ImageFrames || kind_ == ToolKind::ReferenceFrames;
    }

    [[nodiscard]] static std::vector<model::Entity> images(const ToolHost& host) {
        std::vector<model::Entity> out;
        for (const auto id : host.selection()) {
            const auto* entity = host.document().findEntity(id);
            if (entity != nullptr && std::holds_alternative<model::RasterImage>(entity->geometry)) {
                out.push_back(*entity);
            }
        }
        return out;
    }

    void setFrames(ToolHost& host, model::FrameMode mode) {
        auto settings = host.document().imageSettings();
        (kind_ == ToolKind::ImageFrames ? settings.imageFrames : settings.clipFrames) = mode;
        set(host, settings);
    }

    void set(ToolHost& host, const model::ImageSettings& settings) {
        if (settings != host.document().imageSettings()) {
            host.execute(std::make_unique<core::commands::SetImageSettingsCommand>(settings));
        }
        host.prompt("Command:");
        markFinished();
    }

    void setTransparent(ToolHost& host, bool on) {
        std::vector<model::Entity> before;
        std::vector<model::Entity> after;
        for (auto& entity : images(host)) {
            if (std::get<model::RasterImage>(entity.geometry).transparent != on) {
                before.push_back(entity);
                std::get<model::RasterImage>(entity.geometry).transparent = on;
                after.push_back(std::move(entity));
            }
        }
        if (!after.empty()) {
            host.execute(std::make_unique<core::commands::ModifyEntitiesCommand>(std::move(before), std::move(after), "TRANSPARENCY"));
        }
        host.prompt("Command:");
        markFinished();
    }

    void ask(ToolHost& host) const {
        const auto& now = host.document().imageSettings();
        if (kind_ == ToolKind::ImageFrames) {
            host.prompt(msg("IMAGEFRAME Frames of images [Hidden (H)/Printed too (P)/On the screen only (S)] (now {}):", static_cast<int>(now.imageFrames)));
        } else if (kind_ == ToolKind::ReferenceFrames) {
            host.prompt(msg("XCLIPFRAME Frames of clipped underlays and blocks [Hidden (H)/Printed too (P)/On the screen only (S)] (now {}):", static_cast<int>(now.clipFrames)));
        } else if (kind_ == ToolKind::ImageQuality) {
            host.prompt("IMAGEQUALITY Images on the screen [High quality (H)/Draft, faster (D)]:");
        } else {
            host.prompt("TRANSPARENCY Should what lies below show through see-through parts of the images? [Yes (Y)/No (N)]:");
        }
    }

    ToolKind kind_;
};

} // namespace

std::unique_ptr<Tool> makeImageSettingsTool(ToolKind kind) {
    return std::make_unique<ImageSettingsTool>(kind);
}

} // namespace microcad::tools::detail
