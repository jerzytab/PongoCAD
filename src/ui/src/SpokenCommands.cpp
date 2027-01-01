#include "SpokenCommands.hpp"

#include "LispRecords.hpp"

#include "LispVariables.hpp"
#include "Translated.hpp"

#include <pongocad/core/commands/BlockCommands.hpp>
#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/commands/Purge.hpp>
#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/core/geometry/Text.hpp>
#include <pongocad/core/model/Annotations.hpp>
#include <pongocad/core/model/Block.hpp>
#include <pongocad/core/model/Document.hpp>
#include <pongocad/core/model/Names.hpp>
#include <pongocad/io/dxf/AciColors.hpp>
#include <pongocad/lisp/Patterns.hpp>
#include <pongocad/tools/ArrayForm.hpp>
#include <pongocad/tools/ToolInput.hpp>
#include <pongocad/ui/CanvasWidget.hpp>

#include <QString>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <iterator>
#include <pongocad/core/model/Measure.hpp>

#include <memory>
#include <span>
#include <utility>

namespace pongocad::ui {

namespace geo = core::geometry;
namespace model = core::model;
namespace commands = core::commands;
using lisp::CommandInput;

namespace {

struct NotYet {};
struct AskUser {
    lisp::Question::Kind kind;
};

[[noreturn]] void refuse(const QString& why) { throw lisp::Refused{why.toStdString()}; }
QString shown(const std::string& text) { return QString::fromStdString(text); }

/// The inputs one after another; NotYet when there are no more.
class Given {
public:
    Given(const std::vector<CommandInput>& all, const model::Document& document) : all_{all}, document_{document} {}

    [[nodiscard]] bool isAtEnd() const noexcept { return at_ >= all_.size(); }
    [[nodiscard]] const CommandInput& peek() const {
        if (isAtEnd()) {
            throw NotYet{};
        }
        return all_[at_];
    }
    [[nodiscard]] const CommandInput& next(lisp::Question::Kind kind) {
        const auto& out = peek();
        if (std::holds_alternative<lisp::Pause>(out)) {
            throw AskUser{kind};
        }
        ++at_;
        return out;
    }

    [[nodiscard]] std::string text() {
        const auto& given = next(lisp::Question::Kind::Text);
        if (const auto* text = std::get_if<std::string>(&given)) {
            return *text;
        }
        if (const auto* number = std::get_if<double>(&given)) {
            return QString::number(*number, 'g', 15).toStdString();
        }
        refuse(tl("A text was expected."));
    }
    [[nodiscard]] std::string word() { return plainWord(text()); }

    /// Enter gives `otherwise`.
    [[nodiscard]] double number(double otherwise) {
        const auto& given = next(lisp::Question::Kind::Real);
        if (const auto* number = std::get_if<double>(&given)) {
            return *number;
        }
        const auto* text = std::get_if<std::string>(&given);
        if (text != nullptr && text->empty()) {
            return otherwise;
        }
        const auto parsed = text != nullptr ? tools::parseToolInput(*text, document_.units()) : tools::ParsedInput{};
        if (const auto* number = std::get_if<tools::NumberInput>(&parsed)) {
            return number->value;
        }
        refuse(tl("A number was expected, not “%1”.").arg(text != nullptr ? shown(*text) : QString{}));
    }

    [[nodiscard]] bool isPoint() const {
        const auto& given = peek();
        if (std::holds_alternative<lisp::Pause>(given)) {
            return true;
        }
        const auto* text = std::get_if<std::string>(&given);
        return std::holds_alternative<lisp::Point>(given) || (text != nullptr && pointIn(*text));
    }
    /// In the drawing, not in the system of the user.
    [[nodiscard]] geo::Vec2 point() {
        const auto& given = next(lisp::Question::Kind::Point);
        if (const auto* point = std::get_if<lisp::Point>(&given)) {
            return document_.ucs().toWorld({(*point)[0], (*point)[1]});
        }
        if (const auto* text = std::get_if<std::string>(&given)) {
            if (const auto point = pointIn(*text)) {
                return *point;
            }
        }
        refuse(tl("A point was expected."));
    }

private:
    [[nodiscard]] std::optional<geo::Vec2> pointIn(const std::string& text) const {
        const auto parsed = tools::parseToolInput(text, document_.units());
        const auto* point = std::get_if<tools::AbsolutePointInput>(&parsed);
        return point != nullptr ? std::optional{point->world ? point->point : document_.ucs().toWorld(point->point)} : std::nullopt;
    }

    const std::vector<CommandInput>& all_;
    const model::Document& document_;
    std::size_t at_{0};
};

using Desk = SpokenCommands::Desk;

void execute(Desk& desk, std::unique_ptr<commands::Command> command) { desk.undo.executeAndPush(std::move(command), desk.document); }

/// Words between commas, with * and ? as in AutoCAD.
bool isAmong(const std::string& name, const std::string& pattern) { return lisp::matchesPattern(name, pattern); }

struct Justify {
    std::string_view key;
    geo::TextAlignH across;
    geo::TextAlignV along;
};
constexpr std::array kJustify{
    Justify{"L", geo::TextAlignH::Left, geo::TextAlignV::Baseline},   Justify{"C", geo::TextAlignH::Center, geo::TextAlignV::Baseline},
    Justify{"R", geo::TextAlignH::Right, geo::TextAlignV::Baseline},  Justify{"M", geo::TextAlignH::Center, geo::TextAlignV::Middle},
    Justify{"TL", geo::TextAlignH::Left, geo::TextAlignV::Top},       Justify{"TC", geo::TextAlignH::Center, geo::TextAlignV::Top},
    Justify{"TR", geo::TextAlignH::Right, geo::TextAlignV::Top},      Justify{"ML", geo::TextAlignH::Left, geo::TextAlignV::Middle},
    Justify{"MC", geo::TextAlignH::Center, geo::TextAlignV::Middle},  Justify{"MR", geo::TextAlignH::Right, geo::TextAlignV::Middle},
    Justify{"BL", geo::TextAlignH::Left, geo::TextAlignV::Bottom},    Justify{"BC", geo::TextAlignH::Center, geo::TextAlignV::Bottom},
    Justify{"BR", geo::TextAlignH::Right, geo::TextAlignV::Bottom},
};

const Justify* justifyOf(std::string_view word) {
    const auto at = std::ranges::find_if(kJustify, [&](const auto& one) {
        return word == one.key || (word == "LEFT" && one.key == "L") || (word == "CENTER" && one.key == "C") || (word == "RIGHT" && one.key == "R")
            || (word == "MIDDLE" && one.key == "M");
    });
    return at != kJustify.end() ? &*at : nullptr;
}

void useStyle(geo::Text& text, const model::Document& document, const std::string& name) {
    const auto* style = document.findTextStyle(name);
    if (style == nullptr) {
        refuse(tl("There is no text style “%1”.").arg(shown(name)));
    }
    text.style = *style;
}

/// A new text of the current style, and how many units a millimetre on paper is.
geo::Text newText(const model::Document& document) {
    geo::Text out;
    out.style = document.currentTextStyle();
    out.annotation = model::newAnnotation(document, out.style.annotative);
    return out;
}

double heightOf(const geo::Text& text, double typed) { return typed * text.annotation.unitsPerMm(); }

void takeHeight(Desk& desk, Given& given, geo::Text& text) {
    if (text.style.fixedHeight > 0.0) {
        text.height = heightOf(text, text.style.fixedHeight);
        return;
    }
    const double height = given.number(desk.canvas.toolSettings().textHeight);
    if (!(height > 0.0) || !std::isfinite(height)) {
        refuse(tl("The height has to be greater than 0."));
    }
    text.height = heightOf(text, height);
}

void rememberHeight(Desk& desk, const geo::Text& text) {
    if (text.style.fixedHeight <= 0.0) {
        desk.canvas.toolSettings().textHeight = text.height / text.annotation.unitsPerMm();
    }
}

/// TEXT [style or justification] point height rotation text
void text(Desk& desk, Given& given) {
    auto out = newText(desk.document);
    while (!given.isPoint()) {
        auto option = given.word();
        if (option == "S" || option == "STYLE") {
            useStyle(out, desk.document, given.text());
            continue;
        }
        if (option == "J" || option == "JUSTIFY") {
            option = given.word();
        }
        const auto* justify = justifyOf(option);
        if (justify == nullptr) {
            refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("TEXT"), shown(option)));
        }
        out.alignH = justify->across;
        out.alignV = justify->along;
    }
    out.position = given.point();
    takeHeight(desk, given, out);
    out.rotation = geo::Angle::fromDegrees(given.number(0.0) + desk.document.ucs().angle.degrees());
    out.setContent(given.text());
    rememberHeight(desk, out);
    if (!out.content.empty()) {
        execute(desk, std::make_unique<commands::AddEntityCommand>(std::move(out), "TEXT"));
    }
}

/// MTEXT corner [choices] opposite corner, lines, Enter
void paragraph(Desk& desk, Given& given) {
    auto out = newText(desk.document);
    out.height = heightOf(out, out.style.fixedHeight > 0.0 ? out.style.fixedHeight : desk.canvas.toolSettings().textHeight);
    out.alignV = geo::TextAlignV::Top;
    const auto corner = given.point();
    double turn = 0.0;
    std::optional<double> width;
    while (!width && !given.isPoint()) {
        const auto option = given.word();
        if (option == "H" || option == "HEIGHT") {
            out.style.fixedHeight = 0.0;
            takeHeight(desk, given, out);
        } else if (option == "S" || option == "STYLE") {
            useStyle(out, desk.document, given.text());
        } else if (option == "R" || option == "ROTATION") {
            turn = given.number(0.0);
        } else if (option == "W" || option == "WIDTH") {
            width = std::max(given.number(0.0), 0.0);
        } else if (option == "J" || option == "JUSTIFY") {
            const auto* justify = justifyOf(given.word());
            if (justify == nullptr) {
                refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("MTEXT"), shown(option)));
            }
            out.alignH = justify->across;
            out.alignV = justify->along;
        } else {
            refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("MTEXT"), shown(option)));
        }
    }
    out.position = corner;
    if (!width) {
        const auto ucs = desk.document.ucs();
        width = std::abs(ucs.fromWorld(given.point()).x - ucs.fromWorld(corner).x);
    }
    out.columnWidth = *width;
    out.rotation = geo::Angle::fromDegrees(turn + desk.document.ucs().angle.degrees());
    std::string content;
    for (auto line = given.text(); !line.empty(); line = given.text()) {
        content += (content.empty() ? "" : "\n") + line;
    }
    for (auto at = content.find("\\P"); at != std::string::npos; at = content.find("\\P", at + 1)) {
        content.replace(at, 2, "\n");
    }
    out.setContent(content);
    rememberHeight(desk, out);
    if (!out.content.empty()) {
        execute(desk, std::make_unique<commands::AddEntityCommand>(std::move(out), "MTEXT"));
    }
}

int lineweightOf(const std::string& word, const model::Document&) {
    if (word == "BYLAYER") {
        return model::Lineweight::kByLayer;
    }
    if (word == "DEFAULT" || word.empty()) {
        return model::Lineweight::kDefault;
    }
    bool good = false;
    const double millimetres = shown(word).toDouble(&good);
    if (!good) {
        refuse(tl("“%1” is not a lineweight.").arg(shown(word)));
    }
    return *std::ranges::min_element(model::kLineweights, {}, [&](int weight) { return std::abs(weight - millimetres * 100.0); });
}

/// LAYER: any number of changes, then Enter
class LayerTable {
public:
    explicit LayerTable(const model::Document& document) : document_{document}, layers_{document.layers()}, active_{document.activeLayerId()} {}

    [[nodiscard]] bool run(Given& given);
    [[nodiscard]] std::unique_ptr<commands::Command> change() {
        return std::make_unique<commands::SetLayersCommand>(document_.layers(), document_.activeLayerId(), std::move(layers_), active_, "Layers");
    }

private:
    model::Layer& make(const std::string& name) {
        const auto found = std::ranges::find_if(layers_, [&](const auto& layer) { return model::sameName(layer.name, name); });
        if (found != layers_.end()) {
            return *found;
        }
        constexpr std::string_view kNotInNames = "<>/\\\":;?*|=`,";
        if (name.empty() || name.find_first_of(kNotInNames) != std::string::npos) {
            refuse(tl("“%1” cannot be the name of a layer.").arg(shown(name)));
        }
        model::LayerId next{1};
        for (const auto& layer : layers_) {
            next.value = std::max(next.value, layer.id.value + 1);
        }
        layers_.push_back(model::Layer{next, name, io::dxf::aciToRgb(7)});
        return layers_.back();
    }
    /// Enter: the current one.
    template <typename Change>
    void each(const std::string& names, Change change) {
        for (auto& layer : layers_) {
            if (names.empty() ? layer.id == active_ : isAmong(layer.name, names)) {
                change(layer);
            }
        }
    }

    const model::Document& document_;
    std::vector<model::Layer> layers_;
    model::LayerId active_;
};

bool LayerTable::run(Given& given) {
    const auto option = given.word();
    const auto is = [&](std::string_view key, std::string_view whole) { return option == key || option == whole; };
    if (option.empty()) {
        return false;
    }
    if (is("M", "MAKE") || is("S", "SET")) {
        const auto name = given.text();
        const auto exists = std::ranges::any_of(layers_, [&](const auto& layer) { return model::sameName(layer.name, name); });
        if (!exists && is("S", "SET")) {
            refuse(tl("There is no layer “%1”.").arg(shown(name)));
        }
        auto& layer = make(name);
        layer.frozen = false;
        layer.visible = layer.visible || is("M", "MAKE");
        active_ = layer.id;
    } else if (is("N", "NEW")) {
        const auto names = given.text();
        for (std::size_t at = 0; at <= names.size();) {
            const auto end = std::min(names.find(',', at), names.size());
            (void)make(names.substr(at, end - at));
            at = end + 1;
        }
    } else if (is("C", "COLOR") || is("COLOUR", "COLOR")) {
        auto name = given.word();
        if (name == "T" || name == "TRUECOLOR") {
            name = given.text();
        }
        const auto color = colorNamed(name);
        if (!color || color->byLayer) {
            refuse(tl("“%1” is not a color.").arg(shown(name)));
        }
        each(given.text(), [&](auto& layer) { layer.color = *color; });
    } else if (is("L", "LTYPE")) {
        const auto name = given.text();
        const auto linetype = name.empty() ? std::optional{model::LinetypeId::continuous()} : linetypeNamed(document_, name);
        if (!linetype || linetype->isByLayer()) {
            refuse(tl("There is no linetype “%1” in the drawing.").arg(shown(name)));
        }
        each(given.text(), [&](auto& layer) { layer.linetype = *linetype; });
    } else if (is("LW", "LWEIGHT")) {
        const auto weight = lineweightOf(given.word(), document_);
        each(given.text(), [&](auto& layer) { layer.lineweight = model::Lineweight{weight}; });
    } else if (is("P", "PLOT")) {
        const bool printed = !given.word().starts_with('N');
        each(given.text(), [&](auto& layer) { layer.printed = printed; });
    } else if (is("ON", "ON") || is("OFF", "OF")) {
        each(given.text(), [&](auto& layer) { layer.visible = option == "ON"; });
    } else if (is("F", "FREEZE") || is("T", "THAW")) {
        each(given.text(), [&](auto& layer) { layer.frozen = option.starts_with('F') && layer.id != active_; });
    } else if (is("LO", "LOCK") || is("U", "UNLOCK")) {
        each(given.text(), [&](auto& layer) { layer.locked = option.starts_with('L'); });
    } else if (!is("?", "?")) {
        refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("LAYER"), shown(option)));
    }
    return true;
}

void layers(Desk& desk, Given& given) {
    LayerTable table{desk.document};
    while (table.run(given)) {
    }
    execute(desk, table.change());
}

/// INSERT name [scale or rotation first] point, scale across, scale up, rotation, values of attributes
void insert(Desk& desk, Given& given) {
    const auto name = given.text();
    model::Insert out;
    out.block = desk.document.findBlock(name);
    if (out.block == nullptr) {
        refuse(tl("There is no block “%1” in the drawing.").arg(shown(name)));
    }
    std::optional<double> scale;
    std::optional<double> turn;
    while (!given.isPoint()) {
        const auto option = given.word();
        if (option == "S" || option == "SCALE") {
            scale = given.number(1.0);
        } else if (option == "R" || option == "ROTATE") {
            turn = given.number(0.0);
        } else {
            refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("INSERT"), shown(option)));
        }
    }
    out.position = given.point();
    out.scaleX = scale ? *scale : given.number(1.0);
    out.scaleY = scale ? *scale : given.number(out.scaleX);
    if (out.scaleX == 0.0 || out.scaleY == 0.0) {
        refuse(tl("The scale cannot be 0."));
    }
    out.rotation = geo::Angle::fromDegrees((turn ? *turn : given.number(0.0)) + desk.document.ucs().angle.degrees());
    const auto asks = desk.variables.get("ATTREQ");
    if (asks != lisp::Variable{std::int32_t{0}}) {
        for (const auto* attribute : model::attributesOf(*out.block)) {
            const auto value = given.text();
            model::setAttributeValue(out, attribute->content, value.empty() ? attribute->attribute->defaultValue : value);
        }
    }
    execute(desk, std::make_unique<commands::AddEntityCommand>(std::move(out), "INSERT"));
}

/// STYLE name font height width slant backwards upside-down
void textStyle(Desk& desk, Given& given) {
    const auto name = given.text();
    auto styles = desk.document.textStyles();
    if (name.empty()) {
        refuse(tl("The style needs a name."));
    }
    auto at = std::ranges::find_if(styles.styles, [&](const auto& style) { return model::sameName(style.name, name); });
    if (at == styles.styles.end()) {
        auto made = desk.document.currentTextStyle();
        made.name = name;
        at = styles.styles.insert(styles.styles.end(), made);
    }
    auto font = shown(given.text()).section(QLatin1Char{','}, 0, 0);
    if (font.endsWith(QStringLiteral(".ttf"), Qt::CaseInsensitive)) {
        font.chop(4);
    }
    if (!font.isEmpty()) {
        at->font = font.toStdString();
    }
    at->fixedHeight = std::max(given.number(at->fixedHeight), 0.0);
    if (const double width = given.number(at->widthFactor); width > 0.0) {
        at->widthFactor = width;
    }
    at->oblique = geo::Angle::fromDegrees(std::clamp(given.number(at->oblique.degrees()), -geo::kMaxObliqueDegrees, geo::kMaxObliqueDegrees));
    (void)given.text(); // backwards, and upside down: there is no such style here
    (void)given.text();
    styles.current = static_cast<std::size_t>(at - styles.styles.begin());
    execute(desk, std::make_unique<commands::SetTextStylesCommand>(std::move(styles)));
}

void zoom(Desk& desk, Given& given) {
    auto& canvas = desk.canvas;
    const auto toBox = [&](const geo::Vec2& a, const geo::Vec2& b) {
        canvas.rememberView();
        canvas.showBox(geo::BoundingBox::fromTwoPoints(a, b));
    };
    if (given.isPoint()) {
        const auto first = given.point();
        toBox(first, given.point());
        return;
    }
    const auto option = given.word();
    if (option == "W" || option == "WINDOW") {
        const auto first = given.point();
        toBox(first, given.point());
    } else if (option == "E" || option == "EXTENTS" || option == "A" || option == "ALL" || option.empty()) {
        canvas.rememberView();
        canvas.zoomExtents();
    } else if (option == "P" || option == "PREVIOUS") {
        (void)canvas.zoomPrevious();
    } else if (option == "C" || option == "CENTER") {
        auto area = canvas.shownArea();
        area.center = given.point();
        const double height = given.number(area.height);
        if (height > 0.0) {
            area.width *= height / area.height;
            area.height = height;
        }
        canvas.rememberView();
        canvas.showArea(area);
    } else {
        // 2X and .5XP: so many times larger than now.
        bool good = false;
        const double times = shown(option.substr(0, option.find('X'))).toDouble(&good);
        if (!good || !(times > 0.0)) {
            refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("ZOOM"), shown(option)));
        }
        auto area = canvas.shownArea();
        area.width /= times;
        area.height /= times;
        canvas.rememberView();
        canvas.showArea(area);
    }
}

/// All that a program does is one step already, so the marks of it need nothing.
void undo(Desk& desk, Given& given) {
    const auto option = given.word();
    if (option == "BE" || option == "BEGIN" || option == "G" || option == "GROUP" || option == "E" || option == "END" || option == "M" || option == "MARK") {
        return;
    }
    if (option == "C" || option == "CONTROL") {
        (void)given.text();
        return;
    }
    bool good = false;
    const int steps = option.empty() ? 1 : shown(option).toInt(&good);
    if (!good && !option.empty()) {
        refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("UNDO"), shown(option)));
    }
    for (int i = 0; i < steps && desk.undo.canUndo(); ++i) {
        desk.undo.undo(desk.document);
    }
}

/// LINETYPE Set or Load, names, Enter
void linetype(Desk& desk, Given& given) {
    for (auto option = given.word(); !option.empty(); option = given.word()) {
        const auto name = given.text();
        const auto found = linetypeNamed(desk.document, name);
        if (!found) {
            refuse(tl("There is no linetype “%1” in the drawing.").arg(shown(name)));
        }
        if (option == "L" || option == "LOAD") {
            (void)given.text(); // the file: the drawing has it already
            if (!given.isAtEnd()) { // "Yes": to load it again
                const auto* answer = std::get_if<std::string>(&given.peek());
                if (answer != nullptr && plainWord(*answer).starts_with('Y')) {
                    (void)given.text();
                }
            }
        } else if (option == "S" || option == "SET") {
            auto settings = desk.document.lineSettings();
            settings.linetype = *found;
            execute(desk, std::make_unique<commands::SetLineSettingsCommand>(settings));
        } else {
            refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("LINETYPE"), shown(option)));
        }
    }
}

void color(Desk& desk, Given& given) {
    auto name = given.text();
    if (const auto word = plainWord(name); word == "T" || word == "TRUECOLOR") {
        name = given.text();
    }
    const auto color = colorNamed(name);
    if (!color) {
        refuse(tl("“%1” is not a color.").arg(shown(name)));
    }
    execute(desk, std::make_unique<commands::SetActiveColorCommand>(*color));
}

void setVariable(Desk& desk, Given& given, std::string name) {
    if (name.empty()) {
        name = plainWord(given.text());
    }
    const auto& value = given.next(lisp::Question::Kind::Text);
    const auto now = desk.variables.get(name);
    lisp::Variable next;
    if (const auto* number = std::get_if<double>(&value)) {
        next = *number;
    } else if (const auto* point = std::get_if<lisp::Point>(&value)) {
        next = *point;
    } else if (const auto* text = std::get_if<std::string>(&value)) {
        bool good = false;
        const auto word = plainWord(*text);
        const double number = word == "ON" ? 1.0 : word == "OFF" ? 0.0 : shown(*text).toDouble(&good);
        if (std::holds_alternative<std::string>(now)) {
            next = *text;
        } else if (good || word == "ON" || word == "OFF") {
            next = number;
        } else if (text->empty()) {
            return;
        }
    }
    if (std::holds_alternative<std::string>(now) && std::holds_alternative<double>(next)) {
        next = QString::number(std::get<double>(next), 'g', 15).toStdString();
    }
    if (!desk.variables.set(name, next)) {
        refuse(tl("The variable %1 cannot be set so.").arg(shown(name)));
    }
}

/// Objects as they are given to any command, up to Enter.
std::vector<model::EntityId> objects(Desk& desk, Given& given, const SpokenCommands& spoken) {
    std::vector<model::EntityId> ids;
    const auto add = [&](model::EntityId id) {
        const auto* entity = desk.document.findEntity(id);
        const auto* layer = entity != nullptr ? desk.document.findLayer(entity->layerId) : nullptr;
        if (entity != nullptr && (layer == nullptr || !layer->locked) && !std::ranges::contains(ids, id)) {
            ids.push_back(id);
        }
    };
    while (true) {
        const auto& input = given.next(lisp::Question::Kind::Point);
        if (const auto* object = std::get_if<lisp::Pointed>(&input)) {
            add(model::EntityId{object->object.id});
            continue;
        }
        if (const auto* set = std::get_if<std::vector<lisp::ObjectName>>(&input)) {
            std::ranges::for_each(*set, [&](const auto& one) { add(model::EntityId{one.id}); });
            continue;
        }
        if (const auto* point = std::get_if<lisp::Point>(&input)) {
            if (const auto found = desk.canvas.objectAt(desk.document.ucs().toWorld({(*point)[0], (*point)[1]}))) {
                add(*found);
            }
            continue;
        }
        const auto* word = std::get_if<std::string>(&input);
        const auto plain = word != nullptr ? plainWord(*word) : std::string{"?"};
        if (plain.empty()) {
            return ids;
        }
        if (plain == "W" || plain == "WINDOW" || plain == "C" || plain == "CROSSING") {
            const auto from = given.point();
            std::ranges::for_each(desk.canvas.objectsIn(geo::BoundingBox::fromTwoPoints(from, given.point()), plain.front() == 'C'), add);
        } else if (const auto found = spoken.selected(plain)) {
            std::ranges::for_each(*found, [&](auto id) { add(model::EntityId{id}); });
        } else {
            refuse(tl("Objects were expected."));
        }
    }
}

/// AREA Object object, or the corners and Enter. The result is for (getvar "AREA") and for the user.
void area(Desk& desk, Given& given) {
    std::optional<model::AreaMeasure> found;
    if (given.isPoint()) {
        geo::Polyline outline{.closed = true};
        while (given.isPoint()) {
            outline.vertices.emplace_back(given.point());
        }
        (void)given.text();
        found = model::measureArea(outline);
    } else {
        const auto option = given.word();
        if (option != "O" && option != "OBJECT") {
            refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("AREA"), shown(option)));
        }
        std::optional<model::EntityId> id;
        if (given.isPoint()) {
            id = desk.canvas.objectAt(given.point());
        } else {
            const auto& input = given.next(lisp::Question::Kind::Object);
            const auto* object = std::get_if<lisp::Pointed>(&input);
            const auto* text = std::get_if<std::string>(&input);
            id = object != nullptr ? std::optional{model::EntityId{object->object.id}} : std::nullopt;
            if (text != nullptr && (plainWord(*text) == "L" || plainWord(*text) == "LAST") && !desk.document.entities().empty()) {
                id = desk.document.entities().back().id;
            }
        }
        const auto* entity = id ? desk.document.findEntity(*id) : nullptr;
        found = entity != nullptr ? model::measureArea(entity->geometry) : std::nullopt;
    }
    if (!found) {
        refuse(tl("This has no area."));
    }
    desk.variables.setMeasured(found->area, found->length);
}

/// BLOCK name point objects, Enter. The objects go, as in AutoCAD.
void block(Desk& desk, Given& given, const SpokenCommands& spoken) {
    commands::BlockRequest request;
    request.name = given.text();
    if (!given.isPoint() && plainWord(given.text()).starts_with('N')) {
        return; // a block of that name is not to be replaced
    }
    request.base = given.point();
    request.objects = objects(desk, given, spoken);
    request.afterwards = commands::BlockRequest::Objects::Delete;
    auto change = commands::makeBlockCommand(desk.document, request);
    if (!change) {
        refuse(tl(change.error()));
    }
    execute(desk, std::move(*change));
}

/// Fills with the settings of the hatch: the outlines `ids`, or the areas around `points`.
void fill(Desk& desk, const std::vector<model::EntityId>& ids, const std::vector<geo::Vec2>& points) {
    auto& canvas = desk.canvas;
    canvas.setSelection(ids);
    canvas.startDrawTool(ActiveDrawTool::Hatch);
    const bool filled = canvas.activeDrawTool() == ActiveDrawTool::None;
    std::ranges::for_each(points, [&](const auto& point) { canvas.givePoint(point); });
    if (!filled) {
        canvas.finishActiveTool();
        canvas.clearSelection();
    }
}

/// HATCH pattern scale angle objects, Enter; or as -HATCH: Properties, Select and points in any order, Enter.
void hatch(Desk& desk, Given& given, const SpokenCommands& spoken) {
    auto& settings = desk.canvas.toolSettings();
    const auto style = [&](const std::string& name) {
        const auto* pattern = geo::findHatchPattern(plainWord(name));
        if (pattern == nullptr) {
            refuse(tl("There is no hatch pattern “%1”.").arg(shown(name)));
        }
        const double scale = pattern->isSolid() ? 1.0 : given.number(settings.hatchScale);
        const double angle = pattern->isSolid() ? 0.0 : given.number(settings.hatchRotation);
        if (!(scale > 0.0)) {
            refuse(tl("The scale has to be greater than 0."));
        }
        return [&settings, scale, angle, pattern] {
            settings.hatchPattern = pattern->name;
            settings.hatchScale = scale;
            settings.hatchRotation = angle;
        };
    };
    std::vector<model::EntityId> ids;
    std::vector<geo::Vec2> points;
    std::function<void()> use = [] {};
    while (true) {
        if (given.isPoint()) {
            points.push_back(given.point());
            continue;
        }
        const auto option = given.word();
        if (option.empty()) {
            break;
        }
        if (option == "P" || option == "PROPERTIES") {
            use = style(given.text());
        } else if (option == "S" || option == "SELECT") {
            ids = objects(desk, given, spoken);
        } else if (geo::findHatchPattern(option) != nullptr) {
            use = style(option);
            ids = objects(desk, given, spoken);
            break;
        } else {
            refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("HATCH"), shown(option)));
        }
    }
    use();
    if (!ids.empty()) {
        fill(desk, ids, {});
    }
    if (!points.empty()) {
        fill(desk, {}, points);
    }
}

/// ARRAY objects, Enter, Rectangular rows columns distances; or Polar centre number angle turned
void array(Desk& desk, Given& given, const SpokenCommands& spoken) {
    const auto ids = objects(desk, given, spoken);
    tools::ArrayForm form;
    const auto count = [&](double otherwise) { return static_cast<int>(std::clamp(given.number(otherwise), 0.0, 100'000.0)); };
    const auto kind = given.word();
    form.polar = kind == "P" || kind == "POLAR";
    if (form.polar) {
        form.centre = given.point();
        form.count = count(4.0);
        form.fill = given.number(360.0);
        form.turnItems = !given.word().starts_with('N');
    } else if (kind.empty() || kind == "R" || kind == "RECTANGULAR") {
        form.rows = count(1.0);
        form.columns = count(1.0);
        form.rowSpacing = form.rows > 1 ? given.number(1.0) : 1.0;
        form.columnSpacing = form.columns > 1 ? given.number(1.0) : 1.0;
    } else {
        refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("ARRAY"), shown(kind)));
    }
    if (ids.empty()) {
        return;
    }
    if (const auto* problem = form.problem(ids.size())) {
        refuse(tl(problem));
    }
    desk.canvas.setSelection(ids);
    desk.canvas.toolSettings().arrayForm = form.completed();
    desk.canvas.startDrawTool(ActiveDrawTool::ArrayPreview);
    desk.canvas.finishActiveTool();
    desk.canvas.clearSelection();
}

/// EXPLODE takes one object from a program and is over.
void explode(Desk& desk, Given& given, const SpokenCommands& spoken) {
    const std::vector<CommandInput> one{given.next(lisp::Question::Kind::Point), std::string{}};
    Given only{one, desk.document};
    desk.canvas.setSelection(objects(desk, only, spoken));
    desk.canvas.explodeSelection();
    desk.canvas.clearSelection();
}

/// PURGE what names verify
void purge(Desk& desk, Given& given) {
    const auto kind = given.word();
    const auto names = given.text();
    if (given.word().starts_with('Y')) {
        refuse(tl("PongoCAD purges without asking about each name: answer No."));
    }
    const auto unused = commands::unusedItems(desk.document);
    const auto matching = [&](std::vector<std::string> all) {
        std::erase_if(all, [&](const auto& name) { return !names.empty() && !isAmong(name, names); });
        return all;
    };
    const auto named = [&](auto all, auto find) {
        std::erase_if(all, [&](auto id) {
            const auto* found = find(id);
            return found == nullptr || (!names.empty() && !isAmong(found->name, names));
        });
        return all;
    };
    const bool all = kind == "A" || kind == "ALL";
    commands::TableItems chosen;
    if (all || kind == "B" || kind == "BLOCKS") {
        chosen.blocks = matching(unused.blocks);
    }
    if (all || kind == "LA" || kind == "LAYERS") {
        chosen.layers = named(unused.layers, [&](auto id) { return desk.document.findLayer(id); });
    }
    if (all || kind == "LT" || kind == "LTYPES") {
        chosen.linetypes = named(unused.linetypes, [&](auto id) { return desk.document.findLinetype(id); });
    }
    if (all || kind == "ST" || kind == "TEXTSTYLES") {
        chosen.textStyles = matching(unused.textStyles);
    }
    if (all || kind == "D" || kind == "DIMSTYLES") {
        chosen.dimensionStyles = matching(unused.dimensionStyles);
    }
    if (auto change = commands::removeItems(desk.document, commands::removableItems(desk.document, chosen))) {
        execute(desk, std::move(change));
    }
}

/// CHPROP objects, Enter, any number of properties, Enter
void properties(Desk& desk, Given& given, const SpokenCommands& spoken, bool asksForKind) {
    const auto ids = objects(desk, given, spoken);
    if (asksForKind) {
        if (const auto kind = given.word(); kind != "P" && kind != "PROPERTIES") {
            refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("CHANGE"), shown(kind)));
        }
    }
    std::vector<model::Entity> before;
    std::ranges::transform(ids, std::back_inserter(before), [&](auto id) { return *desk.document.findEntity(id); });
    auto after = before;
    const auto each = [&](auto change) { std::ranges::for_each(after, change); };
    for (auto option = given.word(); !option.empty(); option = given.word()) {
        const auto value = given.text();
        if (option == "LA" || option == "LAYER") {
            const auto* layer = layerNamed(desk.document, value);
            if (layer == nullptr) {
                refuse(tl("There is no layer “%1”.").arg(shown(value)));
            }
            each([&](auto& entity) { entity.layerId = layer->id; });
        } else if (option == "C" || option == "COLOR") {
            const auto color = colorNamed(value);
            if (!color) {
                refuse(tl("“%1” is not a color.").arg(shown(value)));
            }
            each([&](auto& entity) { entity.color = *color; });
        } else if (option == "LT" || option == "LTYPE") {
            const auto found = linetypeNamed(desk.document, value);
            if (!found) {
                refuse(tl("There is no linetype “%1” in the drawing.").arg(shown(value)));
            }
            each([&](auto& entity) { entity.linetype = *found; });
        } else if (option == "LW" || option == "LWEIGHT") {
            const auto weight = lineweightOf(plainWord(value), desk.document);
            each([&](auto& entity) { entity.lineweight = model::Lineweight{weight}; });
        } else if (option == "S" || option == "LTSCALE") {
            const double scale = shown(value).toDouble();
            if (!(scale > 0.0)) {
                refuse(tl("The scale has to be greater than 0."));
            }
            each([&](auto& entity) { entity.linetypeScale = scale; });
        } else {
            refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("CHPROP"), shown(option)));
        }
    }
    if (!before.empty()) {
        execute(desk, std::make_unique<commands::ModifyEntitiesCommand>(std::move(before), std::move(after), "CHPROP"));
    }
}

constexpr std::array<std::string_view, 43> kNames{
    "AREA",  "AA",
    "TEXT",  "DTEXT", "MTEXT", "T",      "MT",   "DT",     "LAYER",    "LA",       "INSERT",  "I",     "STYLE",  "ST",      "ZOOM", "Z",
    "UNDO",  "U",     "LINETYPE", "COLOR", "COLOUR", "SETVAR", "CHPROP", "CHANGE", "REGEN",   "REGENALL", "REDRAW", "GRAPHSCR", "TEXTSCR",
    "BLOCK", "B",     "HATCH", "H",      "BH",   "ARRAY",  "AR",
    "EXPLODE", "X",   "PURGE", "PU",    "LIMITS", "DIMSTYLE", "DST",
};

/// Variables whose names programs use as commands.
constexpr std::array<std::string_view, 16> kVariables{
    "OSMODE", "CLAYER", "CECOLOR", "CELTYPE", "CELWEIGHT", "LTSCALE", "ORTHOMODE", "PDMODE", "PDSIZE", "TEXTSIZE", "TEXTSTYLE", "FILLETRAD",
    "CMDECHO", "ATTREQ", "ATTDIA", "PICKSTYLE",
};

} // namespace

std::string plainWord(std::string_view word) {
    while (!word.empty() && (word.front() == '_' || word.front() == '.' || word.front() == '\'')) {
        if (word.front() == '.' && word.size() > 1 && word[1] >= '0' && word[1] <= '9') {
            break; // .5X
        }
        word.remove_prefix(1);
    }
    return QString::fromUtf8(word.data(), static_cast<qsizetype>(word.size())).trimmed().toUpper().toStdString();
}

std::optional<model::ColorRgb> colorNamed(std::string_view name) {
    const auto word = plainWord(name);
    if (word == "BYLAYER") {
        return model::ColorRgb::fromByLayer();
    }
    constexpr std::array<std::string_view, 7> kColors{"RED", "YELLOW", "GREEN", "CYAN", "BLUE", "MAGENTA", "WHITE"};
    if (const auto at = std::ranges::find(kColors, word); at != kColors.end()) {
        return io::dxf::aciToRgb(static_cast<int>(at - kColors.begin()) + 1);
    }
    const auto parts = shown(word).split(QLatin1Char{','});
    std::array<int, 3> values{};
    if (parts.size() != 1 && parts.size() != 3) {
        return std::nullopt;
    }
    for (qsizetype i = 0; i < parts.size(); ++i) {
        bool good = false;
        const double value = parts[i].toDouble(&good);
        if (!good || value < 0.0 || value > 256.0) {
            return std::nullopt;
        }
        values[static_cast<std::size_t>(i)] = static_cast<int>(value);
    }
    if (parts.size() == 1) {
        return values[0] == 256 ? std::optional{model::ColorRgb::fromByLayer()} : values[0] >= 1 ? std::optional{io::dxf::aciToRgb(values[0])} : std::nullopt;
    }
    const auto shade = [](int value) { return static_cast<std::uint8_t>(std::min(value, 255)); };
    return model::ColorRgb{shade(values[0]), shade(values[1]), shade(values[2])};
}

std::optional<model::LinetypeId> linetypeNamed(const model::Document& document, std::string_view name) {
    if (plainWord(name) == "BYLAYER") {
        return model::LinetypeId::byLayer();
    }
    const auto* found = document.findLinetypeByName(name);
    return found != nullptr ? std::optional{found->id} : std::nullopt;
}

bool SpokenCommands::knows(std::string_view name) { return std::ranges::contains(kNames, name) || std::ranges::contains(kVariables, name); }

std::optional<std::vector<std::uint64_t>> SpokenCommands::selected(std::string_view word) const {
    std::vector<std::uint64_t> out;
    if (word == "P" || word == "PREVIOUS") {
        return previous_;
    }
    if (word == "L" || word == "LAST" || word == "ALL") {
        for (const auto& entity : desk_.document.entities()) {
            if (entity.space == desk_.document.currentSpace()) {
                out.push_back(entity.id.value);
            }
        }
        if (word != "ALL" && !out.empty()) {
            out = {std::ranges::max(out)};
        }
        return out;
    }
    return std::nullopt;
}

SpokenCommands::Outcome SpokenCommands::run(std::string_view name, const std::vector<CommandInput>& all) {
    Given given{all, desk_.document};
    try {
        if (name == "TEXT" || name == "DTEXT" || name == "DT") {
            text(desk_, given);
        } else if (name == "MTEXT" || name == "T" || name == "MT") {
            paragraph(desk_, given);
        } else if (name == "AREA" || name == "AA") {
            area(desk_, given);
        } else if (name == "LAYER" || name == "LA") {
            layers(desk_, given);
        } else if (name == "INSERT" || name == "I") {
            insert(desk_, given);
        } else if (name == "BLOCK" || name == "B") {
            block(desk_, given, *this);
        } else if (name == "HATCH" || name == "H" || name == "BH") {
            hatch(desk_, given, *this);
        } else if (name == "EXPLODE" || name == "X") {
            explode(desk_, given, *this);
        } else if (name == "PURGE" || name == "PU") {
            purge(desk_, given);
        } else if (name == "DIMSTYLE" || name == "DST") {
            if (const auto option = given.word(); option != "R" && option != "RESTORE") {
                refuse(tl("%1 does not know the choice “%2”.").arg(QStringLiteral("DIMSTYLE"), shown(option)));
            }
            const auto style = given.text();
            if (!desk_.variables.set("DIMSTYLE", style)) {
                refuse(tl("There is no dimension style “%1”.").arg(shown(style)));
            }
        } else if (name == "LIMITS") {
            if (given.isPoint()) { // a drawing has no limits here
                (void)given.point();
                (void)given.point();
            } else if (!given.text().starts_with('O')) {
                (void)given.text();
            }
        } else if (name == "ARRAY" || name == "AR") {
            array(desk_, given, *this);
        } else if (name == "STYLE" || name == "ST") {
            textStyle(desk_, given);
        } else if (name == "ZOOM" || name == "Z") {
            zoom(desk_, given);
        } else if (name == "UNDO") {
            undo(desk_, given);
        } else if (name == "U") {
            desk_.undo.undo(desk_.document);
        } else if (name == "LINETYPE") {
            linetype(desk_, given);
        } else if (name == "COLOR" || name == "COLOUR") {
            color(desk_, given);
        } else if (name == "CHPROP" || name == "CHANGE") {
            properties(desk_, given, *this, name == "CHANGE");
        } else if (name == "SETVAR") {
            setVariable(desk_, given, {});
        } else if (std::ranges::contains(kVariables, name)) {
            setVariable(desk_, given, std::string{name});
        } // the rest only draws the screen again, which happens anyway
        return {.done = true};
    } catch (const NotYet&) {
        return {};
    } catch (const AskUser& question) {
        return {.ask = question.kind};
    }
}

} // namespace pongocad::ui
