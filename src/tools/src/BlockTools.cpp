// BLOK (the selection becomes a block) and WSTAW (places one).

#include "BuiltinTools.hpp"

#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>
#include <opencad2d/core/model/Block.hpp>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

namespace opencad2d::tools::detail {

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
        std::ranges::sort(ids_); // draw order
        askName(host);
    }

    void onText(ToolHost& host, std::string_view line) override {
        name_ = trimmed(line);
        if (name_.empty()) {
            Tool::finish(host);
            return;
        }
        // What DXF does not allow in a name; "*" starts those programs make up.
        if (name_.find_first_of("<>/\\\":;?*|,=`") != std::string::npos) {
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
        host.prompt(std::format("BLOK Utworzono blok \"{}\" (obiektów: {}). WSTAW wstawia go ponownie.", name_, count));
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
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ == Stage::Name; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return stage_ == Stage::Point; }

    void start(ToolHost& host) override {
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
        if (keyword == "N" || keyword == "NAZWA") {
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

    void onText(ToolHost& host, std::string_view line) override {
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
        if (auto insert = insertAt(host.document(), point)) {
            host.execute(std::make_unique<core::commands::AddEntityCommand>(std::move(*insert), "WSTAW"));
        }
        markFinished();
    }

    void finish(ToolHost& host) override {
        const bool known = host.document().findBlock(host.settings().insertBlock) != nullptr;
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
        return out;
    }

private:
    enum class Stage { Name, Point, Scale, Rotation };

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
                host.prompt(std::format(
                    "WSTAW \"{}\": określ punkt wstawienia lub [Nazwa (N)/Skala (S)/Obrót (O)]:", chosen_.insertBlock
                ));
                break;
            case Stage::Scale:
                host.prompt(std::format("WSTAW Określ skalę <{}>:", chosen_.insertScaleX));
                break;
            case Stage::Rotation:
                host.prompt(std::format("WSTAW Określ kąt obrotu <{}>:", chosen_.insertRotation));
                break;
        }
    }

    [[nodiscard]] std::optional<model::Insert> insertAt(const model::Document& document, const geo::Vec2& point) const {
        auto block = document.findBlock(chosen_.insertBlock);
        if (!block) {
            return std::nullopt;
        }
        return model::Insert{
            std::move(block), point, chosen_.insertScaleX, chosen_.insertScaleY,
            geo::Angle::fromDegrees(chosen_.insertRotation).normalizedTwoPi()
        };
    }

    Stage stage_{Stage::Point};
    ToolSettings chosen_; ///< as of the last question, for the preview
};

} // namespace

std::unique_ptr<Tool> makeBlockTool(ToolKind kind) {
    if (kind == ToolKind::MakeBlock) {
        return std::make_unique<MakeBlockTool>();
    }
    return std::make_unique<InsertBlockTool>();
}

} // namespace opencad2d::tools::detail
