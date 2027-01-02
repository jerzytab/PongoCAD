#pragma once

#include <pongocad/core/geometry/Vec2.hpp>
#include <pongocad/core/model/Ids.hpp>

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace pongocad::core::model {

class Document;

enum class NoteState : std::uint8_t { Open, InProgress, Done };
/// As in files.
inline constexpr std::array<std::string_view, 3> kNoteStateNames{"open", "in_progress", "done"};

/// Something to be said or done about objects. It is no object itself: it is neither printed nor copied with them, and
/// it stays when they are erased.
struct Note {
    std::uint64_t number{0}; ///< shown to the user, never given again while the note is there
    std::vector<EntityId> objects{};
    SpaceId space{};
    geometry::Vec2 place{}; ///< where the objects were when it was written
    std::string text{};
    std::string picture{};  ///< a file, with forward slashes; absolute, as those of pictures
    NoteState state{NoteState::Open};
    std::string author{};
    std::string written{};  ///< "2027-01-02T14:30:05"
};

/// Those of its objects that are still there.
[[nodiscard]] std::vector<EntityId> objectsOf(const Document& document, const Note& note);
/// Where it is pinned: the upper right corner of its objects, or where they were.
[[nodiscard]] geometry::Vec2 pinOf(const Document& document, const Note& note);

[[nodiscard]] std::uint64_t nextNoteNumber(const std::vector<Note>& notes) noexcept;

} // namespace pongocad::core::model
