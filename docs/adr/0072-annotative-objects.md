# ADR 0072: Annotative objects

## Status

Accepted.

## Context

A text of 2.5 mm on a sheet has to be 125 units high in a model seen at 1:50 and 250 at 1:100. Without help the user counts this and draws the descriptions twice, on two layers.
AutoCAD has annotative objects: their size is given on paper and the program fits it to the scale of the view.

## Decision

1. **`geometry::Annotation`** is a part of `Text`, `Dimension`, `Leader` and `Insert`: the list of scales the object has and the one it is shown at. Copying, undo, blocks and the
   clipboard carry it without knowing about it. An object without scales is an ordinary one.
2. **Scales** are millimetres of paper per drawing unit, as in viewports (0.02 is 1:50), and are compared with `isSameScale()`.
3. **Sizes** of texts and inserts are kept in drawing units for the shown scale. Dimensions and leaders count theirs from the style, so the overall scale of the style has no say.
4. **The current scale** of the drawing (`Document::annotation()`, CANNOSCALE) is changed with `SetAnnotationCommand`, which resizes the objects that have it in one undo step.
   ANNOALLVISIBLE decides whether the model shows the others; ANNOAUTOSCALE gives every new scale to all.
5. **Viewports** draw `modelAtScale()`: an annotative object is seen only in a view of one of its scales, resized for it. Objects drawn straight on a sheet are 1:1.
6. **New objects** become annotative through their style, or their block. The height the user is asked for is then the height on paper. A changed style does not touch old objects;
   the Properties panel does ("Annotative", "Annotation scales", "Height on paper"), and so does OBJECTSCALE.
7. **An annotative block** holds its objects as on paper, so BLOCK scales them down by the current scale and the insert up.
8. **The drawing file** has them since schema 35. **DXF**: libdxfrw knows neither extension dictionaries nor context data, so `DxfAnnotations.cpp` adds them to the finished file
   and reads them from the text (each dimension has a picture block for each scale): ACAD_SCALELIST, `AcadAnnotative` xdata of objects, styles and blocks, one `ACDB_*OBJECTCONTEXTDATA_CLASS` per object and scale, and the scale of each VIEWPORT.

## Consequences

- An object has one position for all scales. AutoCAD can keep another for each; only that of the shown scale is read.
- Hatches, tables and tolerances are not annotative.
- Changing the scale of a viewport does not add the scale to objects; ANNOAUTOSCALE works with the current scale of the model only.
- Blocks cannot be oriented to the layout.
- Whether an insert is annotative, its block says. When a block becomes annotative later, its old inserts stay ordinary; AutoCAD would hide them, so in DXF such a block
  is written as an ordinary one.
