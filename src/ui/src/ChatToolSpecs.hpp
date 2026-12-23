#pragma once

#include <microcad/assistant/Conversation.hpp>

#include <vector>

namespace microcad::ui {

/// The tools of DrawingDraft, as the model is told about them.
[[nodiscard]] std::vector<assistant::ToolSpec> chatToolSpecs();

} // namespace microcad::ui
