#include <pongocad/io/native/DrawingMerge.hpp>

#include "DrawingNumbers.hpp"
#include "JsonMerge.hpp"
#include "NativeJson.hpp"
#include "Said.hpp"

#include <pongocad/core/commands/Compare.hpp>
#include <pongocad/core/geometry/Annotation.hpp>
#include <pongocad/core/model/Annotations.hpp>
#include <pongocad/core/model/Associations.hpp>
#include <pongocad/core/model/Fields.hpp>

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSet>

#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace pongocad::io::native {

namespace {

namespace model = core::model;
using Kind = MergeConflict::Kind;

QString text(const char* latin) { return QString::fromLatin1(latin); }

QJsonValue numberValue(qint64 number) { return QJsonValue{static_cast<double>(number)}; }

QJsonArray listOf(const QJsonObject& root, const char* key) { return root.value(QLatin1String{key}).toArray(); }

qint64 idOf(const QJsonObject& object) { return object.value(QLatin1String{"id"}).toInteger(); }

std::map<qint64, QJsonObject> byIds(const QJsonArray& list) {
    std::map<qint64, QJsonObject> out;
    for (const auto& value : list) {
        const auto object = value.toObject();
        out.emplace(idOf(object), object);
    }
    return out;
}

QJsonObject part(const QJsonObject& object, const std::function<bool(const QString&)>& isIn) {
    QJsonObject out;
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (isIn(it.key())) {
            out.insert(it.key(), it.value());
        }
    }
    return out;
}

void addAll(QJsonObject& to, const QJsonObject& from) {
    for (auto it = from.begin(); it != from.end(); ++it) {
        to.insert(it.key(), it.value());
    }
}

// ---- the same numbers for the same things ----

/// Numbers that nothing in the three drawings has.
class FreeNumbers {
public:
    explicit FreeNumbers(std::initializer_list<const QJsonObject*> roots) {
        for (const auto* root : roots) {
            for (const auto* list : {"layers", "layouts", "entities"}) {
                for (const auto& value : listOf(*root, list)) {
                    const auto object = value.toObject();
                    last_ = std::max({last_, idOf(object), object.value(QLatin1String{"draw_key"}).toInteger()});
                }
            }
        }
    }
    [[nodiscard]] qint64 next() { return ++last_; }

private:
    qint64 last_{0};
};

/// Layers, or layouts: those of `side` that only look like the ones of `base`, because a number was given again.
std::set<qint64> givenAgain(const QJsonObject& base, const QJsonObject& side, const char* list, const char* place) {
    std::set<qint64> out;
    const auto before = byIds(listOf(base, list));
    for (const auto& [id, item] : byIds(listOf(side, list))) {
        const auto known = before.find(id);
        if (known == before.end() || known->second.value(QLatin1String{"name"}) == item.value(QLatin1String{"name"})) {
            continue;
        }
        auto renamed = known->second;
        renamed.insert(QLatin1String{"name"}, item.value(QLatin1String{"name"}));
        if (!isSameJson(renamed, item)) { // otherwise only the name is new
            out.insert(id);
        }
    }
    if (out.empty()) {
        return out;
    }
    // Renamed, and not another one, when some object is on it in both.
    const auto objects = byIds(listOf(base, "entities"));
    for (const auto& value : listOf(side, "entities")) {
        const auto entity = value.toObject();
        const auto at = entity.value(QLatin1String{place}).toInteger();
        if (const auto known = objects.find(idOf(entity)); out.contains(at) && known != objects.end() && known->second.value(QLatin1String{place}).toInteger() == at) {
            out.erase(at);
        }
    }
    return out;
}

/// What is new in theirs gets the number of the same new thing in mine, or a free one.
NewNumbers::Map numbersOfTables(
    const QJsonObject& base, const QJsonObject& mine, const QJsonObject& theirs, const char* list, const char* place, FreeNumbers& free
) {
    NewNumbers::Map out;
    const auto before = byIds(listOf(base, list));
    const auto here = byIds(listOf(mine, list));
    const auto again = givenAgain(base, theirs, list, place);
    for (const auto& [id, item] : byIds(listOf(theirs, list))) {
        if (before.contains(id) && !again.contains(id)) {
            continue;
        }
        const auto name = item.value(QLatin1String{"name"}).toString();
        const auto same = std::ranges::find_if(here, [&](const auto& its) {
            return !before.contains(its.first) && its.second.value(QLatin1String{"name"}).toString().compare(name, Qt::CaseInsensitive) == 0;
        });
        if (same != here.end()) {
            out.emplace(id, same->first);
        } else if (here.contains(id) || before.contains(id)) {
            out.emplace(id, free.next());
        }
    }
    return out;
}

/// Objects of `side` with a number that `base` had given to something else. Only matters where the other side did not
/// leave the old object as it was.
std::vector<qint64> reusedNumbers(
    const model::Document& base, const model::Document& side, const QJsonObject& baseJson, const QJsonObject& otherJson
) {
    std::vector<qint64> out;
    model::EntityId kept{}; // numbers are given again only above all that are still there
    for (const auto& entity : side.entities()) {
        const auto* before = base.findEntity(entity.id);
        if (before == nullptr) {
            continue;
        }
        if (core::commands::isLikelySame(*before, entity)) {
            kept = entity.id;
            out.clear();
        } else {
            out.push_back(static_cast<qint64>(entity.id.value));
        }
    }
    if (out.empty()) {
        return out;
    }
    const auto before = byIds(listOf(baseJson, "entities"));
    const auto other = byIds(listOf(otherJson, "entities"));
    std::erase_if(out, [&](qint64 id) {
        const auto its = other.find(id);
        return its != other.end() && isSameJson(its->second, before.at(id));
    });
    return out;
}

/// What tells whether two new objects are one and the same.
QByteArray contentOf(QJsonObject entity) {
    for (const auto* key : {"id", "draw_key", "ordered"}) {
        entity.remove(QLatin1String{key});
    }
    return QJsonDocument{entity}.toJson(QJsonDocument::Compact);
}

NewNumbers::Map numbersOfObjects(const QJsonObject& base, const QJsonObject& mine, const QJsonObject& theirs, FreeNumbers& free) {
    NewNumbers::Map out;
    const auto before = byIds(listOf(base, "entities"));
    const auto here = byIds(listOf(mine, "entities"));
    QMultiHash<QByteArray, qint64> newHere;
    for (const auto& [id, entity] : here) {
        if (!before.contains(id)) {
            newHere.insert(contentOf(entity), id);
        }
    }
    for (const auto& [id, entity] : byIds(listOf(theirs, "entities"))) {
        if (before.contains(id)) {
            continue;
        }
        const auto content = contentOf(entity);
        if (const auto same = newHere.contains(content, id) ? newHere.find(content, id) : newHere.find(content); same != newHere.end()) {
            if (*same != id) {
                out.emplace(id, *same);
            }
            newHere.erase(same); // drawn in both, e.g. taken over from one to the other
        } else if (here.contains(id)) {
            out.emplace(id, free.next());
        }
    }
    return out;
}

// ---- groups as something said about each object ----

constexpr auto kGroup = "group";

struct Groups {
    std::map<QString, QJsonObject> all{}; ///< names and descriptions
};

/// Gives the objects the key of their group: that of the group of `base` with which it has a member in common.
Groups spreadGroups(QJsonObject& root, const std::map<qint64, QString>& base, const QString& mark) {
    Groups out;
    std::map<qint64, QString> keys;
    for (const auto& value : listOf(root, "groups")) {
        auto group = value.toObject();
        const auto members = group.take(QLatin1String{"objects"}).toArray();
        QString key;
        for (const auto& member : members) {
            if (const auto known = base.find(member.toInteger()); known != base.end() && !out.all.contains(known->second)) {
                key = known->second;
                break;
            }
        }
        if (key.isEmpty()) {
            key = mark + QString::number(out.all.size());
        }
        out.all.emplace(key, group);
        for (const auto& member : members) {
            keys.emplace(member.toInteger(), key);
        }
    }
    root.remove(QLatin1String{"groups"});
    if (keys.empty()) {
        return out;
    }
    QJsonArray entities;
    for (const auto& value : listOf(root, "entities")) {
        auto entity = value.toObject();
        if (const auto key = keys.find(idOf(entity)); key != keys.end()) {
            entity.insert(QLatin1String{kGroup}, key->second);
        }
        entities.append(entity);
    }
    root.insert(QLatin1String{"entities"}, entities);
    return out;
}

std::map<qint64, QString> groupKeys(const QJsonObject& root) {
    std::map<qint64, QString> out;
    for (const auto& value : listOf(root, "entities")) {
        const auto entity = value.toObject();
        if (const auto key = entity.value(QLatin1String{kGroup}).toString(); !key.isEmpty()) {
            out.emplace(idOf(entity), key);
        }
    }
    return out;
}

// ---- one object ----

enum class Aspect : std::uint8_t { Shape, Content, Look, Data, Silent };

Aspect aspectOf(const QString& type, const QString& key) {
    const auto isOneOf = [&key](std::initializer_list<const char*> keys) {
        return std::ranges::any_of(keys, [&](const char* one) { return key == QLatin1String{one}; });
    };
    if (isOneOf({"draw_key", "ordered", "hidden_in", kGroup})) {
        return Aspect::Silent; // not worth a question
    }
    if (isOneOf({"layer", "color", "linetype", "lineweight", "linetype_scale", "style"})) {
        return Aspect::Look;
    }
    if (isOneOf({"data", "hyperlink"})) {
        return Aspect::Data;
    }
    if (type == QLatin1String{"hatch"} && !isOneOf({"type", "loops", "links"})) {
        return Aspect::Look;
    }
    if ((type == QLatin1String{"text"} && isOneOf({"content", "runs", "paragraphs"})) || (type == QLatin1String{"insert"} && isOneOf({"attributes"}))) {
        return Aspect::Content;
    }
    return Aspect::Shape;
}

QString typeOf(const QJsonValue& entity) { return entity.toObject().value(QLatin1String{"type"}).toString(); }

/// Without what fields write: the date, for one, is another in every version.
QJsonValue withoutFieldLetters(const QJsonValue& value) {
    auto object = value.toObject();
    const auto runs = listOf(object, "runs");
    const auto hasField = [](const QJsonValue& run) { return run.toObject().contains(QLatin1String{"field"}); };
    if (std::ranges::any_of(runs, hasField)) {
        auto letters = object.value(QLatin1String{"content"}).toString().toUtf8();
        QJsonArray bare;
        for (qsizetype i = runs.size(); i-- > 0;) {
            auto run = runs[i].toObject();
            const auto from = run.take(QLatin1String{"from"}).toInteger();
            const auto to = run.take(QLatin1String{"to"}).toInteger();
            if (hasField(runs[i]) && from >= 0 && from <= to && to <= letters.size()) {
                letters.replace(from, to - from, QByteArray{1, '\x01'});
            }
            bare.append(run);
        }
        object.insert(QLatin1String{"content"}, QString::fromUtf8(letters));
        object.insert(QLatin1String{"runs"}, bare);
    }
    if (const auto fields = listOf(object, "fields"); !fields.isEmpty()) {
        auto cells = listOf(object, "cells");
        const auto columns = listOf(object, "columns").size();
        for (const auto& field : fields) {
            const auto at = field[QLatin1String{"row"}].toInteger() * columns + field[QLatin1String{"column"}].toInteger();
            if (at >= 0 && at < cells.size()) {
                cells[at] = QString{};
            }
        }
        object.insert(QLatin1String{"cells"}, cells);
    }
    return object;
}

/// Which objects it follows, and not where they were when last looked at.
QJsonObject targetsOf(QJsonObject links) {
    links.remove(QLatin1String{"reach"});
    QJsonArray points;
    for (const auto& point : listOf(links, "points")) {
        auto anchor = point.toObject();
        anchor.remove(QLatin1String{"index"});
        anchor.remove(QLatin1String{"count"});
        points.append(anchor);
    }
    links.insert(QLatin1String{"points"}, points);
    const auto only = [&links](const char* name, const char* key) {
        if (const auto it = links.find(QLatin1String{name}); it != links.end()) {
            *it = it->toObject().value(QLatin1String{key});
        }
    };
    only("centred", "round");
    only("through", "view");
    return links;
}

/// What an object takes from those it follows, so that it can be counted anew.
bool isFollowed(const QString& type, const QString& key) {
    const auto isOneOf = [&key](std::initializer_list<const char*> keys) {
        return std::ranges::any_of(keys, [&](const char* one) { return key == QLatin1String{one}; });
    };
    return key == QLatin1String{"links"} || (type == QLatin1String{"dimension"} && isOneOf({"first", "second", "vertex", "breaks", "view_factor"}))
        || (type == QLatin1String{"hatch"} && isOneOf({"loops"})) || (type == QLatin1String{"line"} && isOneOf({"start", "end"}));
}

/// Both moved only because what they follow did: mine, to be counted anew.
std::optional<QJsonObject> followingBoth(const ThreeValues& shape) {
    const auto type = typeOf(shape.mine);
    const auto links = shape.at(QStringLiteral("links"));
    if (!links.mine.isObject() || !links.theirs.isObject() || !isSameJson(targetsOf(links.mine.toObject()), targetsOf(links.theirs.toObject()))) {
        return std::nullopt;
    }
    const auto own = [&type](const QJsonValue& value) { return part(value.toObject(), [&](const QString& key) { return !isFollowed(type, key); }); };
    const ThreeValues rest{own(shape.base), own(shape.mine), own(shape.theirs)};
    if (rest.isClash()) {
        return std::nullopt;
    }
    auto out = part(shape.mine.toObject(), [&](const QString& key) { return isFollowed(type, key); });
    addAll(out, rest.chosen().toObject());
    return out;
}

// ---- the whole drawing ----

class Merger {
public:
    Merger(const QJsonObject& base, const QJsonObject& mine, const QJsonObject& theirs, std::span<const Keep> answers)
        : root_{base, mine, theirs}, free_{&base, &mine, &theirs}, answers_{answers} {}

    std::expected<QJsonObject, NativeError> run() {
        spread();
        mergeTables();
        mergeObjects();
        mergeSettings();
        dropUnused();
        if (!orderBlocks()) {
            return std::unexpected{NativeError{said("The drawings cannot be merged: their blocks would contain each other").toStdString()}};
        }
        giveOwnNames("layers");
        giveOwnNames("layouts");
        gatherGroups();
        return std::move(out_);
    }

    [[nodiscard]] const std::vector<MergeConflict>& conflicts() const noexcept { return conflicts_; }

private:
    using KeyOf = std::function<QString(const QJsonObject&)>;

    struct Table {
        const char* list;
        const char* key;
        Kind kind;
        bool whole{false}; ///< one or the other, and no mixture of them
    };

    Keep ask(MergeConflict conflict) {
        conflicts_.push_back(std::move(conflict));
        const auto at = conflicts_.size() - 1;
        return at < answers_.size() ? answers_[at] : Keep::Mine;
    }
    Keep ask(Kind kind, const QString& name) { return ask({.kind = kind, .name = name.toStdString()}); }

    static KeyOf byKey(const char* key) {
        return [key](const QJsonObject& item) {
            const auto value = item.value(QLatin1String{key});
            return value.isDouble() ? QString::number(value.toInteger()) : value.toString().toLower();
        };
    }

    void spread() {
        auto base = root_.base.toObject();
        auto mine = root_.mine.toObject();
        auto theirs = root_.theirs.toObject();
        groups_[0] = spreadGroups(base, {}, QStringLiteral("b"));
        const auto known = groupKeys(base);
        groups_[1] = spreadGroups(mine, known, QStringLiteral("m"));
        groups_[2] = spreadGroups(theirs, known, QStringLiteral("t"));
        root_ = {base, mine, theirs};
    }

    /// Mine first, then what is new in theirs. Never loses what somebody has changed.
    QJsonArray mergedList(const ThreeValues& lists, const KeyOf& keyOf, const std::function<QJsonObject(const ThreeValues&)>& mergeItem, const char* droppable) {
        const auto indexed = [&keyOf](const QJsonValue& list) {
            QHash<QString, QJsonValue> out;
            for (const auto& item : list.toArray()) {
                out.insert(keyOf(item.toObject()), item);
            }
            return out;
        };
        const auto base = indexed(lists.base);
        const auto theirs = indexed(lists.theirs);
        const auto gone = [&](const QString& key, const QJsonValue& item) { // in one side only, though it was in both
            if (!base.contains(key) || !isSameJson(base.value(key), item)) {
                return false;
            }
            if (droppable != nullptr) {
                unused_.insert(text(droppable) + QLatin1Char{'/'} + key); // unless something needs it
            }
            return droppable == nullptr;
        };
        QJsonArray out;
        QSet<QString> here;
        for (const auto& item : lists.mine.toArray()) {
            const auto key = keyOf(item.toObject());
            here.insert(key);
            if (const auto its = theirs.constFind(key); its != theirs.constEnd()) {
                out.append(mergeItem({base.value(key, QJsonValue::Undefined), item, *its}));
            } else if (!gone(key, item)) {
                out.append(item);
            }
        }
        for (const auto& item : lists.theirs.toArray()) {
            const auto key = keyOf(item.toObject());
            if (!here.contains(key) && !gone(key, item)) {
                out.append(item);
            }
        }
        return out;
    }

    QJsonObject mergedItem(ThreeValues item, Kind kind, bool whole) {
        const auto name = item.mine[QLatin1String{"name"}].toString();
        if (auto theirs = item.theirs.toObject(); item.base.isUndefined() && theirs.contains(QLatin1String{"name"})) {
            theirs.insert(QLatin1String{"name"}, name); // the same but for capital letters
            item.theirs = theirs;
        }
        const auto takesTheirs = [&] { return ask(kind, name) == Keep::Theirs; };
        if (!whole) {
            return mergedKeys(item, takesTheirs);
        }
        return item.isClash() ? (takesTheirs() ? item.theirs : item.mine).toObject() : item.chosen().toObject();
    }

    void mergeTables() {
        static constexpr std::array kTables{
            Table{"layers", "id", Kind::Layer}, Table{"linetypes", "name", Kind::Linetype, true}, Table{"text_styles", "name", Kind::Style},
            Table{"dimension_styles", "name", Kind::Style}, Table{"table_styles", "name", Kind::Style}, Table{"leader_styles", "name", Kind::Style},
            Table{"multiline_styles", "name", Kind::Style, true}, Table{"blocks", "name", Kind::Block, true}, Table{"layouts", "id", Kind::Layout},
        };
        for (const auto& table : kTables) {
            mergeList(text(table.list), byKey(table.key), table.kind, table.whole, table.list);
        }
        for (const auto* list : {"layer_states", "named_views", "named_ucs", "named_screen_parts"}) {
            mergeList(text(list), byKey("name"), Kind::Other, true, nullptr);
        }
        // Two people may have given one number to two notes; reading the drawing gives them others.
        mergeList(
            QStringLiteral("notes"),
            [](const QJsonObject& note) { return QString::number(note.value(QLatin1String{"number"}).toInteger()) + note.value(QLatin1String{"written"}).toString(); },
            Kind::Other, false, nullptr
        );
        mergeDataSets();
        mergeTies();
    }

    void mergeList(const QString& list, const KeyOf& keyOf, Kind kind, bool whole, const char* droppable) {
        const auto merged = mergedList(
            root_.at(list), keyOf, [&](const ThreeValues& item) { return mergedItem(item, kind, whole); }, droppable
        );
        if (!merged.isEmpty()) {
            out_.insert(list, merged);
        }
        done_.insert(list);
    }

    /// Two people may have added fields to one set.
    void mergeDataSets() {
        const auto list = QStringLiteral("data_sets");
        const auto fields = QStringLiteral("fields");
        const auto merged = mergedList(
            root_.at(list), byKey("name"),
            [&](const ThreeValues& set) {
                auto out = set.mine.toObject();
                out.insert(fields, mergedList(
                    set.at(fields), byKey("name"), [&](const ThreeValues& field) { return mergedItem(field, Kind::Other, true); }, nullptr
                ));
                return out;
            },
            nullptr
        );
        if (!merged.isEmpty()) {
            out_.insert(list, merged);
        }
        done_.insert(list);
    }

    void mergeTies() {
        const auto constraints = QStringLiteral("constraints");
        const auto whole = [](const QJsonObject& item) { return QString::fromUtf8(QJsonDocument{item}.toJson(QJsonDocument::Compact)); };
        mergeList(constraints, whole, Kind::Other, true, nullptr);

        const auto parameters = QStringLiteral("parameters");
        const auto values = root_.at(parameters);
        QJsonObject out;
        for (const auto& list : {QStringLiteral("lengths"), QStringLiteral("variables")}) {
            out.insert(list, mergedList(
                values.at(list), byKey("name"),
                [&](ThreeValues item) {
                    auto base = item.base.toObject();
                    auto theirs = item.theirs.toObject();
                    for (const auto& key : {QStringLiteral("start"), QStringLiteral("end")}) { // measured anew from the objects
                        putJson(base, key, item.mine.toObject().value(key));
                        putJson(theirs, key, item.mine.toObject().value(key));
                    }
                    return mergedItem({item.base.isUndefined() ? item.base : QJsonValue{base}, item.mine, theirs}, Kind::Other, true);
                },
                nullptr
            ));
        }
        if (!listOf(out, "lengths").isEmpty() || !listOf(out, "variables").isEmpty()) {
            out_.insert(parameters, out);
        }
        done_.insert(parameters);
    }

    void mergeObjects() {
        const auto base = byIds(listOf(root_.base.toObject(), "entities"));
        const auto mine = byIds(listOf(root_.mine.toObject(), "entities"));
        const auto theirs = byIds(listOf(root_.theirs.toObject(), "entities"));
        std::set<qint64> ids;
        for (const auto* side : {&mine, &theirs}) {
            for (const auto& [id, entity] : *side) {
                ids.insert(id);
            }
        }
        const auto at = [](const auto& side, qint64 id) {
            const auto found = side.find(id);
            return found != side.end() ? QJsonValue{found->second} : QJsonValue{QJsonValue::Undefined};
        };
        QJsonArray out;
        for (const auto id : ids) {
            if (const auto merged = mergedObject(id, {at(base, id), at(mine, id), at(theirs, id)}); !merged.isEmpty()) {
                out.append(merged);
            }
        }
        std::ranges::for_each(copies_, [&](const auto& copy) { out.append(copy); }); // with the highest numbers
        out_.insert(QStringLiteral("entities"), out);
        done_.insert(QStringLiteral("entities"));
    }

    /// Empty when it is gone.
    QJsonObject mergedObject(qint64 id, const ThreeValues& object) {
        MergeConflict conflict{.object = {static_cast<std::uint64_t>(id)}};
        if (object.mine.isUndefined() || object.theirs.isUndefined()) {
            if (!object.isClash() || object.base.isUndefined()) {
                return (object.base.isUndefined() && object.mine.isUndefined() ? object.theirs : object.chosen()).toObject();
            }
            conflict.removedInMine = object.mine.isUndefined();
            conflict.removedInTheirs = object.theirs.isUndefined();
            return (ask(conflict) == Keep::Theirs ? object.theirs : object.mine).toObject();
        }
        if (!object.isClash()) {
            return object.chosen().toObject();
        }
        const auto type = typeOf(object.mine);
        if (typeOf(object.theirs) != type || (!object.base.isUndefined() && typeOf(object.base) != type)) {
            conflict.shape = true;
            return answered(conflict, object, object.mine.toObject(), object.theirs.toObject());
        }
        const auto aspect = [&](Aspect which) {
            const auto of = [&](const QJsonValue& value) { return part(value.toObject(), [&](const QString& key) { return aspectOf(type, key) == which; }); };
            return ThreeValues{object.base.isUndefined() ? object.base : QJsonValue{of(object.base)}, of(object.mine), of(object.theirs)};
        };
        // Both ways at once, as the question is asked only when all is known about it.
        QJsonObject withMine;
        QJsonObject withTheirs;
        const auto put = [&](const QJsonValue& either) {
            addAll(withMine, either.toObject());
            addAll(withTheirs, either.toObject());
        };
        const auto putUnit = [&](const ThreeValues& values, bool& clash) {
            const ThreeValues bare{withoutFieldLetters(values.base), withoutFieldLetters(values.mine), withoutFieldLetters(values.theirs)};
            if (!bare.isClash()) {
                put(isSameJson(bare.mine, bare.base) && !isSameJson(bare.theirs, bare.base) ? values.theirs : values.mine);
            } else if (const auto following = followingBoth(values)) {
                put(*following);
            } else {
                clash = true;
                addAll(withMine, values.mine.toObject());
                addAll(withTheirs, values.theirs.toObject());
            }
        };
        const auto putKeys = [&](const ThreeValues& values, bool& clash) {
            addAll(withMine, mergedKeys(values, [&] { return !(clash = true); }));
            addAll(withTheirs, mergedKeys(values, [] { return true; }));
        };
        putUnit(aspect(Aspect::Shape), conflict.shape);
        putUnit(aspect(Aspect::Content), conflict.content);
        putKeys(aspect(Aspect::Look), conflict.look);
        put(mergedKeys(aspect(Aspect::Silent), [] { return false; }));
        const auto data = aspect(Aspect::Data);
        putKeys(data, conflict.data);
        if (conflict.data) { // field by field
            conflict.data = false;
            mergeData(data, conflict.data, withMine, withTheirs);
        }
        if (!conflict.shape && !conflict.content && !conflict.look && !conflict.data) {
            return withMine;
        }
        return answered(conflict, object, withMine, withTheirs);
    }

    QJsonObject answered(const MergeConflict& conflict, const ThreeValues& object, const QJsonObject& withMine, const QJsonObject& withTheirs) {
        const auto keep = ask(conflict);
        if (keep == Keep::Both && conflict.canKeepBoth()) {
            auto copy = object.theirs.toObject();
            copy.insert(QLatin1String{"id"}, numberValue(free_.next()));
            copy.remove(QLatin1String{"draw_key"});
            copies_.push_back(copy);
        }
        return keep == Keep::Theirs ? withTheirs : withMine;
    }

    static void mergeData(const ThreeValues& both, bool& clash, QJsonObject& withMine, QJsonObject& withTheirs) {
        const auto key = QStringLiteral("data");
        const auto link = QStringLiteral("hyperlink");
        clash = both.at(link).isClash();
        const auto data = both.at(key);
        QJsonObject mine;
        QJsonObject theirs;
        for (const auto& set : data.keys()) {
            const auto values = data.at(set);
            if (values.mine.isUndefined() || values.theirs.isUndefined()) { // a set with values goes before none
                const auto kept = values.isClash() && values.mine.isUndefined() ? values.theirs : values.chosen();
                putJson(mine, set, kept);
                putJson(theirs, set, kept);
                continue;
            }
            mine.insert(set, mergedKeys(values, [&] { return !(clash = true); }));
            theirs.insert(set, mergedKeys(values, [] { return true; }));
        }
        if (data.isClash()) {
            withMine.insert(key, mine);
            withTheirs.insert(key, theirs);
        }
    }

    void mergeSettings() {
        // How one was looking at the drawing when it was saved.
        static const QSet<QString> kSilent{
            text("format"), text("schema_version"), text("name"), text("active_layer"), text("active"), text("active_text_style"),
            text("active_dimension_style"), text("active_table_style"), text("active_leader_style"), text("active_multiline_style"),
            text("view_rotation"), text("screen_parts"), text("ucs"), text("annotation"),
        };
        mergeMap();
        for (const auto& key : root_.keys()) {
            if (done_.contains(key)) {
                continue;
            }
            const auto values = root_.at(key);
            const bool inAll = values.base.isObject() && values.mine.isObject() && values.theirs.isObject();
            if (!values.isClash() || kSilent.contains(key)) {
                putJson(out_, key, values.chosen());
            } else if (inAll && key == QLatin1String{"project"}) {
                out_.insert(key, mergedKeys(values, [&] { return ask(Kind::Setting, key) == Keep::Theirs; }));
            } else {
                putJson(out_, key, ask(Kind::Setting, key) == Keep::Theirs ? values.theirs : values.mine);
            }
        }
    }

    void mergeMap() {
        const auto key = QStringLiteral("map");
        const auto map = root_.at(key);
        const auto source = [](const QJsonObject& layer) {
            QString out;
            for (const auto* part : {"name", "file", "address", "table"}) {
                out += layer.value(QLatin1String{part}).toString() + QLatin1Char{'\n'};
            }
            return out;
        };
        QJsonObject out{{"layers", mergedList(
            map.at(QStringLiteral("layers")), source, [&](const ThreeValues& layer) { return mergedItem(layer, Kind::Other, false); }, nullptr
        )}};
        const auto area = map.at(QStringLiteral("area"));
        putJson(out, QStringLiteral("area"), area.isClash() && ask(Kind::Setting, key) == Keep::Theirs ? area.theirs : area.chosen());
        if (out.size() > 1 || !listOf(out, "layers").isEmpty()) {
            out_.insert(key, out);
        }
        done_.insert(key);
    }

    // ---- afterwards ----

    /// What `value` names: "blocks/door", "layers/7" and so on. Styles of all kinds are alike, as the kinds of objects are not looked at.
    static void collectNames(const QJsonValue& value, QSet<QString>& names) {
        if (value.isArray()) {
            for (const auto& item : value.toArray()) {
                collectNames(item, names);
            }
            return;
        }
        const auto object = value.toObject();
        for (auto it = object.begin(); it != object.end(); ++it) {
            const auto& key = it.key();
            if (key == QLatin1String{"layer"}) {
                names.insert(QStringLiteral("layers/") + QString::number(it->toInteger()));
            } else if (key == QLatin1String{"space"}) {
                names.insert(QStringLiteral("layouts/") + QString::number(it->toInteger()));
            } else if (key == QLatin1String{"linetype"}) {
                names.insert(QStringLiteral("linetypes/") + it->toString().toLower());
            } else if (key == QLatin1String{"block"}) {
                names.insert(QStringLiteral("blocks/") + it->toString().toLower());
            } else if (key == QLatin1String{"style"} || key == QLatin1String{"text_style"}) {
                names.insert(QStringLiteral("styles/") + it->toString().toLower());
            } else if (it->isArray() || it->isObject()) {
                collectNames(*it, names);
            }
        }
    }

    /// One side removed it and the other did not touch it: it stays only if something there is now needs it.
    void dropUnused() {
        static constexpr std::array kLists{"layers", "linetypes", "text_styles", "dimension_styles", "table_styles", "leader_styles", "multiline_styles", "blocks", "layouts"};
        const auto nameOf = [](const char* list, const QJsonObject& item) {
            const auto id = item.value(QLatin1String{"id"});
            return text(list) + QLatin1Char{'/'} + (id.isDouble() ? QString::number(id.toInteger()) : item.value(QLatin1String{"name"}).toString().toLower());
        };
        QSet<QString> used;
        collectNames(out_.value(QLatin1String{"entities"}), used);
        collectNames(out_.value(QLatin1String{"active"}), used);
        used.insert(QStringLiteral("layers/") + QString::number(out_.value(QLatin1String{"active_layer"}).toInteger()));
        for (const auto* key : {"active_text_style", "active_dimension_style", "active_table_style", "active_leader_style", "active_multiline_style"}) {
            used.insert(QStringLiteral("styles/") + out_.value(QLatin1String{key}).toString().toLower());
        }
        const auto isUsed = [&](const char* list, const QString& name) {
            return used.contains(text(list).endsWith(QLatin1String{"_styles"}) ? QStringLiteral("styles") + name.sliced(name.indexOf(QLatin1Char{'/'})) : name);
        };
        QSet<QString> looked;
        for (bool again = true; again;) { // what is kept needs other things in turn
            again = false;
            for (const auto* list : kLists) {
                for (const auto& value : listOf(out_, list)) {
                    const auto name = nameOf(list, value.toObject());
                    if (!looked.contains(name) && (!unused_.contains(name) || isUsed(list, name))) {
                        looked.insert(name);
                        collectNames(value, used);
                        again = true;
                    }
                }
            }
        }
        for (const auto* list : kLists) {
            QJsonArray kept;
            for (const auto& value : listOf(out_, list)) {
                if (looked.contains(nameOf(list, value.toObject()))) {
                    kept.append(value);
                }
            }
            out_.insert(QLatin1String{list}, kept);
        }
        const auto views = listOf(out_, "named_views");
        QJsonArray kept;
        std::ranges::copy_if(views, std::back_inserter(kept), [&](const QJsonValue& view) {
            const auto space = view[QLatin1String{"space"}].toInteger();
            return space == 0 || looked.contains(QStringLiteral("layouts/") + QString::number(space));
        });
        if (kept.size() != views.size()) {
            out_.insert(QLatin1String{"named_views"}, kept);
        }
    }

    /// A block comes after those it contains. False when that cannot be.
    bool orderBlocks() {
        std::map<QString, QJsonObject> blocks;
        QStringList names;
        for (const auto& value : listOf(out_, "blocks")) {
            const auto block = value.toObject();
            names << block.value(QLatin1String{"name"}).toString().toLower();
            blocks.emplace(names.back(), block);
        }
        enum class State : std::uint8_t { Waiting, Open, Done };
        std::map<QString, State> states;
        QJsonArray ordered;
        const auto visit = [&](const auto& self, const QString& name) -> bool {
            const auto block = blocks.find(name);
            if (block == blocks.end() || states[name] == State::Done) {
                return true;
            }
            if (states[name] == State::Open) {
                return false;
            }
            states[name] = State::Open;
            QSet<QString> inside;
            collectNames(block->second.value(QLatin1String{"entities"}), inside);
            const bool good = std::ranges::all_of(blocks, [&](const auto& other) {
                return !inside.contains(QStringLiteral("blocks/") + other.first) || self(self, other.first);
            });
            states[name] = State::Done;
            ordered.append(block->second);
            return good;
        };
        const bool good = std::ranges::all_of(names, [&](const QString& name) { return visit(visit, name); });
        out_.insert(QLatin1String{"blocks"}, ordered);
        return good;
    }

    /// Two things may have been given one name.
    void giveOwnNames(const char* list) {
        QJsonArray items;
        QSet<QString> taken;
        for (const auto& value : listOf(out_, list)) {
            taken.insert(value[QLatin1String{"name"}].toString().toLower());
        }
        QSet<QString> seen;
        for (const auto& value : listOf(out_, list)) {
            auto item = value.toObject();
            const auto name = item.value(QLatin1String{"name"}).toString();
            auto own = name;
            for (int i = 2; seen.contains(own.toLower()) || (own != name && taken.contains(own.toLower())); ++i) {
                own = QStringLiteral("%1 (%2)").arg(name).arg(i);
            }
            seen.insert(own.toLower());
            item.insert(QLatin1String{"name"}, own);
            items.append(item);
        }
        out_.insert(QLatin1String{list}, items);
    }

    void gatherGroups() {
        std::map<QString, QJsonArray> members;
        QJsonArray entities;
        for (const auto& value : listOf(out_, "entities")) {
            auto entity = value.toObject();
            if (const auto key = entity.take(QLatin1String{kGroup}).toString(); !key.isEmpty()) {
                members[key].append(entity.value(QLatin1String{"id"}));
            }
            entities.append(entity);
        }
        if (members.empty()) {
            return;
        }
        out_.insert(QLatin1String{"entities"}, entities);
        const auto of = [](const Groups& groups, const QString& key) {
            const auto found = groups.all.find(key);
            return found != groups.all.end() ? QJsonValue{found->second} : QJsonValue{QJsonValue::Undefined};
        };
        QJsonArray groups;
        for (const auto& [key, objects] : members) {
            const ThreeValues told{of(groups_[0], key), of(groups_[1], key), of(groups_[2], key)};
            auto group = told.mine.isUndefined() ? told.theirs.toObject() : told.theirs.isUndefined() ? told.mine.toObject() : mergedKeys(told, [] { return false; });
            group.insert(QLatin1String{"objects"}, objects);
            groups.append(group);
        }
        out_.insert(QLatin1String{"groups"}, groups);
    }

    ThreeValues root_;
    FreeNumbers free_;
    std::span<const Keep> answers_;
    std::array<Groups, 3> groups_{};
    std::vector<MergeConflict> conflicts_{};
    std::vector<QJsonObject> copies_{};
    QSet<QString> unused_{};
    QSet<QString> done_{};
    QJsonObject out_{};
};

/// Annotative objects are kept in the size for the scale shown last, which is no change of theirs.
void showAt(model::Document& document, double scale) {
    auto next = document.annotation();
    next.scale = scale;
    next.addScales = false;
    for (const auto& entity : model::changedByAnnotation(document, next)) {
        document.updateEntity(entity);
    }
}

/// Dimensions, hatches and the like of `side` that now follow objects as the other side has left them.
void followFrom(model::Document& merged, const QJsonArray& before, const model::Document& side) {
    const auto now = byIds(listOf(wholeDrawing(merged, {}), "entities"));
    const auto its = byIds(before);
    model::EntityChanges changes;
    std::set<model::EntityId> changed;
    for (const auto& [id, entity] : its) {
        const model::EntityId object{static_cast<std::uint64_t>(id)};
        const auto found = now.find(id);
        if (found == now.end()) {
            changes.removed.push_back(object);
        } else if (!isSameJson(found->second, entity)) {
            changed.insert(object);
            if (!merged.findEntity(object)->links) {
                changes.changed.push_back(object);
            }
        }
    }
    while (!changes.empty()) {
        auto after = model::followers(merged, changes);
        std::erase_if(after, [&](const model::Entity& entity) { // taken from the other side, which knew where things are
            return side.findEntity(entity.id) == nullptr;
        });
        changes = model::furtherChanges(after);
        for (const auto& entity : after) {
            merged.updateEntity(entity);
        }
    }
}

} // namespace

std::expected<DrawingMerge, NativeError> DrawingMerge::of(
    const Document* base, const Document& mine, const Document& theirs, const std::filesystem::path& folder
) {
    DrawingMerge out;
    out.folder_ = folder;
    std::optional<Document> before = base != nullptr ? std::optional{*base} : std::nullopt;
    auto here = mine;
    auto there = theirs;
    const bool mineWins = !before || !core::geometry::isSameScale(here.annotation().scale, before->annotation().scale);
    const double scale = (mineWins ? here : there).annotation().scale;
    for (auto* document : {&here, &there, before ? &*before : nullptr}) {
        if (document != nullptr) {
            showAt(*document, scale);
        }
    }
    out.mineJson_ = wholeDrawing(here, folder);
    out.theirsJson_ = wholeDrawing(there, folder);
    if (before) {
        out.baseJson_ = wholeDrawing(*before, folder);
    }

    FreeNumbers free{&out.baseJson_, &out.mineJson_, &out.theirsJson_};
    if (before) {
        const auto reusedHere = reusedNumbers(*before, here, out.baseJson_, out.theirsJson_);
        const auto reusedThere = reusedNumbers(*before, there, out.baseJson_, out.mineJson_);
        for (const auto& [reused, json] : {std::pair{&reusedHere, &out.mineJson_}, std::pair{&reusedThere, &out.theirsJson_}}) {
            NewNumbers numbers;
            std::ranges::for_each(*reused, [&](qint64 id) { numbers.objects.emplace(id, free.next()); });
            renumber(*json, numbers);
        }
        NewNumbers again; // the newest layer or layout was removed and another one made
        for (const auto id : givenAgain(out.baseJson_, out.mineJson_, "layers", "layer")) {
            again.layers.emplace(id, free.next());
        }
        for (const auto id : givenAgain(out.baseJson_, out.mineJson_, "layouts", "space")) {
            again.layouts.emplace(id, free.next());
        }
        renumber(out.mineJson_, again);
    }
    NewNumbers tables;
    tables.layers = numbersOfTables(out.baseJson_, out.mineJson_, out.theirsJson_, "layers", "layer", free);
    tables.layouts = numbersOfTables(out.baseJson_, out.mineJson_, out.theirsJson_, "layouts", "space", free);
    renumber(out.theirsJson_, tables);
    NewNumbers objects; // once their layers can be compared
    objects.objects = numbersOfObjects(out.baseJson_, out.mineJson_, out.theirsJson_, free);
    renumber(out.theirsJson_, objects);

    for (const auto& [json, document] : {std::pair{&out.mineJson_, &out.mine_}, std::pair{&out.theirsJson_, &out.theirs_}}) {
        // Objects have to be in the order of their numbers.
        QJsonArray entities;
        for (const auto& [id, entity] : byIds(listOf(*json, "entities"))) {
            entities.append(entity);
        }
        json->insert(QLatin1String{"entities"}, entities);
        auto read = drawingFrom(*json, folder);
        if (!read) {
            return std::unexpected{read.error()};
        }
        *document = std::move(*read);
    }
    Merger merger{out.baseJson_, out.mineJson_, out.theirsJson_, {}};
    if (const auto merged = merger.run(); !merged) {
        return std::unexpected{merged.error()};
    }
    out.conflicts_ = merger.conflicts();
    return out;
}

std::expected<model::Document, NativeError> DrawingMerge::result(std::span<const Keep> answers) const {
    Merger merger{baseJson_, mineJson_, theirsJson_, answers};
    const auto json = merger.run();
    if (!json) {
        return std::unexpected{json.error()};
    }
    auto merged = drawingFrom(*json, folder_);
    if (!merged) {
        return merged;
    }
    followFrom(*merged, listOf(mineJson_, "entities"), mine_);
    followFrom(*merged, listOf(theirsJson_, "entities"), theirs_);
    for (const auto& entity : model::textsWithNewFields(*merged)) {
        merged->updateEntity(entity);
    }
    return merged;
}

} // namespace pongocad::io::native
