# ADR 0125: Lasso, pinned drawings and a light theme

## Status

Accepted

## Context

Objects could be selected in bulk only by a rectangle. The lists of recent drawings could not drop a file that no longer
exists, nor keep a drawing in place. The program had only dark colours, written directly in many style sheets.

## Decision

- Two clicks beside objects draw a rectangle; dragging with the button held draws a lasso, as in AutoCAD. Begun to the
  right it takes what is whole inside, begun to the left also what it touches. Moving the mouse a few pixels during
  a click does not begin a lasso.
- Every recent drawing has a button with three dots and two options: pin and remove. The button works for missing files
  too. Pinned drawings stay in front in every order and do not count towards the limit of the list.
- The application menu shows recent drawings while no row is pointed at, and returns to them a moment after the mouse
  leaves the options of a row. The order and the size of icons are remembered.
- The theme is chosen in the settings and read at the start of the program, like the language. Windows and icons keep
  the colours they were made with, so changing it at once would need every widget to be able to repaint its styles.
- Colours stay written as they are in the dark theme. `Shade` and `Theme::css()` change them into those of the theme in
  use, and `Theme::icon()` does the same with icons. A second set of style sheets and icons would have to be kept in
  step with the first.
- The default background of the drawing area follows the theme. A background chosen by the user stays.
- `FEEDBACK` became `REPORTBUG`.

## Consequences

- Style sheets and rich text with colours must go through `Theme::css()`. A colour that is not in the table of
  `Theme.cpp` looks the same in both themes.
- Pressing at one corner and releasing at the other no longer draws a rectangle.
