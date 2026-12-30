# ADR 0146: Snapping to the lines of PDF pages

## Status

Accepted

## Context

A page of a PDF under the drawing (ADR 0145) is there to draw on. Without snapping its corners have to be hit by eye. Qt PDF
gives only pictures of pages. PDFium, which it uses inside, knows the lines, but Qt does not let others reach it, and a second
copy of it would be one more large library to build and deliver on every system.

## Decision

- The lines are read by our own small module, `src/io/pdf`, without Qt and without other libraries. It reads only what tells where
  lines are: the objects of the file, the operators that build and paint paths, forms, frames that cut, and layers that are off.
  Fonts, pictures and colours are left out.
- Objects are found by going through the whole file. The table of their places is not used, so damaged tables do not matter.
- Unpacking has a limit of memory, and the depth, the number of operators and of lines are limited too, as PDF files come from
  strangers. A fuzzing program (ADR 0135) covers the module.
- PDF knows no circles. Curves that go around one point become arcs and circles again, so their centres can be snapped to.
- `SnapEngine` asks for the lines of a page through a function it is given, turns those near the cursor into objects of the
  drawing and treats them like any others. So all kinds of points work, crossings with lines of the drawing too, also through
  blocks and views of sheets. Outside of the clip of a page nothing is found.
- The lines are read in the background when the cursor first needs them, and kept as long as the picture of the page.
- A switch in the settings of object snap leaves the lines of pages out.

## Consequences

- There is nothing to snap to on scans. Letters are not lines either.
- Lines are as exact as the PDF: most programs round to 1/100 of a point or less, about 2 mm in a plan 1:500.
- Dashed lines and circles that a program has written as many short pieces stay such pieces.
- A frame that is no rectangle cuts like the rectangle around it.
- Encrypted files that open without a password are shown, but their lines are not read.
- Tracking along an extension, Parallel, and the first point of a tangent use only objects of the drawing.
