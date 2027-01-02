#include <pongocad/core/model/Note.hpp>

#include <pongocad/core/model/Document.hpp>

#include <algorithm>
#include <cmath>
#include <iterator>

namespace pongocad::core::model {

std::vector<EntityId> objectsOf(const Document& document, const Note& note) {
    std::vector<EntityId> out;
    std::ranges::copy_if(note.objects, std::back_inserter(out), [&](EntityId id) { return document.findEntity(id) != nullptr; });
    return out;
}

geometry::Vec2 pinOf(const Document& document, const Note& note) {
    geometry::BoundingBox box;
    for (const auto id : objectsOf(document, note)) {
        box.expandToInclude(document.findEntity(id)->boundingBox());
    }
    const bool hasPlace = box.isValid() && std::isfinite(box.max.x) && std::isfinite(box.max.y); // lines may have no end
    return hasPlace ? box.max : note.place;
}

std::uint64_t nextNoteNumber(const std::vector<Note>& notes) noexcept {
    const auto last = std::ranges::max_element(notes, {}, &Note::number);
    return last == notes.end() ? 1 : last->number + 1;
}

} // namespace pongocad::core::model
