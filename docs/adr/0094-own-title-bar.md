# ADR 0094: The main window has its own title bar

- Status: accepted
- Date: 2026-12-24

## Context

The quick tools and the search of the help took room beside the menus, and the title bar of Windows above them was empty. AutoCAD has them in one row: tools, the title in the middle, the search, the buttons of the window.

## Decision

1. `TitleBar` is the upper row of the main window and the menu bar is below it. Both are in one widget given to `QMainWindow::setMenuWidget()`.
2. The window stays an ordinary one for Windows. `WindowFrame` answers only two of its messages: WM_NCCALCSIZE, so that our area reaches the upper edge, and WM_NCHITTEST, which says where the title is. Dragging, snapping to edges, a double click, the menu under the right button, the shadow and resizing are still done by Windows.
3. Everything in the bar that is not a button or a text field drags the window.
4. Without the platform "windows" (offscreen tests, other systems) the frame is the usual one, and the bar has neither the title nor the buttons.

## Consequences

- Rejected: a frameless window, which would need all of this written anew, and `Qt::ExpandedClientAreaHint`, with which the look of the buttons is not ours.
- The list of layouts that Windows 11 shows over the maximize button does not appear.
- Dialogs keep the title bar of Windows.
