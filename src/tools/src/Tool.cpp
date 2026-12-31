#include <pongocad/tools/Tool.hpp>

#include "BuiltinTools.hpp"

#include <pongocad/core/model/Associations.hpp>

#include <algorithm>

namespace pongocad::tools {

void detail::addChanged(
    ToolPreview& preview,
    const core::model::Document& document,
    std::span<const core::model::EntityId> ids,
    const std::function<core::model::EntityGeometry(const core::model::Entity&)>& changed
) {
    if (ids.size() > kMaxGhosts) {
        // Some from the whole selection, so that its shape is seen; without what follows them.
        const std::size_t step = (ids.size() + kMaxGhosts - 1) / kMaxGhosts;
        for (std::size_t i = 0; i < ids.size(); i += step) {
            if (const auto* entity = document.findEntity(ids[i])) {
                preview.shapes.push_back(PreviewShape{changed(*entity), PreviewStyle::Ghost});
            }
        }
        return;
    }
    // Comes in the order of the drawing, that is of the ids.
    auto followers = core::model::followersOf(document, ids, changed);
    for (const auto id : ids) {
        const auto* entity = document.findEntity(id);
        if (entity != nullptr && !std::ranges::binary_search(followers, id, {}, &core::model::Entity::id)) {
            preview.shapes.push_back(PreviewShape{changed(*entity), PreviewStyle::Ghost});
        }
    }
    for (auto& follower : followers) {
        preview.shapes.push_back(PreviewShape{std::move(follower.geometry), PreviewStyle::Ghost});
    }
}

bool Tool::wantsMoreObjects() const noexcept {
    return false;
}

bool Tool::requiresSelection() const noexcept {
    return false;
}

void ToolHost::prompt(const Message& message) {
    const bool ofScript = message.polish() == message.english();
    if (PromptChoices choices{message}; ofScript || !choices.empty() || message.english().starts_with("Command:")) {
        settings().choices = std::move(choices); // else a remark, or a question for which the tool still knows the last ones
    }
    show(message.shown());
}

void Tool::start(ToolHost& /*host*/) {}

bool Tool::onNumber(ToolHost& /*host*/, double /*value*/, const core::geometry::Vec2& /*cursor*/) {
    return false;
}

bool Tool::onKeyword(ToolHost& /*host*/, std::string_view /*keyword*/) {
    return false;
}

void Tool::finish(ToolHost& host) {
    host.prompt("Command:");
    markFinished();
}

void Tool::cancel(ToolHost& host) {
    host.prompt("Command: *Cancel*");
    markFinished();
}

bool Tool::acquiresPoints() const noexcept {
    return true;
}

NumberKind Tool::numberKind() const noexcept {
    return NumberKind::Length;
}

bool Tool::treatsPairAsRelative() const noexcept {
    return false;
}

bool Tool::wantsText() const noexcept {
    return false;
}

bool Tool::showsTypedText() const noexcept {
    return true;
}

void Tool::onTextChanged(std::string_view /*typed*/) {}

void Tool::onText(ToolHost& /*host*/, std::string_view /*line*/) {}

std::optional<core::geometry::Vec2> Tool::trackingBase() const noexcept {
    return std::nullopt;
}

ToolPreview Tool::preview(
    const core::model::Document& /*document*/,
    std::span<const core::model::EntityId> /*selection*/,
    const core::geometry::Vec2& /*target*/
) const {
    return {};
}

std::optional<core::geometry::Vec2> Tool::lastPoint() const noexcept {
    if (points_.empty()) {
        return std::nullopt;
    }
    return points_.back();
}

bool Tool::isFinished() const noexcept {
    return finished_;
}

void Tool::markFinished() noexcept {
    finished_ = true;
}

std::unique_ptr<Tool> makeTool(ToolKind kind) {
    switch (kind) {
        case ToolKind::None:
        case ToolKind::Script: // needs the script
        case ToolKind::LispQuestion:
            return nullptr;
        case ToolKind::ConstructionLine:
        case ToolKind::Ray:
            return detail::makeConstructionLineTool(kind);
        case ToolKind::Line:
        case ToolKind::Polyline:
        case ToolKind::DrawSign:
        case ToolKind::Rectangle:
        case ToolKind::Polygon:
        case ToolKind::Circle:
        case ToolKind::Arc:
        case ToolKind::Point:
        case ToolKind::PointMultiple:
        case ToolKind::Ellipse:
        case ToolKind::EllipseCenter:
        case ToolKind::EllipseArc:
        case ToolKind::Spline:
            return detail::makeDrawTool(kind);
        case ToolKind::Move:
        case ToolKind::Copy:
        case ToolKind::Rotate:
        case ToolKind::Scale:
        case ToolKind::Mirror:
        case ToolKind::Offset:
        case ToolKind::Erase:
            return detail::makeModifyTool(kind);
        case ToolKind::Trim:
        case ToolKind::Extend:
        case ToolKind::Lengthen:
        case ToolKind::Fillet:
        case ToolKind::Chamfer:
        case ToolKind::Blend:
        case ToolKind::Break:
        case ToolKind::BreakAtPoint:
        case ToolKind::Join:
            return detail::makeEditTool(kind);
        case ToolKind::Distance:
        case ToolKind::Area:
        case ToolKind::MeasureRadius:
        case ToolKind::MeasureAngle:
        case ToolKind::PointCoordinates:
        case ToolKind::List:
            return detail::makeInquiryTool(kind);
        case ToolKind::LayerMakeCurrent:
        case ToolKind::LayerOff:
        case ToolKind::LayerFreeze:
        case ToolKind::LayerLock:
        case ToolKind::LayerUnlock:
        case ToolKind::LayersOn:
        case ToolKind::LayersThaw:
        case ToolKind::LayerIsolate:
        case ToolKind::LayerUnisolate:
        case ToolKind::ToCurrentLayer:
        case ToolKind::MatchLayer:
            return detail::makeLayerTool(kind);
        case ToolKind::MergeLayers:
        case ToolKind::DeleteLayers:
        case ToolKind::CopyToLayer:
        case ToolKind::LayerIsolateInView:
            return detail::makeLayerContentTool(kind);
        case ToolKind::DrawOrder:
        case ToolKind::BringToFront:
        case ToolKind::SendToBack:
        case ToolKind::BringAbove:
        case ToolKind::SendBelow:
            return detail::makeDrawOrderTool(kind);
        case ToolKind::MeasureGeometry:
            return detail::makeMeasureGeometryTool();
        case ToolKind::Divide:
        case ToolKind::Measure:
            return detail::makeDivideTool(kind);
        case ToolKind::ClipInsert:
        case ToolKind::ClipImage:
        case ToolKind::ClipView:
            return detail::makeClipTool(kind);
        case ToolKind::ImageFrames:
        case ToolKind::ReferenceFrames:
        case ToolKind::ImageQuality:
        case ToolKind::ImageTransparency:
            return detail::makeImageSettingsTool(kind);
        case ToolKind::AddLeaderLine:
        case ToolKind::RemoveLeaderLine:
        case ToolKind::CollectLeaders:
            return detail::makeLeaderLinesTool(kind);
        case ToolKind::AlignImage:
            return detail::makeAlignImageTool();
        case ToolKind::Slope:
            return detail::makeSlopeTool();
        case ToolKind::Opening:
            return detail::makeOpeningTool();
        case ToolKind::Ucs:
        case ToolKind::UcsOrigin:
        case ToolKind::UcsObject:
        case ToolKind::UcsRotate:
        case ToolKind::UcsAxisX:
        case ToolKind::UcsAxisY:
        case ToolKind::UcsView:
        case ToolKind::UcsPrevious:
        case ToolKind::UcsWorld:
            return detail::makeUcsTool(kind);
        case ToolKind::PickDirection:
            return detail::makePickDirectionTool();
        case ToolKind::PickPoint:
        case ToolKind::PickObjects:
            return detail::makePickTool(kind);
        case ToolKind::Boundary:
            return detail::makeBoundaryTool();
        case ToolKind::MakeRegion:
        case ToolKind::UniteRegions:
        case ToolKind::SubtractRegions:
        case ToolKind::IntersectRegions:
            return detail::makeRegionTool(kind);
        case ToolKind::RevisionCloud:
            return detail::makeRevisionCloudTool();
        case ToolKind::Donut:
            return detail::makeDonutTool();
        case ToolKind::Multiline:
        case ToolKind::MultilineEdit:
            return detail::makeMultilineTool(kind);
        case ToolKind::Wipeout:
            return detail::makeWipeoutTool();
        case ToolKind::PolylineEdit:
            return detail::makePolylineEditTool();
        case ToolKind::SplineEdit:
            return detail::makeSplineEditTool();
        case ToolKind::SetByLayer:
        case ToolKind::ScaleText:
        case ToolKind::JustifyText:
        case ToolKind::AlignLeaders:
            return detail::makeSelectedObjectsTool(kind);
        case ToolKind::Group:
        case ToolKind::Ungroup:
            return detail::makeGroupTool(kind);
        case ToolKind::AlignObjects:
            return detail::makeAlignObjectsTool();
        case ToolKind::AlignTexts:
            return detail::makeAlignTextsTool();
        case ToolKind::HideObjects:
        case ToolKind::IsolateObjects:
        case ToolKind::ShowObjects:
            return detail::makeObjectVisibilityTool(kind);
        case ToolKind::SelectTouching:
            return detail::makeSelectTouchingTool();
        case ToolKind::Solid:
            return detail::makeSolidTool();
        case ToolKind::ChangeSpace:
            return detail::makeChangeSpaceTool();
        case ToolKind::Stretch:
            return detail::makeStretchTool();
        case ToolKind::MatchProperties:
            return detail::makeMatchTool();
        case ToolKind::Array:
        case ToolKind::ArrayPreview:
            return detail::makeArrayTool(kind);
        case ToolKind::CopyClip:
        case ToolKind::CutClip:
        case ToolKind::CopyBase:
        case ToolKind::Paste:
            return detail::makeClipboardTool(kind);
        case ToolKind::TextSingle:
        case ToolKind::TextMultiline:
        case ToolKind::DefineAttribute:
            return detail::makeTextTool(kind);
        case ToolKind::Hatch:
        case ToolKind::Gradient:
            return detail::makeHatchTool(kind);
        case ToolKind::BlockLength:
            return detail::makeBlockParameterTool(core::model::BlockParameterKind::Length);
        case ToolKind::BlockTurn:
            return detail::makeBlockParameterTool(core::model::BlockParameterKind::Turn);
        case ToolKind::BlockFlip:
            return detail::makeBlockParameterTool(core::model::BlockParameterKind::Flip);
        case ToolKind::BlockPlace:
            return detail::makeBlockParameterTool(core::model::BlockParameterKind::Place);
        case ToolKind::BlockSize:
            return detail::makeBlockParameterTool(core::model::BlockParameterKind::Length, detail::BlockPair::Size);
        case ToolKind::BlockPolar:
            return detail::makeBlockParameterTool(core::model::BlockParameterKind::Length, detail::BlockPair::Polar);
        case ToolKind::BlockAlign:
            return detail::makeBlockParameterTool(std::nullopt);
        case ToolKind::BlockStretch:
            return detail::makeBlockActionTool(core::model::BlockActionKind::Stretch);
        case ToolKind::BlockMove:
            return detail::makeBlockActionTool(core::model::BlockActionKind::Move);
        case ToolKind::BlockArray:
            return detail::makeBlockActionTool(core::model::BlockActionKind::Array);
        case ToolKind::BlockScale:
            return detail::makeBlockActionTool(core::model::BlockActionKind::Scale);
        case ToolKind::Constraint:
            return makeConstraintTool(std::nullopt);
        case ToolKind::DimensionalConstraint:
            return makeMeasureTool(std::nullopt);
        case ToolKind::AutoConstrain:
        case ToolKind::RemoveConstraints:
            return detail::makeSelectedTiesTool(kind);
        case ToolKind::BlockListGrip:
            return detail::makeBlockListGripTool();
        case ToolKind::SheetView:
        case ToolKind::Views:
        case ToolKind::TwoSheetViews:
        case ToolKind::ThreeSheetViews:
        case ToolKind::FourSheetViews:
            return detail::makeSheetViewTool(kind);
        case ToolKind::InsertBlock:
            return detail::makeInsertBlockTool();
        case ToolKind::Dimension:
        case ToolKind::DimLinear:
        case ToolKind::DimAligned:
        case ToolKind::DimRadius:
        case ToolKind::DimDiameter:
        case ToolKind::DimAngular:
        case ToolKind::DimBaseline:
        case ToolKind::DimContinue:
        case ToolKind::DimArcLength:
        case ToolKind::DimOrdinate:
        case ToolKind::DimJogged:
            return detail::makeDimensionTool(kind);
        case ToolKind::QuickDimension:
            return detail::makeQuickDimensionTool();
        case ToolKind::CenterMark:
            return detail::makeCenterMarkTool();
        case ToolKind::DimSpace:
        case ToolKind::DimBreak:
        case ToolKind::DimTextHome:
        case ToolKind::DimTextAngle:
        case ToolKind::DimTextLeft:
        case ToolKind::DimTextCenter:
        case ToolKind::DimTextRight:
        case ToolKind::DimOblique:
        case ToolKind::DimUpdate:
        case ToolKind::DimReassociate:
        case ToolKind::DimDisassociate:
            return detail::makeDimensionEditTool(kind);
        case ToolKind::ObjectSnap:
            return detail::makeObjectSnapTool();
        case ToolKind::Leader:
            return detail::makeLeaderTool();
        case ToolKind::Table:
            return detail::makeTableTool();
    }
    return nullptr;
}

} // namespace pongocad::tools
