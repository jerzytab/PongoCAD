#pragma once

#include <pongocad/assistant/Conversation.hpp>

#include <vector>

namespace pongocad::ui {

/// The tools of DrawingDraft, as the model is told about them.
[[nodiscard]] std::vector<assistant::ToolSpec> chatToolSpecs();

} // namespace pongocad::ui
