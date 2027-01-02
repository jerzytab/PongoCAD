#include "DrawingNumbers.hpp"

#include <QJsonArray>

#include <algorithm>
#include <initializer_list>
#include <vector>

namespace pongocad::io::native {

namespace {

QJsonValue changed(const QJsonValue& number, const NewNumbers::Map& numbers) {
    const auto found = numbers.find(number.toInteger());
    return number.isDouble() && found != numbers.end() ? QJsonValue{static_cast<double>(found->second)} : number;
}

void change(QJsonObject& object, const char* key, const NewNumbers::Map& numbers) {
    if (const auto it = object.find(QLatin1String{key}); it != object.end()) {
        *it = changed(*it, numbers);
    }
}

void changeList(QJsonObject& object, const char* key, const NewNumbers::Map& numbers) {
    const auto it = object.find(QLatin1String{key});
    if (it == object.end()) {
        return;
    }
    std::vector<double> ids;
    for (const auto& value : it->toArray()) {
        ids.push_back(changed(value, numbers).toDouble());
    }
    std::ranges::sort(ids); // as they are expected to be
    QJsonArray out;
    std::ranges::for_each(ids, [&](double id) { out.append(id); });
    *it = out;
}

template <typename Change>
void changeEach(QJsonObject& object, const char* key, Change its) {
    const auto it = object.find(QLatin1String{key});
    if (it == object.end()) {
        return;
    }
    QJsonArray out;
    for (const auto& value : it->toArray()) {
        auto item = value.toObject();
        its(item);
        out.append(value.isObject() ? QJsonValue{item} : value);
    }
    *it = out;
}

/// Fields of texts and tables, and the places of constraints, say "object" at different depths.
QJsonValue withObjects(const QJsonValue& value, const NewNumbers::Map& numbers) {
    if (value.isArray()) {
        QJsonArray out;
        for (const auto& item : value.toArray()) {
            out.append(withObjects(item, numbers));
        }
        return out;
    }
    if (!value.isObject()) {
        return value;
    }
    auto out = value.toObject();
    for (auto it = out.begin(); it != out.end(); ++it) {
        *it = it.key() == QLatin1String{"object"} ? changed(*it, numbers) : withObjects(*it, numbers);
    }
    return out;
}

void changeObjectsIn(QJsonObject& object, std::initializer_list<const char*> keys, const NewNumbers::Map& numbers) {
    for (const auto* key : keys) {
        if (const auto it = object.find(QLatin1String{key}); it != object.end()) {
            *it = withObjects(*it, numbers);
        }
    }
}

QJsonObject linksWith(QJsonObject links, const NewNumbers::Map& numbers) {
    changeEach(links, "points", [&](QJsonObject& anchor) {
        change(anchor, "object", numbers);
        change(anchor, "other", numbers);
    });
    change(links, "frame", numbers);
    changeList(links, "crossed", numbers);
    changeList(links, "boundary", numbers);
    const auto inside = [&](const char* part, std::initializer_list<const char*> keys) {
        if (const auto it = links.find(QLatin1String{part}); it != links.end()) {
            auto its = it->toObject();
            std::ranges::for_each(keys, [&](const char* key) { change(its, key, numbers); });
            *it = its;
        }
    };
    inside("through", {"view"});
    inside("slope", {"top", "foot"});
    inside("centred", {"round"});
    return links;
}

void changeLayers(QJsonObject& entity, const NewNumbers::Map& layers) {
    change(entity, "layer", layers);
    changeList(entity, "frozen_layers", layers);
    changeEach(entity, "layer_looks", [&](QJsonObject& look) { change(look, "layer", layers); });
}

} // namespace

QJsonObject renumbered(QJsonObject object, const NewNumbers& numbers) {
    change(object, "id", numbers.objects);
    change(object, "space", numbers.layouts);
    changeLayers(object, numbers.layers);
    changeObjectsIn(object, {"runs", "fields"}, numbers.objects);
    if (const auto links = object.find(QLatin1String{"links"}); links != object.end()) {
        *links = linksWith(links->toObject(), numbers.objects);
    }
    return object;
}

void renumber(QJsonObject& root, const NewNumbers& numbers) {
    if (numbers.empty()) {
        return;
    }
    changeEach(root, "layers", [&](QJsonObject& layer) { change(layer, "id", numbers.layers); });
    change(root, "active_layer", numbers.layers);
    changeEach(root, "layer_states", [&](QJsonObject& state) {
        change(state, "active_layer", numbers.layers);
        changeEach(state, "layers", [&](QJsonObject& layer) { change(layer, "id", numbers.layers); });
    });
    changeEach(root, "layouts", [&](QJsonObject& layout) { change(layout, "id", numbers.layouts); });
    changeEach(root, "named_views", [&](QJsonObject& view) { change(view, "space", numbers.layouts); });
    changeEach(root, "blocks", [&](QJsonObject& block) {
        changeEach(block, "entities", [&](QJsonObject& part) { changeLayers(part, numbers.layers); }); // other numbers are its own
    });
    changeEach(root, "entities", [&](QJsonObject& entity) { entity = renumbered(entity, numbers); });
    changeEach(root, "groups", [&](QJsonObject& group) { changeList(group, "objects", numbers.objects); });
    changeEach(root, "notes", [&](QJsonObject& note) {
        change(note, "space", numbers.layouts);
        changeList(note, "objects", numbers.objects);
    });
    changeObjectsIn(root, {"constraints", "parameters"}, numbers.objects);
}

} // namespace pongocad::io::native
