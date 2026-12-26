// TEXT (each line its own object), MTEXT (one object, typed in a frame on the
// drawing) and ATTDEF (the place of a block attribute).

#include "BuiltinTools.hpp"

#include <microcad/core/commands/Command.hpp>
#include <microcad/core/geometry/Text.hpp>
#include <microcad/core/geometry/Tolerance.hpp>
#include <microcad/core/model/Annotations.hpp>
#include <microcad/core/model/Block.hpp>

#include <algorithm>
#include <array>
#include <format>
#include <string>
#include <utility>

namespace microcad::tools::detail {

namespace {

namespace geo = core::geometry;

/// An annotative text is as high on paper as the answer says.
Message heightPrompt(ToolHost& host, std::string_view name, const geo::Text& text) {
    const auto offered = shownLength(host.document(), text.height / text.annotation.unitsPerMm());
    return text.annotation.isOn() ? msg("{} Specify the height on paper <{}>:", name, offered) : msg("{} Specify the height <{}>:", name, offered);
}

class TextTool final : public Tool {
public:
    explicit TextTool(ToolKind kind) : kind_{kind} {}

    [[nodiscard]] ToolKind kind() const noexcept override { return kind_; }
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ == Stage::Typing || asks(); }
    [[nodiscard]] bool acquiresPoints() const noexcept override { return !wantsText(); }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    void start(ToolHost& host) override {
        const auto& style = host.document().currentTextStyle();
        text_.style = style;
        text_.annotation = core::model::newAnnotation(host.document(), style.annotative);
        text_.rotation = host.document().ucs().angle;
        text_.height = (style.fixedHeight > 0.0 ? style.fixedHeight : host.settings().textHeight) * text_.annotation.unitsPerMm();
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
        if (keyword == "L") {
            text_.alignH = geo::TextAlignH::Left;
        } else if (keyword == "C") {
            text_.alignH = geo::TextAlignH::Center;
        } else if (keyword == "R") {
            text_.alignH = geo::TextAlignH::Right;
        } else if (text_.attribute && keyword == "I") {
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
                host.prompt(heightPrompt(host, name(), text_));
                break;
            case Stage::Height:
                setHeight(host, text_.position.distanceTo(point) / text_.annotation.unitsPerMm());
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
                setHeight(host, text_.height / text_.annotation.unitsPerMm());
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
            shown.content = typed_ + "|";
            out.shapes.push_back(PreviewShape{std::move(shown), PreviewStyle::Rubber});
        }
        return out;
    }

private:
    enum class Stage { Tag, Question, Default, Position, Height, Rotation, Typing };

    /// One of the questions ATTDEF begins with.
    [[nodiscard]] bool asks() const noexcept {
        return stage_ == Stage::Tag || stage_ == Stage::Question || stage_ == Stage::Default;
    }

    void ask(ToolHost& host, Stage stage) {
        stage_ = stage;
        if (stage == Stage::Tag) {
            host.prompt("ATTDEF Enter the attribute tag (no spaces, e.g. NUMBER):");
        } else if (stage == Stage::Question) {
            host.prompt(msg("ATTDEF Enter the prompt shown when inserting <{}>:", text_.content));
        } else {
            host.prompt("ATTDEF Enter the default value <none>:");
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
                host.prompt("ATTDEF The attribute tag cannot contain spaces.");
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
        return text_.attribute ? "ATTDEF" : "TEXT";
    }

    void askPosition(ToolHost& host) {
        const char* side = text_.alignH == geo::TextAlignH::Left ? "left"
            : text_.alignH == geo::TextAlignH::Center            ? "center"
                                                                 : "right";
        host.prompt(msg(
            "{} (alignment: {}{}) Specify the insertion point or [Left (L)/Center (C)/Right (R){}]:", name(), side,
            text_.attribute && text_.attribute->hidden ? ", invisible" : "", text_.attribute ? "/Invisible (I)" : ""
        ));
    }

    /// `height`: on paper for an annotative text.
    bool setHeight(ToolHost& host, double height) {
        if (height <= geo::kDefaultEps) {
            host.prompt(msg("{} The height must be above zero:", name()));
            return false;
        }
        text_.height = height * text_.annotation.unitsPerMm();
        host.settings().textHeight = height;
        afterHeight(host);
        return true;
    }

    void afterHeight(ToolHost& host) {
        stage_ = Stage::Rotation;
        host.prompt(msg(
            "{} Specify the rotation angle <{}>:", name(), core::model::formatDirection(host.document(), text_.rotation.radians())
        ));
    }

    void setRotation(ToolHost& host, geo::Angle rotation) {
        text_.rotation = rotation.normalizedTwoPi();
        if (text_.attribute) {
            add(host, text_);
            host.prompt(msg("ATTDEF Attribute {} added. Make a block of it with BLOCK.", text_.content));
            markFinished();
            return;
        }
        startTyping(host);
    }

    void startTyping(ToolHost& host) {
        stage_ = Stage::Typing;
        host.prompt(msg("{} Type the text (Enter: new line, an empty line finishes):", name()));
    }

    void add(ToolHost& host, const geo::Text& text) {
        host.execute(std::make_unique<core::commands::AddEntityCommand>(text, name()));
    }

    void complete(ToolHost& host) {
        host.prompt("Command:");
        markFinished();
    }

    ToolKind kind_;
    Stage stage_{Stage::Position};
    geo::Text text_{};
    std::string typed_;
};

/// MTEXT: two corners of the frame, then the text is typed on the drawing.
class MultilineTextTool final : public Tool {
public:
    MultilineTextTool() { text_.alignV = geo::TextAlignV::Top; }

    [[nodiscard]] ToolKind kind() const noexcept override { return ToolKind::TextMultiline; }
    [[nodiscard]] bool wantsText() const noexcept override { return stage_ == Stage::Style; }
    [[nodiscard]] bool showsTypedText() const noexcept override { return false; }
    void onTextChanged(std::string_view typed) override { typed_ = typed; }

    /// The name of a style.
    void onText(ToolHost& host, std::string_view line) override {
        const std::string name{line.empty() ? std::string_view{text_.style.name} : line};
        typed_.clear();
        const auto* style = host.document().findTextStyle(name);
        if (style == nullptr) {
            host.prompt(msg("MTEXT There is no text style \"{}\". Type the name of a style:", name));
            return;
        }
        text_.style = *style;
        text_.annotation = core::model::newAnnotation(host.document(), style->annotative);
        if (style->fixedHeight > 0.0) {
            text_.height = style->fixedHeight * text_.annotation.unitsPerMm();
        }
        askCorner(host);
    }
    [[nodiscard]] std::optional<geo::Vec2> trackingBase() const noexcept override { return lastPoint(); }

    void start(ToolHost& host) override {
        const auto& style = host.document().currentTextStyle();
        text_.style = style;
        text_.annotation = core::model::newAnnotation(host.document(), style.annotative);
        text_.rotation = host.document().ucs().angle;
        text_.height = (style.fixedHeight > 0.0 ? style.fixedHeight : host.settings().textHeight) * text_.annotation.unitsPerMm();
        host.prompt("MTEXT Specify the first corner of the text frame:");
    }

    void onPoint(ToolHost& host, const geo::Vec2& point) override {
        switch (stage_) {
            case Stage::First:
                first_ = point;
                points_.push_back(point);
                askCorner(host);
                break;
            case Stage::Corner:
                open(host, point);
                break;
            case Stage::Height:
                onNumber(host, first_.distanceTo(point) / text_.annotation.unitsPerMm(), point);
                break;
            case Stage::Rotation:
                text_.rotation = (point - first_).angle().normalizedTwoPi();
                askCorner(host);
                break;
            case Stage::Width:
                onNumber(host, first_.distanceTo(point), point);
                break;
            case Stage::Justify:
            case Stage::Spacing:
            case Stage::Style:
                break;
        }
    }

    bool onKeyword(ToolHost& host, std::string_view keyword) override {
        if (stage_ == Stage::Justify) {
            for (std::size_t i = 0; i < kPlaces.size(); ++i) {
                if (keyword == kPlaces[i]) {
                    text_.alignV = i < 3 ? geo::TextAlignV::Top : i < 6 ? geo::TextAlignV::Middle : geo::TextAlignV::Bottom;
                    text_.alignH = static_cast<geo::TextAlignH>(i % 3);
                    askCorner(host);
                    return true;
                }
            }
            return false;
        }
        if (stage_ != Stage::Corner) {
            return false;
        }
        if (keyword == "H") {
            stage_ = Stage::Height;
            host.prompt(heightPrompt(host, "MTEXT", text_));
        } else if (keyword == "J") {
            stage_ = Stage::Justify;
            host.prompt("MTEXT Alignment [TL/TC/TR/ML/MC/MR/BL/BC/BR] (top, middle, bottom; left, center, right):");
        } else if (keyword == "R") {
            stage_ = Stage::Rotation;
            host.prompt(msg(
                "MTEXT Specify the rotation angle <{}>:",
                core::model::formatDirection(host.document(), text_.rotation.radians())
            ));
        } else if (keyword == "W") {
            stage_ = Stage::Width;
            host.prompt("MTEXT Specify the frame width (0: no word wrap):");
        } else if (keyword == "L") {
            stage_ = Stage::Spacing;
            host.prompt(msg("MTEXT Type how many times the usual line spacing, from 0.25 to 4 <{}>:", fixed(text_.spacingFactor, 2)));
        } else if (keyword == "S") {
            stage_ = Stage::Style;
            host.prompt(msg("MTEXT Type the name of a text style <{}>:", Message::verbatim(text_.style.name)));
        } else {
            return false;
        }
        return true;
    }

    [[nodiscard]] NumberKind numberKind() const noexcept override {
        return stage_ == Stage::Rotation ? NumberKind::Direction : NumberKind::Length;
    }

    bool onNumber(ToolHost& host, double value, const geo::Vec2& /*cursor*/) override {
        switch (stage_) {
            case Stage::Height:
                if (value <= geo::kDefaultEps) {
                    host.prompt("MTEXT The height must be above zero:");
                    return false;
                }
                text_.height = value * text_.annotation.unitsPerMm();
                host.settings().textHeight = value;
                askCorner(host);
                return true;
            case Stage::Rotation:
                text_.rotation = geo::Angle::fromDegrees(value).normalizedTwoPi();
                askCorner(host);
                return true;
            case Stage::Width:
                if (value < 0.0) {
                    return false;
                }
                text_.position = first_;
                text_.columnWidth = value;
                edit(host);
                return true;
            case Stage::Spacing:
                if (value < 0.25 || value > 4.0) {
                    return false;
                }
                text_.spacingFactor = value;
                askCorner(host);
                return true;
            case Stage::First:
            case Stage::Corner:
            case Stage::Justify:
            case Stage::Style:
                return false;
        }
        return false;
    }

    /// Enter keeps the offered value.
    void finish(ToolHost& host) override {
        if (stage_ == Stage::First || stage_ == Stage::Corner) {
            Tool::finish(host);
        } else if (stage_ == Stage::Style) {
            onText(host, std::string{typed_});
        } else {
            askCorner(host);
        }
    }

    [[nodiscard]] ToolPreview preview(
        const core::model::Document& /*document*/, std::span<const core::model::EntityId> /*selection*/,
        const geo::Vec2& target
    ) const override {
        ToolPreview out;
        if (stage_ == Stage::Corner) {
            const auto [left, right, bottom, top] = frameTo(target);
            geo::Polyline frame;
            for (const auto& p : {geo::Vec2{left, bottom}, {right, bottom}, {right, top}, {left, top}}) {
                frame.vertices.emplace_back(first_ + p.rotated(text_.rotation));
            }
            frame.closed = true;
            out.shapes.push_back(PreviewShape{std::move(frame), PreviewStyle::Rubber});
            auto sample = text_; // the size of the letters, as in AutoCAD
            sample.content = "abc";
            sample.alignH = geo::TextAlignH::Left;
            sample.position = first_ + geo::Vec2{left, top}.rotated(text_.rotation);
            out.shapes.push_back(PreviewShape{std::move(sample), PreviewStyle::Rubber});
        } else if (stage_ != Stage::First) {
            addGuide(out, first_, target);
        }
        return out;
    }

private:
    enum class Stage { First, Corner, Height, Justify, Rotation, Width, Spacing, Style };

    std::string typed_;

    static constexpr std::array<std::string_view, 9> kPlaces{"TL", "TC", "TR", "ML", "MC", "MR", "BL", "BC", "BR"};

    struct Frame {
        double left;
        double right;
        double bottom;
        double top;
    };

    /// The frame along the text, from its first corner.
    [[nodiscard]] Frame frameTo(const geo::Vec2& corner) const {
        const auto across = (corner - first_).rotated(geo::Angle::fromRadians(-text_.rotation.radians()));
        return {std::min(across.x, 0.0), std::max(across.x, 0.0), std::min(across.y, 0.0), std::max(across.y, 0.0)};
    }

    void askCorner(ToolHost& host) {
        stage_ = Stage::Corner;
        host.prompt("MTEXT Specify the opposite corner or [Height (H)/Justify (J)/Line spacing (L)/Rotation (R)/Style (S)/Width (W)]:");
    }

    void open(ToolHost& host, const geo::Vec2& corner) {
        const auto [left, right, bottom, top] = frameTo(corner);
        text_.columnWidth = right - left <= geo::kDefaultEps ? 0.0 : right - left;
        const double x = text_.alignH == geo::TextAlignH::Left ? left
            : text_.alignH == geo::TextAlignH::Center          ? 0.5 * (left + right)
                                                               : right;
        const double y = text_.alignV == geo::TextAlignV::Top ? top
            : text_.alignV == geo::TextAlignV::Middle         ? 0.5 * (bottom + top)
                                                              : bottom;
        text_.position = first_ + geo::Vec2{x, y}.rotated(text_.rotation);
        edit(host);
    }

    void edit(ToolHost& host) {
        host.prompt("MTEXT Type the text. OK or a click outside finishes, Esc discards it.");
        host.editText(text_);
        markFinished();
    }

    Stage stage_{Stage::First};
    geo::Vec2 first_{};
    geo::Text text_{};
};

} // namespace

std::unique_ptr<Tool> makeTextTool(ToolKind kind) {
    if (kind == ToolKind::TextMultiline) {
        return std::make_unique<MultilineTextTool>();
    }
    return std::make_unique<TextTool>(kind);
}

} // namespace microcad::tools::detail
