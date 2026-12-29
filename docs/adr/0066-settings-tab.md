# ADR 0066: The settings tab

## Status

Accepted.

## Context

The OPTIONS command was in the menu but did nothing. The grid, ortho, tracking and kinds of snaps went back to the defaults at every start, and the sizes of the cursor, grips and
apertures were constants in the code. The keys F3 and F7–F11 were shown in tooltips but did not work.

## Decision

1. **OPTIONS opens the tab "Settings"**, not a window. It is always last, after the drawings, so the numbers of drawing tabs do not shift. It also works without an open drawing.
2. **A change works at once** and is saved at once. There is no "Apply" button, there is "Restore Defaults".
3. **One copy of the state**: `CanvasPreferences` in the drawing area. The status bar, the keys, the commands and the tab change it, and the signal `preferencesChanged()` refreshes
   the others and saves only what changed.
4. **`ProgramSettings`** keeps the rest: the interval of automatic copies, the proposed format of saving and the Python program.
5. **Loaded sizes are brought into the range of the sliders**, so a bad entry does not break the program.
6. **Program settings do not go to a drawing.** The colours of a given drawing are still in the project properties ([ADR 0064](0064-project-settings.md)) and go first.

## Consequences

- Tests of windows have their own empty set of settings for every case, because otherwise one test would change another.
- The scale of the map and the unit of signs stay in the Library panel, next to the signs they concern.
