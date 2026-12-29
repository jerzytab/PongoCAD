# ADR 0099: The File menu, sending a drawing and checking it

## Status

Accepted

## Context

The menus were copied from AutoCAD, with entries of missing commands greyed out. In the File menu that was more than a
third of all entries, most of which would never come.

## Decision

- The File menu shows only what works. An entry comes with its command. Other menus will follow.
- These went for good: sheet sets, markup sets, partial loading, publishing to the web, plotter and plot style managers,
  plot details, sending by e-mail and exporting a layout to the model. Windows looks after printers, "print in black" is
  in the page setup, and layouts go to DXF as they are.
- The recovery entries went too: after a crash the program itself offers the automatic copies.
- `ETRANSMIT` makes a .zip of the drawing as it is in memory, with attached drawings and images, also those of the
  attached drawings. All lie in one folder; a second file of the same name gets a number. The `.pongo` files in it point
  at the others by bare names, so nothing tells where they were on the disk of the sender.
- A bare name in a `.pongo` file means a file in the folder of the drawing.
- We write the .zip ourselves: Qt has the compression, and the rest is a few headers.
- `AUDIT` looks for objects without any size, empty texts and exact doubles, and names missing files. It deletes only
  after a question, in one step for undo.

## Consequences

- Attached DXF drawings are packed as they are. The links inside them stay, but the reader looks beside the file too.
- Missing files are named in the package as if they lay in it. Put there later, they are found.
- Fonts and linked files came later, in [ADR 0117](0117-linked-files-and-fonts-in-packages.md).
- `AUDIT` does not look into blocks nor at locked layers, and compares only lines, circles, arcs, points and polylines.
