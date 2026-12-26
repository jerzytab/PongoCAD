# ADR 0109: Frames of images, leaders with many arrows and viewports of any shape

## Status

Accepted

## Context

After [ADR 0108](0108-modify-menu.md) the Object and Clip submenus still lacked entries that need new data in files.

## Decision

- `model::ImageSettings` belongs to the drawing: frames of images (`IMAGEFRAME`), of clipped underlays and blocks
  (`XCLIPFRAME`), and draft quality on the screen (`IMAGEQUALITY`). The numbers of the frame modes are those of AutoCAD.
  The defaults keep the look drawings had so far: frames of images on the screen only, none round clipped underlays.
- Images without frames can still be picked where their frames were. AutoCAD does not allow it, but then one has to turn
  the frames on just to select an image.
- `TRANSPARENCY` is kept per image. Turned off, see-through parts are white. It matters only for files with such parts.
- A leader has `branches`: the points of further lines up to, but without, the end they share with the first one. The first
  line decides on which side the text is, so when it is removed one from the same side takes its place.
- `MLEADERCOLLECT` joins texts one under another and keeps every arrow. AutoCAD collects only leaders with blocks and leaves
  one arrow.
- A viewport has `clip`: corners measured from its centre. Its width and height are always those of the outline. `VPCLIP` is
  a kind of the tool of `XCLIP`; the outline is copied from the object, which stays as it is. Changing the frame never moves
  the model.
- .pongo: schema 58, written only for drawings that use any of this.
- DXF:
  - `RASTERVARIABLES` and `$XCLIPFRAME`. In the version of the format we write, the latter is only yes or no, so "on the
    screen only" comes back as "printed too".
  - Every further line of a leader is a `LEADER` without a text, with a mark of ours, by which it is joined again.
  - `MULTILEADER` objects whose lines meet become one leader instead of many.
  - The outline of a viewport is a polyline before it, as in AutoCAD. When read, it is not an object of the drawing.

## Consequences

- An image from a DXF file without the flag of transparency is opaque, as in AutoCAD. This includes files written by older
  versions of PongoCAD.
- The outline of a viewport does not follow the object it was made of, and arcs become short straight lines.
- Still missing in the Modify menu: multilines and places of annotative objects separate for each scale.
