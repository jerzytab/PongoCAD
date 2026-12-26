# ADR 0052: Packages of symbols and scripts, the Library panel

- Status: accepted
- Date: 2026-12-22

## Context

Ready symbols, for example over a hundred signs of the Polish base map, should not be drawn again in every drawing. In the end there should be a
Marketplace, a common place with packages. First the packages themselves are needed: a file that can be added from the disk, and a place from
which symbols are inserted.

## Decision

1. **A package is one `.pongopack` file**: JSON text with a description (name, version, author, license), an ordinary PongoCAD drawing and possibly
   scripts. It is not a ZIP: one text file is easy to check and compare in Git, and unpacking cannot leave the folder.
2. **Every insert of a block in this drawing is a symbol**, and its layer is the layer of the symbol. Layer "0" means the current layer. So there
   is no separate list of symbols that might disagree with the drawing.
3. **Only the used block goes to the drawing**, with the layer and linetypes it needs. The drawing opens correctly for someone who does not have the
   package. One insertion is one UNDO. Tables are matched by names, as when pasting: a block and a layer already in the drawing stay unchanged.
4. **Map signs** are drawn in millimetres on a map 1:500. The panel asks about the scale of the map and what the unit of the drawing is. In other
   scales a sign has 75% of the size, as the regulation says. The unit is asked for separately, because a new drawing has millimetres in UNITS while
   maps are drawn in metres. On a sheet a sign has its size in millimetres at once, which is useful in a legend. Ordinary blocks are converted only
   according to UNITS.
5. **The library** is the folder `packages` in the data of the program. The identifier of a package comes from its name and is the name of the file;
   the same name replaces the previous version.
6. **Security.** A file may come from a stranger, so reading refuses bad identifiers, script names with a path, files too large and newer versions of
   the format. Blocks are only data. A script from a package needs the same consent as any other ([ADR 0051](0051-python-automation.md)), also after a
   new version of the package is added.
7. **The PACKAGE command makes a package** of the blocks of the open drawing. The package `docs/paczki/bdot500-znaki-punktowe.pongopack` was made this
   way, and the script next to it draws it. It replaced a trial package with ten signs ([ADR 0054](0054-bdot500-point-signs.md)).

## Consequences

- A new module `io/package` above `core` and `io/native`. The panel does not change the drawing itself: it starts the INSERT tool with a block from
  outside the drawing.
- A new version of a package does not change signs already inserted in drawings.
- Two packages of different authors with the same name replace each other. Only the Marketplace will solve this, where names are checked when a package
  is added.
- For scales other than 1:500 the regulation also makes 0.5 mm and 0.35 mm lines thinner. Point signs have only 0.18 mm and 0.25 mm, so we do not do
  this for now.
- The sign OTZL has an arc radius of 0.8 mm in the table of the regulation, which agrees neither with the radius of the whole sign, 1.5 mm, nor with the
  picture. We took 0.7 mm.
