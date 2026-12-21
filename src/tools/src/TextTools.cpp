// TEKST (each line its own object) and WTEKST (one object, many lines).

#include "BuiltinTools.hpp"

#include <opencad2d/core/commands/Command.hpp>
#include <opencad2d/core/geometry/Text.hpp>
#include <opencad2d/core/geometry/Tolerance.hpp>

#include <string>
#include <utility>

namespace opencad2d::tools::detail {

namespace {

namespace geo = core::geometry;

class TextTool final : public Tool {
public:
    explicit TextTool(bool multiline) : multiline_{multiline} {
        text_.alignV = multiline ? geo::TextAlignV::Top : geo::TextAlignV::Baseline;
    }

    [[nodiscard]] ToolKind kind() const noexcept override {
        return multiline_ ? ToolKind::TextMultiline : ToolKind::TextSingle;
    }
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ == Stage::Typing; }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return stage_ != Stage::Typing; }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    void start(ToolHost& host) override {
        const auto& style = host.document().currentTextStyle();
        text_.style = style;
        text_.height = style.fixedHeight > 0.0 ? style.fixedHeight : host.settings().textHeight;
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
                host.prompt(std::format("{} Określ wysokość <{}>:", name(), fixed(text_.height, 2)));
                break;
            case Stage::Height:
                setHeight(host, text_.position.distanceTo(point));
                break;
            case Stage::Rotation:
                setRotation(host, (point - text_.position).angle());
                break;
            case Stage::Typing:
                break;
        }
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
        const core::model::Document& /*document*/,
        std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (stage_ == Stage::Height || stage_ == Stage::Rotation) {
            addGuide(out, text_.position, target);
            if (stage_ == Stage::Height) {
                out.labels.push_back(PreviewLabel{
                    target, 18.0, -24.0, fixed(text_.position.distanceTo(target), 2), true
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
    enum class Stage { Position, Height, Rotation, Typing };

    [[nodiscard]] const char* name() const noexcept { return multiline_ ? "WTEKST" : "TEKST"; }

    void askPosition(ToolHost& host) {
        const char* side = text_.alignH == geo::TextAlignH::Left ? "lewo"
            : text_.alignH == geo::TextAlignH::Center            ? "środek"
                                                                 : "prawo";
        host.prompt(std::format(
            "{} (wyrównanie: {}) Określ punkt wstawienia lub [Lewo (L)/Środek (S)/Prawo (P)]:", name(), side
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
            host.prompt("TEKST Określ kąt obrotu <0>:");
        }
    }

    void setRotation(ToolHost& host, geo::Angle rotation) {
        text_.rotation = rotation.normalizedTwoPi();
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

    bool multiline_;
    Stage stage_{Stage::Position};
    geo::Text text_{};
    std::string typed_;
};

} // namespace

std::unique_ptr<Tool> makeTextTool(ToolKind kind) {
    return std::make_unique<TextTool>(kind == ToolKind::TextMultiline);
}

} // namespace opencad2d::tools::detail
