// TEKST (each line its own object), WTEKST (one object, many lines) and DEFATR
// (the place of a block attribute).

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Text.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Block.hpp>

#include <string>
#include <utility>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;

class TextTool final : public Tool {
public:
    explicit TextTool(ToolKind kind) : kind_{kind}, multiline_{kind == ToolKind::TextMultiline} {
        text_.alignV = multiline_ ? geo::TextAlignV::Top : geo::TextAlignV::Baseline;
    }

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ == Stage::Typing || asks(); }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return !wantsText(); }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    void start(ToolHost& host) override {
        const auto& style = host.document().currentTextStyle();
        text_.style = style;
        text_.height = style.fixedHeight > 0.0 ? style.fixedHeight : host.settings().textHeight;
        if (kind_ == ToolKind::DefineAttribute) {
            text_.attribute.emplace();
            ask(host, Stage::Tag);
            return;
        }
        askPosition(host);
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ != Stage::Position) {
            return false;
        }
        if (keyword == "L" || keyword == "LEWO") {
            text_.alignH = geo::TextAlignH::Left;
        } else if (keyword == "S" || keyword == "ŚRODEK") {
            text_.alignH = geo::TextAlignH::Center;
        } else if (keyword == "P" || keyword == "PRAWO") {
            text_.alignH = geo::TextAlignH::Right;
        } else if (text_.attribute && (keyword == "U" || keyword == "UKRYTY")) {
            text_.attribute->hidden = !text_.attribute->hidden;
        } else {
            return false;
        }
        askPosition(host);
        return true;
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (stage_) {
            case Stage::Position:
                text_.position = point;
                points_.push_back(point);
                if (text_.style.fixedHeight > 0.0) {
                    afterHeight(host);
                    break;
                }
                stage_ = Stage::Height;
                host.prompt(std::format("{} Określ wysokość <{}>:", name(), shownLength(host.document(), text_.height)));
                break;
            case Stage::Height:
                setHeight(host, text_.position.distanceTo(point));
                break;
            case Stage::Rotation:
                setRotation(host, (point - text_.position).angle());
                break;
            case Stage::Tag:
            case Stage::Question:
            case Stage::Default:
            case Stage::Typing:
                break;
        }
    }

    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return stage_ == Stage::Rotation ? NumberKind::Direction : NumberKind::Length;
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        if (stage_ == Stage::Height) {
            return setHeight(host, value);
        }
        if (stage_ == Stage::Rotation) {
            setRotation(host, geo::Angle::fromDegrees(value));
            return true;
        }
        return false;
    }

    void onTextChanged(std::string_view typed) override { typed_ = typed; }

    void onText(ToolHost& host, std::string_view line) override {
        if (asks()) {
            answer(host, line);
            return;
        }
        typed_.clear();
        if (line.find_first_not_of(' ') == std::string_view::npos) {
            complete(host);
            return;
        }
        if (multiline_) {
            text_.content += text_.content.empty() ? "" : "\n";
            text_.content += line;
            return;
        }
        auto entity = text_;
        entity.content = line;
        add(host, entity);
        text_.position += geo::Vec2{0.0, -text_.lineSpacing()}.rotated(text_.rotation);
    }

    /// Enter accepts the offered height and angle, then ends the text.
    void finish(ToolHost& host) override {
        switch (stage_) {
            case Stage::Tag:
                if (typed_.empty()) {
                    Tool::finish(host);
                    break;
                }
                [[fallthrough]];
            case Stage::Question:
            case Stage::Default:
                answer(host, std::string{typed_});
                break;
            case Stage::Position:
                Tool::finish(host);
                break;
            case Stage::Height:
                setHeight(host, text_.height);
                break;
            case Stage::Rotation:
                setRotation(host, text_.rotation);
                break;
            case Stage::Typing:
                if (!typed_.empty()) {
                    onText(host, std::string{typed_});
                }
                if (!isFinished()) {
                    complete(host);
                }
                break;
        }
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& document,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (asks()) {
            out.labels.push_back(PreviewLabel{target, 18.0, -24.0, typed_ + "|", true});
        } else if (stage_ == Stage::Height || stage_ == Stage::Rotation) {
            addGuide(out, text_.position, target);
            if (stage_ == Stage::Height) {
                out.labels.push_back(PreviewLabel{
                    target, 18.0, -24.0, shownLength(document, text_.position.distanceTo(target)), true
                });
            }
        } else if (stage_ == Stage::Typing) {
            auto shown = text_;
            shown.content += shown.content.empty() ? "" : "\n";
            shown.content += typed_ + "|";
            out.shapes.push_back(PreviewShape{std::move(shown), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    enum class Stage { Tag, Question, Default, Position, Height, Rotation, Typing };

    /// One of the questions DEFATR begins with.
    [[nodiscard]] bool asks() const noexcept {
        return stage_ == Stage::Tag || stage_ == Stage::Question || stage_ == Stage::Default;
    }

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        if (stage == Stage::Tag) {
            host.prompt("DEFATR Podaj nazwę atrybutu (bez spacji, np. NUMER):");
        } else if (stage == Stage::Question) {
            host.prompt(std::format("DEFATR Podaj pytanie zadawane przy wstawianiu <{}>:", text_.content));
        } else {
            host.prompt("DEFATR Podaj wartość domyślną <brak>:");
        }
    }

    void answer(ToolHost& host, std::string_view line) {
        typed_.clear();
        const auto start = line.find_first_not_of(' ');
        const std::string typed{
            start == std::string_view::npos ? std::string_view{}
                                            : line.substr(start, line.find_last_not_of(' ') - start + 1)
        };
        if (stage_ == Stage::Tag) {
            if (typed.empty()) {
                Tool::finish(host);
            } else if (!core::model::isValidAttributeTag(typed)) {
                host.prompt("DEFATR Nazwa atrybutu nie może mieć spacji.");
                ask(host, Stage::Tag);
            } else {
                text_.content = typed;
                ask(host, Stage::Question);
            }
        } else if (stage_ == Stage::Question) {
            text_.attribute->prompt = typed;
            ask(host, Stage::Default);
        } else {
            text_.attribute->defaultValue = typed;
            stage_ = Stage::Position;
            askPosition(host);
        }
    }

    [[nodiscard]] const char* name() const noexcept {
        return text_.attribute ? "DEFATR" : multiline_ ? "WTEKST" : "TEKST";
    }

    void askPosition(ToolHost& host) {
        const char* side = text_.alignH == geo::TextAlignH::Left ? "lewo"
            : text_.alignH == geo::TextAlignH::Center            ? "środek"
                                                                 : "prawo";
        host.prompt(std::format(
            "{} (wyrównanie: {}{}) Określ punkt wstawienia lub [Lewo (L)/Środek (S)/Prawo (P){}]:", name(), side,
            text_.attribute && text_.attribute->hidden ? ", ukryty" : "", text_.attribute ? "/Ukryty (U)" : ""
        ));
    }

    bool setHeight(ToolHost& host, double height) {
        if (height <= geo::kDefaultEps) {
            host.prompt(std::format("{} Wysokość musi być większa od zera:", name()));
            return false;
        }
        text_.height = height;
        host.settings().textHeight = height;
        afterHeight(host);
        return true;
    }

    void afterHeight(ToolHost& host) {
        if (multiline_) {
            startTyping(host);
        } else {
            stage_ = Stage::Rotation;
            host.prompt(std::format(
                "{} Określ kąt obrotu <{}>:", name(), core::model::formatDirection(host.document().units(), 0.0)
            ));
        }
    }

    void setRotation(ToolHost& host, geo::Angle rotation) {
        text_.rotation = rotation.normalizedTwoPi();
        if (text_.attribute) {
            add(host, text_);
            host.prompt(std::format("DEFATR Dodano atrybut {}. Utwórz z niego blok poleceniem BLOK.", text_.content));
            markFinished();
            return;
        }
        startTyping(host);
    }

    void startTyping(ToolHost& host) {
        stage_ = Stage::Typing;
        host.prompt(std::format("{} Wpisz tekst (Enter: nowy wiersz, pusty wiersz kończy):", name()));
    }

    void add(ToolHost& host, const geo::Text& text) {
        host.execute(std::make_unique<core::commands::AddEntityCommand>(text, name()));
    }

    void complete(ToolHost& host) {
        if (multiline_ && !text_.content.empty()) {
            add(host, text_);
        }
        host.prompt("Polecenie:");
        markFinished();
    }

    ToolKind kind_;
    bool multiline_;
    Stage stage_{Stage::Position};
    geo::Text text_{};
    std::string typed_;
};

} // namespace

std::unique_ptr<Tool> makeTextTool(ToolKind kind) {
    return std::make_unique<TextTool>(kind);
}

} // namespace microcad::tools::detail
