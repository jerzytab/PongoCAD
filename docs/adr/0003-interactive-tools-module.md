# ADR 0003: Interactive tools as classes in the `tools` module

- **Status**: Accepted
- **Date**: 2026-12-20

## Context

All the logic of drawing and editing commands was in `CanvasWidget`: a large `switch` over `ActiveDrawTool` in the click handler, another for typed values and a third for drawing the preview. The state of a tool (`toolPoints_`, `offsetTargetId_`, `offsetDistance_`) was scattered over the fields of the widget. Such code could not be tested without Qt, and every new command needed changes in three places of a file of over 3000 lines.

The list of commands was duplicated: a table of suggestions in `CanvasWidget` and a chain of `if`s in `MainWindow::onCommandSubmitted`.

## Decision

1. **`tools::Tool` is the state machine of one command.** Methods: `start`, `onPoint`, `onNumber`, `onKeyword`, `finish` (Enter), `cancel` (Esc) and `preview`. Tools that modify the selection report `requiresSelection()`. The canvas then collects the selection first and only then calls `start`.
2. **`tools::ToolHost` is the only way of a tool to the world.** It gives access to the document (read only), the selection, `execute(Command)` through `UndoStack`, messages, picking an object and settings (`ToolSettings`). `CanvasWidget` implements it with the inner class `ToolHostAdapter`, and the tests use a fake.
3. **A preview is data, not drawing.** `ToolPreview` holds shapes in the style of a rubber band, a ghost or a guide line, and labels anchored to a point of the world with an offset in pixels.
4. **The `tools` module does not depend on Qt.** Texts of messages are in UTF-8 (`std::string_view`).
5. **One catalog of commands.** `tools::standardCommands()` serves both to recognise a typed command and to make suggestions. `MainWindow` assigns actions to names in a map of handlers.

## Consequences

- **Positive**: the behaviour of all 13 tools and of the input parser has unit tests (`tests/tools/test_tools.cpp`). A new tool is a new class, without changes in `CanvasWidget`. `CanvasWidget.cpp` shrank from about 3100 to about 1200 lines (drawing and overlays are in separate files).
- **Negative**: `CanvasWidget` still handles editing with grips and window selection outside the tool system.
- **Behaviour kept**: messages, the order of steps and the meaning of typed values are the same as before the change. This also holds for scaling with the cursor, where the factor is distance / 50. Mistakes in this behaviour are fixed in separate changes.
