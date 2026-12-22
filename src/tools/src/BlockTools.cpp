// BLOK (the selection becomes a block) and WSTAW (places one).

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/commands/Paste.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>

#include <algorithm>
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

class MakeBlockTool final : public Tool {
public:
    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::MakeBlock; }
    [[nodiscard]] bool requiresSelection() const noexcept override { return true; }
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ == Stage::Name; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return stage_ == Stage::Base; }

    void start(ToolHost& host) override {
        for (const auto id : host.selection()) {
            const auto* entity = host.document().findEntity(id);
            if (entity != nullptr && !std::holds_alternative<model::SheetView>(entity->geometry)) {
                ids_.push_back(id); // sheet views stay on their sheet
            }
        }
        if (ids_.empty()) {
            host.prompt("BLOK Rzutnia nie może być częścią bloku.");
            markFinished();
            return;
        }
        ids_ = model::inDrawOrder(host.document(), ids_);
        askName(host);
    }

    void onText(ToolHost& host, std::string_view line) override {
        name_ = trimmed(line);
        if (name_.empty()) {
            Tool::finish(host);
            return;
        }
        if (!model::isValidBlockName(name_)) {
            host.prompt("BLOK Nazwa nie może zawierać znaków < > / \\ \" : ; ? * | , = `");
            askName(host);
            return;
        }
        if (!host.document().canDefineBlock(definition(host.document(), {}))) {
            host.prompt(std::format("BLOK Blok \"{}\" nie może zawierać samego siebie.", name_));
            askName(host);
            return;
        }
        if (host.document().findBlock(name_)) {
            stage_ = Stage::Confirm;
            host.prompt(std::format(
                "BLOK Blok \"{}\" już istnieje. Zmienić go we wszystkich miejscach? [Tak (T)/Nie (N)] <N>:", name_
            ));
            return;
        }
        askBase(host);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ != Stage::Confirm) {
            return false;
        }
        if (keyword == "T" || keyword == "TAK") {
            askBase(host);
        } else if (keyword == "N" || keyword == "NIE") {
            askName(host);
        } else {
            return false;
        }
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        if (stage_ != Stage::Base) {
            return;
        }
        auto block = definition(host.document(), point);
        auto change = std::make_unique<core::commands::CompositeCommand>("BLOK");
        change->add(std::make_unique<core::commands::DefineBlockCommand>(block));
        std::vector<core::commands::AddEntitiesCommand::NewEntitySpec> insert(1);
        insert.front().geometry = model::Insert{block, point, 1.0, 1.0, {}};
        const auto count = block->entities.size();
        change->add(std::make_unique<core::commands::ReplaceEntitiesCommand>(ids_, std::move(insert), "BLOK"));
        host.execute(std::move(change));
        host.settings().insertBlock = name_;
        host.clearSelection();
        const bool labelled = !model::attributesOf(*block).empty();
        host.prompt(std::format(
            "BLOK Utworzono blok \"{}\" (obiektów: {}). WSTAW wstawia go ponownie.{}", name_, count,
            labelled ? " Wartości atrybutów zmienisz w panelu Właściwości." : ""
        ));
        markFinished();
    }

    void finish(ToolHost& host) override {
        if (stage_ == Stage::Confirm) {
            askName(host); // the offered "Nie"
        } else {
            Tool::finish(host);
        }
    }

private:
    enum class Stage { Name, Confirm, Base };

    void askName(ToolHost& host) {
        stage_ = Stage::Name;
        host.prompt(std::format("BLOK Podaj nazwę bloku (obiektów: {}):", ids_.size()));
    }

    void askBase(ToolHost& host) {
        stage_ = Stage::Base;
        host.prompt("BLOK Określ punkt bazowy:");
    }

    [[nodiscard]] model::BlockPtr definition(const model::Document& document, const geo::Vec2& base) const {
        std::vector<model::Entity> entities;
        for (const auto id : ids_) {
            if (const auto* entity = document.findEntity(id)) {
                entities.push_back(*entity);
            }
        }
        return model::makeBlock(name_, base, std::move(entities));
    }

    Stage stage_{Stage::Name};
    std::vector<model::EntityId> ids_;
    std::string name_;
};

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
            host.prompt("WSTAW Rysunek nie ma bloków. Utwórz blok poleceniem BLOK.");
            markFinished();
            return;
        }
        ask(host, host.document().findBlock(host.settings().insertBlock) ? Stage::Point : Stage::Name);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ != Stage::Point) {
            return false;
        }
        if (!chosen_.insertSource && (keyword == "N" || keyword == "NAZWA")) {
            ask(host, Stage::Name);
        } else if (keyword == "S" || keyword == "SKALA") {
            ask(host, Stage::Scale);
        } else if (keyword == "O" || keyword == "OBRÓT") {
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
                host.prompt("WSTAW Skala nie może być zerem:");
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
            host.prompt(std::format("WSTAW Nie ma bloku \"{}\".", name));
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
            host.prompt(std::format(
                "WSTAW {} <{}>:", definition.attribute->prompt.empty() ? definition.content : definition.attribute->prompt,
                offered.empty() ? "brak" : offered
            ));
            return;
        }
        if (chosen_.insertSource) {
            host.execute(fromSource(host.document()));
            ask(host, Stage::Point); // signs come in numbers; Enter ends
            return;
        }
        host.execute(std::make_unique<core::commands::AddEntityCommand>(std::move(*insert_), "WSTAW"));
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
        return std::make_unique<core::commands::PasteCommand>(std::move(objects), geo::Vec2{}, "WSTAW");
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
                host.prompt(std::format("Bloki: {}", names));
                host.prompt(std::format("WSTAW Podaj nazwę bloku <{}>:", chosen_.insertBlock));
                break;
            }
            case Stage::Point:
                if (chosen_.insertSource) {
                    host.prompt(std::format(
                        "WSTAW \"{}\": określ punkt wstawienia lub [Skala (S)/Obrót (O)] <koniec>:",
                        std::get<model::Insert>(chosen_.insertSource->drawing->entities().front().geometry).blockName()
                    ));
                    break;
                }
                host.prompt(std::format(
                    "WSTAW \"{}\": określ punkt wstawienia lub [Nazwa (N)/Skala (S)/Obrót (O)]:", chosen_.insertBlock
                ));
                break;
            case Stage::Scale:
                host.prompt(std::format("WSTAW Określ skalę <{}>:", chosen_.insertScaleX));
                break;
            case Stage::Rotation:
                host.prompt(std::format(
                    "WSTAW Określ kąt obrotu <{}>:",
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
        if (!block) {
            return std::nullopt;
        }
        const double scale = source ? source->scale : 1.0;
        return model::Insert{
            std::move(block), point, chosen_.insertScaleX * scale, chosen_.insertScaleY * scale,
            geo::Angle::fromDegrees(chosen_.insertRotation).normalizedTwoPi(), {}
        };
    }

    Stage stage_{Stage::Point};
    ToolSettings chosen_; ///< as of the last question, for the preview
    std::optional<model::Insert> insert_; ///< placed, waiting for its values
    std::size_t value_{0};                ///< the attribute asked about
    std::string typed_;
};

} // namespace

std::unique_ptr<Tool> makeBlockTool(ToolKind kind) {
    if (kind == ToolKind::MakeBlock) {
        return std::make_unique<MakeBlockTool>();
    }
    return std::make_unique<InsertBlockTool>();
}

} // namespace microcad::tools::detail
