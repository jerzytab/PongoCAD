#include <microcad/ui/DrawingDraft.hpp>

#include "ChatNumbers.hpp"
#include "ChatToolSpecs.hpp"
#include "Translated.hpp"

#include <microcad/automation/ScriptDocument.hpp>
#include <microcad/core/model/Block.hpp>
#include <microcad/core/model/Calculator.hpp>
#include <microcad/core/model/Units.hpp>
#include <microcad/ui/CanvasWidget.hpp>
#include <microcad/ui/EntityPainter.hpp>
#include <microcad/ui/GlyphPainter.hpp>

#include <QBuffer>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QPainter>

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <span>
#include <utility>

namespace microcad::ui {

namespace geo = core::geometry;
namespace model = core::model;

/// One drawing's.
struct DraftState {
    struct Step {
        QString method;
        QJsonObject params;
        QJsonArray made; ///< ids of new objects
    };
    automation::ScriptDocument work;
    model::SpaceId space;       ///< all is drawn there, whatever the user looks at
    std::uint64_t revision{0};  ///< of the drawing it was made from
    std::vector<Step> steps{};
    bool renumbered{false};     ///< the ids the model knows are no longer true
    bool stuck{false};          ///< does not fit the drawing as it is now
};

namespace {

constexpr int kUsualObjects = 150;
constexpr int kMostObjects = 1000;
constexpr qsizetype kMostText = 40000; ///< characters: the user pays for each
constexpr qsizetype kMostNames = 60;
constexpr QSize kPicture{1024, 768};
const QString kIds = QStringLiteral("ids");
const QString kObjects = QStringLiteral("objects");
const QString kMore = QStringLiteral("more");
const QString kAround = QStringLiteral("around");
const QString kByLayer = QStringLiteral("bylayer");

automation::ScriptDocument copyOf(const model::Document& drawing, model::SpaceId space) {
    auto copy = drawing;
    if (space.isModel() || copy.findLayout(space) != nullptr) {
        copy.setCurrentSpace(space);
    }
    return {std::move(copy), "AI Chat"};
}

std::vector<model::EntityId> sortedIds(std::span<const model::EntityId> ids) {
    std::vector<model::EntityId> out{ids.begin(), ids.end()};
    std::ranges::sort(out);
    const auto repeated = std::ranges::unique(out);
    out.erase(repeated.begin(), repeated.end());
    return out;
}

QJsonArray toJson(std::span<const model::EntityId> ids) {
    QJsonArray out;
    for (const auto id : ids) {
        out.append(static_cast<qint64>(id.value));
    }
    return out;
}

QString compact(const QJsonValue& value) {
    const auto json = value.isArray() ? QJsonDocument{value.toArray()} : QJsonDocument{value.toObject()};
    return QString::fromUtf8(json.toJson(QJsonDocument::Compact));
}

/// Digits that say nothing cost as much as the others.
QJsonValue rounded(const QJsonValue& value) {
    if (value.isDouble()) {
        return std::round(value.toDouble() * 1e6) / 1e6;
    }
    if (value.isArray()) {
        QJsonArray out;
        for (const auto& item : value.toArray()) {
            out.append(rounded(item));
        }
        return out;
    }
    if (value.isObject()) {
        auto out = value.toObject();
        for (const auto& key : out.keys()) {
            out.insert(key, rounded(out.value(key)));
        }
        return out;
    }
    return value;
}

/// Some models fill in every field they know about.
QJsonObject withoutEmpty(QJsonObject fields) {
    for (const auto& key : fields.keys()) {
        const auto value = fields.value(key);
        if (value.isNull() || (value.isString() && value.toString().isEmpty()) || (value.isArray() && value.toArray().isEmpty())) {
            fields.remove(key);
        }
    }
    return fields;
}

QJsonObject withByLayer(QJsonObject fields) {
    for (const auto& key : {QStringLiteral("color"), QStringLiteral("linetype")}) {
        if (fields.value(key).toString().compare(kByLayer, Qt::CaseInsensitive) == 0) {
            fields.insert(key, QJsonValue::Null);
        }
    }
    return fields;
}

QJsonArray renamed(QJsonArray ids, const std::map<qint64, qint64>& names) {
    for (auto id : ids) {
        if (const auto found = names.find(id.toInteger()); found != names.end()) {
            id = found->second;
        }
    }
    return ids;
}

/// The same request about objects that have other ids now.
QJsonObject renamed(QJsonObject params, const std::map<qint64, qint64>& names) {
    if (params.contains(kIds)) {
        params.insert(kIds, renamed(params.value(kIds).toArray(), names));
    }
    if (auto objects = params.value(kObjects).toArray(); !objects.isEmpty()) {
        for (auto object : objects) {
            if (auto fields = object.toObject(); fields.contains(kAround)) {
                fields.insert(kAround, renamed(fields.value(kAround).toArray(), names));
                object = fields;
            }
        }
        params.insert(kObjects, objects);
    }
    return params;
}

std::optional<geo::BoundingBox> areaIn(const QJsonObject& params) {
    const auto area = params.value(QStringLiteral("area")).toArray();
    if (area.size() != 4) {
        return std::nullopt;
    }
    return geo::BoundingBox::fromTwoPoints({area[0].toDouble(), area[1].toDouble()}, {area[2].toDouble(), area[3].toDouble()});
}

QString shortNumber(double value) { return QString::number(value, 'g', 8); }

QString boxText(const geo::BoundingBox& box) {
    return QStringLiteral("x from %1 to %2, y from %3 to %4")
        .arg(shortNumber(box.min.x), shortNumber(box.max.x), shortNumber(box.min.y), shortNumber(box.max.y));
}

QByteArray pictureOf(const model::Document& drawing, const Viewport& view) {
    QImage image{kPicture, QImage::Format_RGB32};
    image.fill(Qt::white);
    QPainter painter{&image};
    painter.setRenderHint(QPainter::Antialiasing, true);
    GlyphPainter glyphs;
    DrawStyle style;
    style.background = Qt::white;
    style.onPaper = !drawing.currentSpace().isModel();
    EntityPainter{drawing, view, glyphs, style}.drawSpace(painter, drawing.currentSpace());
    painter.end();
    QByteArray out;
    QBuffer file{&out};
    file.open(QIODevice::WriteOnly);
    image.save(&file, "PNG");
    return out;
}

QStringList firstOf(const QStringList& names) {
    return names.size() <= kMostNames ? names : names.first(kMostNames) + QStringList{QStringLiteral("and %1 more").arg(names.size() - kMostNames)};
}

QString layersOf(const model::Document& drawing) {
    QStringList out;
    for (const auto& layer : drawing.layers()) {
        QStringList about{QStringLiteral("#%1%2%3").arg(layer.color.r, 2, 16, QLatin1Char{'0'}).arg(layer.color.g, 2, 16, QLatin1Char{'0'}).arg(layer.color.b, 2, 16, QLatin1Char{'0'})};
        if (layer.id == drawing.activeLayerId()) {
            about.append(QStringLiteral("the current one"));
        }
        if (layer.locked) {
            about.append(QStringLiteral("is locked"));
        }
        if (!layer.visible || layer.frozen) {
            about.append(QStringLiteral("not shown"));
        }
        out.append(QStringLiteral("\"%1\" (%2)").arg(QString::fromStdString(layer.name), about.join(QStringLiteral(", "))));
    }
    return firstOf(out).join(QStringLiteral(", "));
}

template <typename Things, typename NameOf>
QString namesOf(const Things& things, NameOf nameOf) {
    QStringList out;
    for (const auto& thing : things) {
        out.append(QStringLiteral("\"%1\"").arg(QString::fromStdString(std::string{nameOf(thing)})));
    }
    return out.isEmpty() ? QStringLiteral("there are none") : firstOf(out).join(QStringLiteral(", "));
}

QString describe(const model::Document& drawing) {
    const auto space = drawing.currentSpace();
    const auto unit = model::insertUnits()[static_cast<std::size_t>(drawing.units().insertUnit)];
    const auto objects = std::ranges::count(drawing.entities(), space, &model::Entity::space);
    const auto box = drawing.computeExtents(space);
    const auto& dimensions = drawing.currentDimensionStyle();
    QStringList lines;
    if (const auto* sheet = drawing.findLayout(space); sheet != nullptr) {
        lines.append(QStringLiteral("The user looks at the sheet \"%1\", %2 x %3 mm, drawn in millimetres of the paper.")
                         .arg(QString::fromStdString(sheet->name), shortNumber(sheet->width), shortNumber(sheet->height)));
    } else if (unit.millimetres > 0.0) {
        lines.append(QStringLiteral("Unit of the drawing: %1 mm.").arg(shortNumber(unit.millimetres)));
    } else {
        lines.append(QStringLiteral("The drawing has no unit."));
    }
    lines.append(
        objects == 0 ? QStringLiteral("There are no objects.") : QStringLiteral("Objects: %1, %2.").arg(objects).arg(boxText(box))
    );
    lines.append(QStringLiteral("Layers: %1.").arg(layersOf(drawing)));
    lines.append(QStringLiteral("Loaded linetypes: %1.").arg(namesOf(drawing.linetypes(), [](const auto& its) { return its.name; })));
    lines.append(QStringLiteral("Blocks: %1.").arg(namesOf(drawing.blocks(), [](const auto& its) { return its->name; })));
    lines.append(QStringLiteral("Text of dimensions is %1 high.").arg(shortNumber(dimensions.textHeight * dimensions.scale)));
    return lines.join(QLatin1Char{'\n'});
}

bool changesObjects(const QString& tool) {
    static const std::array kTools{
        QStringLiteral("add_objects"), QStringLiteral("change_objects"), QStringLiteral("transform_objects"), QStringLiteral("remove_objects"),
    };
    return std::ranges::contains(kTools, tool);
}

/// "2 x line, circle", in the order in which they came.
QString kindsOf(const QJsonArray& objects) {
    static constexpr std::array<std::pair<const char*, const char*>, 11> kNames{{
        std::pair{"line", "Line"},           std::pair{"circle", "Circle"}, std::pair{"arc", "Arc"},
        std::pair{"polyline", "Polyline"},   std::pair{"ellipse", "Ellipse"}, std::pair{"point", "Point"},
        std::pair{"text", "Text"},           std::pair{"dimension", "Dimension"}, std::pair{"insert", "Block"},
        std::pair{"hatch", "Hatch"},         std::pair{"table", "Table"},
    }};
    std::vector<std::pair<QString, int>> counts;
    for (const auto& object : objects) {
        const auto type = object[QStringLiteral("type")].toString();
        const auto found = std::ranges::find(counts, type, &std::pair<QString, int>::first);
        found != counts.end() ? void(++found->second) : void(counts.emplace_back(type, 1));
    }
    QStringList out;
    for (const auto& [type, count] : counts) {
        const auto known = std::ranges::find_if(kNames, [&](const auto& pair) { return type == QLatin1String{pair.first}; });
        const auto name = known != kNames.end() ? tl(known->second).toLower() : type;
        out.append(count == 1 ? name : QStringLiteral("%1 \u00d7 %2").arg(count).arg(name));
    }
    return out.join(QStringLiteral(", "));
}

} // namespace

DrawingDraft::DrawingDraft(Drawing drawing, QObject* parent) : ChatTools{parent}, drawing_{std::move(drawing)} {}

DrawingDraft::~DrawingDraft() = default;

std::vector<assistant::ToolSpec> DrawingDraft::specs() const { return chatToolSpecs(); }

QString DrawingDraft::title(const QString& tool) const {
    static const std::map<QString, const char*> kTitles{
        {QStringLiteral("read_drawing"), "Reads the drawing"},     {QStringLiteral("look_at_drawing"), "Looks at the drawing"},
        {QStringLiteral("add_objects"), "Draws"},                  {QStringLiteral("change_objects"), "Changes objects"},
        {QStringLiteral("transform_objects"), "Transforms objects"},    {QStringLiteral("remove_objects"), "Removes objects"},
        {QStringLiteral("set_layer"), "Sets a layer"},             {QStringLiteral("calculate"), "Calculates"},
    };
    const auto found = kTitles.find(tool);
    return found != kTitles.end() ? tl(found->second) : tool;
}

QString DrawingDraft::detail(const assistant::ToolCall& call, const assistant::ToolResult& result) const {
    const auto& given = call.arguments;
    const auto count = [](qsizetype objects) { return tl("objects: %1").arg(objects); };
    if (call.name == QStringLiteral("add_objects")) {
        return kindsOf(given.value(kObjects).toArray());
    }
    if (call.name == QStringLiteral("read_drawing")) {
        return count(QJsonDocument::fromJson(result.text.toUtf8()).object().value(QStringLiteral("found")).toInteger());
    }
    if (call.name == QStringLiteral("transform_objects")) {
        const auto kind = given.value(QStringLiteral("kind")).toString();
        const auto* name = kind == QStringLiteral("rotate") ? "rotation" : kind == QStringLiteral("scale") ? "scaling" : kind == QStringLiteral("mirror") ? "mirroring" : "moving";
        return tl(name) + QStringLiteral(", ") + count(given.value(kIds).toArray().size());
    }
    if (call.name == QStringLiteral("change_objects") || call.name == QStringLiteral("remove_objects")) {
        return count(given.value(kIds).toArray().size());
    }
    if (call.name == QStringLiteral("set_layer")) {
        return given.value(QStringLiteral("name")).toString();
    }
    if (call.name == QStringLiteral("calculate")) {
        const auto values = QJsonDocument::fromJson(result.text.toUtf8()).object();
        QStringList out;
        for (auto it = values.begin(); it != values.end(); ++it) {
            out.append(it.key() + QStringLiteral(" = ") + it.value().toString());
        }
        return out.join(QLatin1Char{'\n'});
    }
    return {};
}

QString DrawingDraft::beginTurn() {
    elsewhere_ = false;
    if (!drawing_.isOpen()) {
        return QStringLiteral("[Added by the program: no drawing is open, so the tools do not work now.]");
    }
    drawingChanged();
    const auto selected = drawing_.canvas.selectedEntityIds();
    QStringList lines{QStringLiteral("[Added by the program: the drawing now]")};
    if (!decision_.isEmpty()) {
        lines.append(std::exchange(decision_, {}));
    }
    if (!waiting_.isEmpty()) {
        lines.append(QStringLiteral("Your changes still wait for the user, who has neither taken nor discarded them; they are counted below."));
    }
    if (state_ && std::exchange(state_->renumbered, false)) {
        lines.append(QStringLiteral("The user has changed the drawing since, so your waiting objects have new ids: read them again."));
    }
    lines.append(describe(state_ ? state_->work.upToDate() : drawing_.document));
    lines.append(QStringLiteral("The user sees %1.").arg(boxText(drawing_.canvas.viewport().visibleWorldBounds())));
    lines.append(QStringLiteral("Selected objects: %1.").arg(selected.size()));
    return lines.join(QLatin1Char{'\n'});
}

void DrawingDraft::begin() {
    if (!state_) {
        const auto space = drawing_.document.currentSpace();
        state_ = std::make_shared<DraftState>(copyOf(drawing_.document, space), space, drawing_.document.revision());
    }
}

assistant::ToolResult DrawingDraft::run(const assistant::ToolCall& call, bool pictures) {
    const auto failed = [&](const QString& why) { return assistant::ToolResult{call.id, call.name, why, true}; };
    if (elsewhere_ || !drawing_.isOpen()) {
        return failed(QStringLiteral("The user has opened another drawing in the meantime. Stop here and say so."));
    }
    drawingChanged();
    begin();
    if (state_->stuck) {
        return failed(QStringLiteral(
            "The user has changed the drawing so that your waiting changes no longer fit it. Stop here and ask them to discard the changes."
        ));
    }
    if (std::exchange(state_->renumbered, false)) {
        return failed(QStringLiteral(
            "This was not done: the user has changed the drawing in the meantime. Your waiting changes are kept, "
            "but your objects have new ids. Read the drawing again and go on."
        ));
    }
    if (call.name == QStringLiteral("look_at_drawing")) {
        return look(call, pictures);
    }
    const auto answer = perform(call);
    if (!answer) {
        return failed(answer.error());
    }
    return {call.id, call.name, compact(*answer)};
}

DrawingDraft::Answer DrawingDraft::perform(const assistant::ToolCall& call) {
    const auto& params = call.arguments;
    if (call.name == QStringLiteral("read_drawing")) {
        return read(params);
    }
    if (call.name == QStringLiteral("add_objects")) {
        QJsonArray objects;
        for (const auto& object : params.value(kObjects).toArray()) {
            const auto fields = withNumbers(withoutEmpty(object.toObject()));
            if (!fields) {
                return std::unexpected{QStringLiteral("Object %1, %2").arg(objects.size() + 1).arg(fields.error())};
            }
            objects.append(withByLayer(*fields));
        }
        if (objects.isEmpty()) {
            return std::unexpected{QStringLiteral("There is nothing in \"objects\".")};
        }
        return change(QStringLiteral("add"), {{kObjects, objects}});
    }
    if (call.name == QStringLiteral("change_objects")) {
        const auto set = withNumbers(params.value(QStringLiteral("set")).toObject());
        if (!set) {
            return std::unexpected{set.error()};
        }
        return change(QStringLiteral("update"), {{kIds, params.value(kIds)}, {QStringLiteral("set"), withByLayer(*set)}});
    }
    if (call.name == QStringLiteral("transform_objects")) {
        auto wanted = withNumbers(withoutEmpty(params));
        if (!wanted) {
            return std::unexpected{wanted.error()};
        }
        wanted->remove(kMore);
        return change(QStringLiteral("transform"), *wanted);
    }
    if (call.name == QStringLiteral("remove_objects")) {
        return change(QStringLiteral("remove"), {{kIds, params.value(kIds)}});
    }
    if (call.name == QStringLiteral("set_layer")) {
        auto set = withoutEmpty(params);
        const auto name = set.take(QStringLiteral("name"));
        return change(
            QStringLiteral("set_layer"), {{QStringLiteral("name"), name}, {QStringLiteral("create"), true}, {QStringLiteral("set"), set}}
        );
    }
    if (call.name == QStringLiteral("calculate")) {
        QJsonObject out;
        for (const auto& expression : params.value(QStringLiteral("expressions")).toArray()) {
            const auto value = model::calculate(expression.toString().toStdString());
            out.insert(expression.toString(), QString::fromStdString(value ? model::calcText(*value) : value.error()));
        }
        return out;
    }
    return std::unexpected{QStringLiteral("There is no such tool.")};
}

DrawingDraft::Answer DrawingDraft::change(const QString& method, const QJsonObject& params) {
    const auto answer = state_->work.call(method, params);
    if (!answer) {
        return std::unexpected{answer.error()};
    }
    const bool makes = method == QStringLiteral("add") || params.value(QStringLiteral("copy")).toBool();
    state_->steps.push_back({method, params, makes ? answer->toArray() : QJsonArray{}});
    refresh();
    return makes ? QJsonObject{{kIds, *answer}} : QJsonObject{{QStringLiteral("done"), true}};
}

DrawingDraft::Answer DrawingDraft::read(const QJsonObject& params) {
    auto wanted = withoutEmpty(params);
    if (wanted.value(QStringLiteral("selected")).toBool()) {
        wanted.insert(kIds, toJson(drawing_.canvas.selectedEntityIds()));
    }
    const auto& drawing = state_->work.upToDate();
    const auto found = state_->work.call(QStringLiteral("entities"), wanted);
    if (!found) {
        return std::unexpected{found.error()};
    }
    const auto area = areaIn(wanted);
    const int most = std::clamp(wanted.value(QStringLiteral("limit")).toInt(kUsualObjects), 1, kMostObjects);
    QJsonArray objects;
    qsizetype length = 0;
    qsizetype count = 0;
    for (const auto& object : found->toArray()) {
        const auto* entity = drawing.findEntity(model::EntityId{static_cast<std::uint64_t>(object[QStringLiteral("id")].toInteger())});
        if (area && (entity == nullptr || !entity->boundingBox().intersects(*area))) {
            continue;
        }
        ++count;
        if (objects.size() < most && length < kMostText) {
            const auto one = rounded(withoutEmpty(object.toObject()));
            length += compact(one).size();
            objects.append(one);
        }
    }
    return QJsonObject{{QStringLiteral("found"), count}, {QStringLiteral("listed"), objects.size()}, {kObjects, objects}};
}

assistant::ToolResult DrawingDraft::look(const assistant::ToolCall& call, bool pictures) {
    assistant::ToolResult out{call.id, call.name};
    if (!pictures) {
        out.text = QStringLiteral("You cannot see pictures. Check the drawing with read_drawing.");
        out.failed = true;
        return out;
    }
    const auto& drawing = state_->work.upToDate();
    auto area = areaIn(call.arguments).value_or(where_);
    if (!area.isValid()) {
        area = drawing.computeExtents(drawing.currentSpace());
    }
    if (!area.isValid()) {
        out.text = QStringLiteral("There is nothing in the drawing.");
        return out;
    }
    if (area.width() + area.height() <= geo::kDefaultEps) {
        area = area.inflated(1.0);
    }
    Viewport view;
    view.setScreenSize(QSizeF{kPicture});
    view.fitBox(area, 40.0);
    out.text = QStringLiteral("The picture shows %1.").arg(boxText(view.visibleWorldBounds()));
    out.picture = pictureOf(drawing, view);
    return out;
}

void DrawingDraft::showDrawn(const std::vector<assistant::ToolCall>& calls, std::vector<assistant::ToolResult>& results) {
    if (!state_ || std::ranges::any_of(results, &assistant::ToolResult::failed)
        || std::ranges::contains(calls, QStringLiteral("look_at_drawing"), &assistant::ToolCall::name)) {
        return;
    }
    const auto last = std::ranges::find_if(calls.rbegin(), calls.rend(), changesObjects, &assistant::ToolCall::name);
    if (last == calls.rend() || last->arguments.value(kMore).toBool()) {
        return;
    }
    auto& result = results[static_cast<std::size_t>(std::distance(calls.begin(), last.base()) - 1)];
    const auto seen = look({}, true);
    result.text += QLatin1Char{'\n'} + seen.text;
    result.picture = seen.picture;
}

void DrawingDraft::endTurn() {
    if (state_ && state_->steps.empty()) {
        state_.reset(); // a copy of the drawing that is of no use now
    }
}

bool DrawingDraft::canApply() const { return !waiting_.isEmpty() && !state_->stuck; }

void DrawingDraft::apply() {
    drawingChanged();
    if (!canApply()) {
        return;
    }
    const auto taken = std::exchange(state_, nullptr); // first, as the drawing tells that it has changed
    refresh();
    decision_ = QStringLiteral("The user has taken your last changes into the drawing. The ids of the objects have stayed the same.");
    if (auto changes = taken->work.takeChanges()) {
        drawing_.undo.executeAndPush(std::move(changes), drawing_.document);
    }
    drawing_.canvas.update();
}

void DrawingDraft::discard() {
    if (waiting_.isEmpty()) {
        return;
    }
    state_.reset();
    decision_ = QStringLiteral("The user has discarded your last changes: they are not in the drawing.");
    refresh();
}

void DrawingDraft::show() {
    if (where_.isValid()) {
        drawing_.canvas.zoomTo(where_);
    }
}

void DrawingDraft::drawingChanged() {
    if (!state_ || state_->revision == drawing_.document.revision()) {
        return;
    }
    if (state_->steps.empty()) {
        state_.reset();
    } else {
        replay();
    }
    refresh();
}

void DrawingDraft::replay() {
    DraftState again{copyOf(drawing_.document, state_->space), state_->space, drawing_.document.revision()};
    std::map<qint64, qint64> names;
    for (const auto& step : state_->steps) {
        const auto params = renamed(step.params, names);
        const auto answer = again.work.call(step.method, params);
        if (!answer) {
            state_->stuck = true; // it may fit again after an undo
            state_->revision = drawing_.document.revision();
            return;
        }
        const auto made = step.made.isEmpty() ? QJsonArray{} : answer->toArray();
        for (qsizetype i = 0; i < std::min(made.size(), step.made.size()); ++i) {
            names[step.made[i].toInteger()] = made[i].toInteger();
        }
        again.steps.push_back({step.method, params, made});
    }
    again.renumbered = state_->renumbered || std::ranges::any_of(names, [](const auto& pair) { return pair.first != pair.second; });
    *state_ = std::move(again);
}

std::shared_ptr<DraftState> DrawingDraft::take() {
    elsewhere_ = true;
    auto out = std::exchange(state_, nullptr);
    decision_.clear();
    refresh();
    return out;
}

void DrawingDraft::restore(std::shared_ptr<DraftState> state) {
    elsewhere_ = true;
    state_ = std::move(state);
    refresh();
}

void DrawingDraft::refresh() {
    waiting_.clear();
    where_ = geo::BoundingBox::empty();
    if (!state_ || state_->steps.empty()) {
        drawing_.canvas.setDraftLook(std::nullopt);
        emit changed();
        return;
    }
    if (state_->stuck) {
        waiting_ = tl("The drawing has changed so much that these changes no longer fit it. Undo your change or discard them.");
        drawing_.canvas.setDraftLook(std::nullopt);
        emit changed();
        return;
    }
    const auto& work = state_->work.upToDate();
    DraftLook look{.drawing = &work, .changed = {}, .gone = {}};
    const auto see = [&](const model::Entity& entity) {
        if (const auto box = entity.boundingBox(); box.isValid()) {
            where_.expandToInclude(box);
        }
    };
    const auto added = state_->work.added(std::numeric_limits<std::size_t>::max());
    for (const auto* entity : added) {
        look.changed.push_back(entity->id);
        see(*entity);
    }
    std::size_t changedOnes = 0;
    for (const auto id : sortedIds(state_->work.touched())) {
        const auto* before = drawing_.document.findEntity(id);
        if (before == nullptr) {
            continue; // a new one
        }
        look.gone.push_back(id);
        see(*before);
        if (const auto* after = work.findEntity(id)) {
            ++changedOnes;
            look.changed.push_back(id);
            see(*after);
        }
    }
    QStringList parts;
    const auto count = [&](const QString& text, std::size_t number) {
        if (number > 0) {
            parts.append(text.arg(number));
        }
    };
    count(tl("New: %1"), added.size());
    count(tl("Changed: %1"), changedOnes);
    count(tl("Removed: %1"), look.gone.size() - changedOnes);
    if (drawing_.document.layers() != work.layers()) {
        parts.append(tl("Layers"));
    }
    waiting_ = parts.join(QStringLiteral(" \u00b7 "));
    drawing_.canvas.setDraftLook(std::move(look));
    emit changed();
}

} // namespace microcad::ui
