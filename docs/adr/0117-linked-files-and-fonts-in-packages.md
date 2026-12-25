# ADR 0117: Linked files and fonts in packages

## Status

Accepted

## Context

`ETRANSMIT` packed attached drawings and images ([ADR 0099](0099-file-menu.md)), but not the files that hyperlinks lead to
([ADR 0102](0102-insert-menu.md)), nor fonts. The other person got links that opened nothing, and texts in another font.

## Decision

- Files of hyperlinks are in the list with a box to tick. A drawing may come from anybody and link to any file of the
  sender, so only documents and drawings in the folder of the drawing are ticked. All others, and files that may be
  programs, wait for the user.
- A file on another computer is not looked at before it is ticked, unless the drawing is on the same computer. Otherwise
  opening the window would tell that computer who asks.
- A linked drawing brings what is attached to it, but not what its own links lead to: those could lead through the
  whole disk. What it brings goes only together with it.
- Links in the package lead to bare names, also those to files left out, so nothing tells where they were on the disk of
  the sender. Addresses on other computers and relative ones stay when the file is not packed.
- Fonts go into the folder `Fonts`, when the user asks. Windows gives the file of the font it shows. Fonts whose makers
  restrict them in the font itself are left out. MicroCAD does not load fonts from there: they have to be installed.
- The window names the fonts of the drawing that this computer does not have.

## Consequences

- Links to folders are not packed.
- Fonts of linked drawings are not looked for; those of attached ones are.
- Attached and linked DXF files go as they are, with the links and paths inside them.
- Font files are packed on Windows only.
