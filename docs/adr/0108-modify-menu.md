# ADR 0108: The Modify menu

## Status

Accepted

## Context

The Modify menu had greyed out entries, two of them for 3D, and none of the submenus of AutoCAD: Object, Clip and
Annotative Object Scale.

## Decision

- The submenus and their order are those of AutoCAD. Entries for what PongoCAD does not have yet are left out rather than
  greyed out. `ROTATE3D` and `MIRROR3D` are gone.
- New tools: `SPLINEDIT`, `SETBYLAYER`, `SCALETEXT`, `JUSTIFYTEXT`, `MLEADERALIGN` and `CHSPACE`.
- New commands with windows: `HATCHEDIT`, `IMAGEADJUST`, `EATTEDIT`, `ATTEDIT`, `BATTMAN` and `BLOCKDESC`. `HATCHEDIT` uses
  the windows of `HATCH` and `GRADIENT`, and gives the hatches only the values changed there.
- Commands that need a selection ask for one when there is none (`MainWindow::withSelected`).
- `XBIND` binds the whole reference, not single layers or blocks. As in AutoCAD, its names change from `map|ROADS` to
  `map$0$ROADS`.
- `CHSPACE` changes the size of an object by the scale of the viewport. Dimensions keep the value they show and, like
  leaders, get an annotation scale of their own, since styles would overwrite any other change of size.
- `BATTMAN` works on the definition of a block. Values are kept by tag, so a new tag takes the values of the old one with
  it, also in inserts within other blocks.
- The contrast of an image, until now only kept for other programs, is drawn.
- No new data is stored: the version of .pongo files stays the same.

## Consequences

- Still missing: frames, quality and transparency of images, more than one arrow in a leader, clipping of viewports,
  multilines and places of annotative objects separate for each scale. They need new data in files.
- Constraints between an object moved by `CHSPACE` and those left behind are dropped.
