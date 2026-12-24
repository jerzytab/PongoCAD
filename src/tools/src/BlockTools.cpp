// INSERT (places a block).

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/BlockAlignment.hpp>

#include <cmath>
#include <string>
#include <utility>
#include <vector>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;
namespace model = core::model;

std::string trimmed(std::string_view text) {
    const auto first = text.find_first_not_of(' ');
    return first == std::string_view::npos ? std::string{}
                                           : std::string{text.substr(first, text.find_last_not_of(' ') - first + 1)};
}

class InsertBlockTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::InsertBlock; }
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ == Stage::Name || stage_ == Stage::Value; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return stage_ == Stage::Point; }

    void start(ToolHost& host) override {
        if (host.settings().insertSource) {
            ask(host, Stage::Point);
            return;
        }
        if (host.document().blocks().empty()) {
            host.prompt("INSERT The drawing has no blocks. Create one with BLOCK.");
            markFinished();
            return;
        }
        ask(host, host.document().findBlock(host.settings().insertBlock) ? Stage::Point : Stage::Name);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ != Stage::Point) {
            return false;
        }
        if (!chosen_.insertSource && keyword == "N") {
            ask(host, Stage::Name);
        } else if (keyword == "S") {
            ask(host, Stage::Scale);
        } else if (keyword == "R") {
            ask(host, Stage::Rotation);
        } else {
            return false;
        }
        return true;
    }

    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return stage_ == Stage::Rotation ? NumberKind::Turn : NumberKind::Length;
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (stage_ == Stage::Scale) {
            if (geo::isZero(value)) {
                host.prompt("INSERT The scale cannot be zero:");
                return false;
            }
            host.settings().insertScaleX = host.settings().insertScaleY = value;
        } else if (stage_ == Stage::Rotation) {
            host.settings().insertRotation = value;
        } else {
            return false;
        }
        ask(host, Stage::Point);
        return true;
    }

    void onTextChanged(std::string_view typed) override { typed_ = typed; }

    void onText(ToolHost& host, std::string_view line) override {
        if (stage_ == Stage::Value) {
            answerValue(host, line);
            return;
        }
        const auto name = trimmed(line);
        if (name.empty()) {
            finish(host);
        } else if (const auto block = host.document().findBlock(name)) {
            host.settings().insertBlock = block->name;
            ask(host, Stage::Point);
        } else {
            host.prompt(msg("INSERT There is no block \"{}\".", name));
            ask(host, Stage::Name);
        }
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (stage_ != Stage::Point) {
            return;
        }
        insert_ = insertAt(host.document(), point);
        if (insert_) {
            value_ = 0;
            askValue(host);
        } else {
            markFinished();
        }
    }

    void finish(ToolHost& host) override {
        if (stage_ == Stage::Value) {
            answerValue(host, std::string{typed_});
            return;
        }
        const bool known = host.settings().insertSource || host.document().findBlock(host.settings().insertBlock) != nullptr;
        if (stage_ != Stage::Point && known) {
            ask(host, Stage::Point); // keep the offered value
        } else {
            Tool::finish(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const model::Document& document,
        std::span<const model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (stage_ == Stage::Point) {
            if (auto insert = insertAt(document, target)) {
                out.shapes.push_back(PreviewShape{std::move(*insert), PreviewStyle::Rubber});
            }
        }
        if (stage_ == Stage::Value) {
            auto insert = *insert_;
            giveValue(insert, typed_);
            out.labels.push_back(PreviewLabel{target, 18.0, -24.0, typed_ + "|", true});
            out.shapes.push_back(PreviewShape{std::move(insert), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    enum class Stage { Name, Point, Scale, Rotation, Value };

    /// Asks for the next value, or adds the insert after the last one.
    void askValue(ToolHost& host) {
        const auto definitions = model::attributesOf(*insert_->block);
        if (value_ < definitions.size()) {
            stage_ = Stage::Value;
            const auto& definition = *definitions[value_];
            const auto& offered = definition.attribute->defaultValue;
            host.prompt(msg(
                "INSERT {} <{}>:", definition.attribute->prompt.empty() ? definition.content : definition.attribute->prompt,
                offered.empty() ? Message{"none"} : Message::verbatim(offered)
            ));
            return;
        }
        if (chosen_.insertSource) {
            host.execute(fromSource(host.document()));
            ask(host, Stage::Point); // signs come in numbers; Enter ends
            return;
        }
        host.execute(std::make_unique<core::commands::AddEntityCommand>(std::move(*insert_), "INSERT"));
        markFinished();
    }

    /// Brings the layers and line types of the block with it.
    [[nodiscard]] std::unique_ptr<core::commands::Command> fromSource(const model::Document& document) {
        auto objects = std::make_shared<model::Document>(*chosen_.insertSource->drawing);
        auto entity = objects->entities().front();
        entity.geometry = std::move(*insert_);
        if (entity.layerId == model::LayerId{1}) {
            // Tables are matched by name.
            const auto* current = document.findLayer(document.activeLayerId());
            const auto* same = objects->findLayerByName(current->name);
            entity.layerId = same != nullptr ? same->id : objects->addLayer(current->name, current->color);
            entity.color = document.activeColor();
            entity.lineweight = document.lineSettings().lineweight;
        }
        objects->clearEntities();
        objects->restoreEntity(entity);
        return std::make_unique<core::commands::PasteCommand>(std::move(objects), geo::Vec2{}, "INSERT");
    }

    /// The insert with a value for the attribute asked about; empty: the default.
    void giveValue(model::Insert& insert, std::string_view typed) const {
        const auto& definition = *model::attributesOf(*insert.block)[value_];
        auto value = trimmed(typed);
        model::setAttributeValue(insert, definition.content, value.empty() ? definition.attribute->defaultValue : value);
    }

    void answerValue(ToolHost& host, std::string_view typed) {
        giveValue(*insert_, typed);
        typed_.clear();
        ++value_;
        askValue(host);
    }

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        chosen_ = host.settings();
        switch (stage) {
            case Stage::Name: {
                std::string names;
                for (const auto& block : host.document().blocks()) {
                    names += (names.empty() ? "" : ", ") + block->name;
                }
                host.prompt(msg("Blocks: {}", names));
                host.prompt(msg("INSERT Enter the block name <{}>:", chosen_.insertBlock));
                break;
            }
            case Stage::Point:
                if (chosen_.insertSource) {
                    host.prompt(msg(
                        "INSERT \"{}\": specify the insertion point or [Scale (S)/Rotate (R)] <done>:",
                        std::get<model::Insert>(chosen_.insertSource->drawing->entities().front().geometry).blockName()
                    ));
                    break;
                }
                host.prompt(msg(
                    "INSERT \"{}\": specify the insertion point or [Name (N)/Scale (S)/Rotate (R)]:", chosen_.insertBlock
                ));
                break;
            case Stage::Scale:
                host.prompt(msg("INSERT Specify the scale <{}>:", chosen_.insertScaleX));
                break;
            case Stage::Rotation:
                host.prompt(msg(
                    "INSERT Specify the rotation angle <{}>:",
                    model::formatTurn(host.document().units(), geo::Angle::fromDegrees(chosen_.insertRotation).radians())
                ));
                break;
            case Stage::Value:
                break; // see askValue()
        }
    }

    [[nodiscard]] std::optional<model::Insert> insertAt(const model::Document& document, const geo::Vec2& point) const {
        const auto& source = chosen_.insertSource;
        const auto own = source ? std::get<model::Insert>(source->drawing->entities().front().geometry).block : nullptr;
        auto block = document.findBlock(own ? own->name : chosen_.insertBlock);
        if (!block) {
            block = own; // the one in the drawing goes first, as when pasting
        }
        if (block && !source) {
            const auto& looks = block->traits.behavior.looks.all;
            if (const auto look = std::ranges::find(looks, chosen_.insertLook, &model::BlockLooks::Look::name); look != looks.end()) {
                block = model::withLook(block, static_cast<std::size_t>(look - looks.begin()));
            }
        }
        if (!block) {
            return std::nullopt;
        }
        const auto annotation = model::newAnnotation(document, block->traits.annotative);
        const double scale = (source ? source->scale : model::insertScale(*block, document.units())) * annotation.unitsPerMm();
        const double scaleX = chosen_.insertScaleX * scale;
        const double scaleY = chosen_.insertScaleY * scale;
        model::Insert insert{
            block, point, scaleX, block->traits.uniformScale ? std::copysign(scaleX, scaleY) : scaleY,
            (geo::Angle::fromDegrees(chosen_.insertRotation) + document.ucs().angle).normalizedTwoPi(), {}
        };
        insert.annotation = annotation;
        const auto turned = model::alignedInDrawing(document, insert, point, pickReach());
        return turned ? turned : insert;
    }

    Stage stage_{Stage::Point};
    ToolSettings chosen_; ///< as of the last question, for the preview
    std::optional<model::Insert> insert_; ///< placed, waiting for its values
    std::size_t value_{0};                ///< the attribute asked about
    std::string typed_;
};

} // namespace

std::unique_ptr<Tool> makeInsertBlockTool() {
    return std::make_unique<InsertBlockTool>();
}

} // namespace microcad::tools::detail
