# ADR 0126: Side panels in one place

## Status

Accepted

## Context

Each panel (properties, library, calculator, help, chat) chose its place and width by itself when it was first shown.
Properties and library shared the height, the others became tabs under the library, and the drawing moved each time.

## Decision

- All panels are tabs of one place on the right, always in the same order. Their first width is the same (360 px).
- Side panels take the whole height of the window. The command line is as wide as the drawing.
- The calculator and the chat still remember the side they were docked at, and any panel can be dragged elsewhere.

## Consequences

- Two panels are seen together only after one of them is dragged beside the other or undocked.
- `MainWindow::showPanel()` is the one way to show a panel. A new panel has to be added to `arrangePanels()`.
