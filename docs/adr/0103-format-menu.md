# ADR 0103: The Format menu, leader styles, points, scales and names

## Status

Accepted

## Context

Nine entries of the Format menu were greyed out. Leaders took their sizes from dimension styles, so a note could not
look different from the dimensions around it. Points had one look, and the list of scales was fixed in the program.

## Decision

- Thickness (3D), plot styles (page setup prints in black), drawing limits and multiline styles (there are no
  multilines) are gone.
- A `Leader` has a `LeaderStyle` of its own: arrow, text height, gap, scale and text style. The arrow size is also the
  length of the line by the text, as it was; 0 means no arrow.
- The look of points (`PointStyle`) and the list of scales belong to the drawing. The numbers of the looks are those of
  `PDMODE` in AutoCAD.
- `RENAME` goes through one function of the core, `commands::rename()`. Each name is changed at once and is one step to
  undo. Links to layouts and views follow. Layer 0, the Standard text and table styles and what belongs to an underlay
  keep their names.
- All of this is saved in `.pongo` since schema 54. Leaders of older files get leader styles made of the dimension styles
  they had. A drawing that has none of the new things still opens in older programs.
- In DXF a leader stays a `LEADER` with an `MTEXT`, which every program reads. Its style is written as a dimension style
  with the prefix `MLEADER `, and becomes a leader style again when the file is opened here.

## Consequences

- AutoCAD shows leader styles in its list of dimension styles.
- `PDSIZE` 0 is a small fixed size here and 5 percent of the screen in AutoCAD.
- The scales of viewports are in the list of a DXF file too, so after reading one there may be more to choose from.
  Those with more than one decimal, such as 1:87.35, are left out.
- A drawing with a leader needs this version of the program.
