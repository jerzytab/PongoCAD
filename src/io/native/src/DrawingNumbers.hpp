#pragma once

#include <QJsonObject>

#include <map>

namespace pongocad::io::native {

/// Other numbers for what a drawing, written as JSON, calls by numbers. What is not listed keeps its own.
struct NewNumbers {
    using Map = std::map<qint64, qint64>;
    Map objects{};
    Map layers{};
    Map layouts{};

    [[nodiscard]] bool empty() const noexcept { return objects.empty() && layers.empty() && layouts.empty(); }
};

/// Changes them everywhere they are mentioned.
void renumber(QJsonObject& root, const NewNumbers& numbers);
/// The same in one object of the drawing.
[[nodiscard]] QJsonObject renumbered(QJsonObject object, const NewNumbers& numbers);

} // namespace pongocad::io::native
