# ADR 0054: Package of BDOT500 point signs

- Status: accepted
- Date: 2026-12-22

## Context

[ADR 0052](0052-packages.md) introduced packages and a trial with ten signs. The second part of the Marketplace is the complete set of point signs from
annex 4 to the Polish regulation on BDOT500 (the database of topographic objects) and the base map (Dz.U. 2021 poz. 1385): control points, boundaries,
the cadastre, utilities and topographic objects.

## Decision

1. **64 blocks in one package**, drawn by the script `docs/paczki/bdot500_punktowe.py`. The dimensions can be compared with the regulation, and the package
   made again with one run.
2. **A layer is named by the code**, and a block by the code and a description, for example "SUWH hydrant". Signs of several forms (EGPG, SUPW) have
   several blocks on one layer.
3. **A label that depends on the object is an attribute**: the number of a control or boundary point, the height of a spot, the kind of network at a
   manhole, the description of an OTWI object. A fixed letter of a network is an ordinary text.
4. **Black signs have a white layer**: they are visible on a dark background and plot black.
5. **When the table of dimensions disagrees with the picture of a sign, the picture is more important.** This concerns the radius of the arcs of a
   deciduous tree (OTZL, 0.7 instead of 0.8 mm) and the smaller arcs of a telecommunication tower (SUTW, 1.3 instead of 0.8 mm). A blade of the turbine
   (SUEA) is 1.8 mm along the hypotenuse, because only then the whole sign has the given width of 3 mm.
6. **A hatch from a script keeps only to the given objects.** Before, `add_hatch(object)` linked the fill also with other objects of a shared edge, so
   after a helper outline was deleted it jumped to a neighbouring one. This came out with the rhombus of the magnetic control point.

## Consequences

- Line and area signs, also the same objects in the form of an outline with a letter, will come together with linetypes with marks.
- Signs do not cover what is under them, although the regulation requires it (for example at boundary points).
- An underground chamber (SUPK) and a manhole (SUPW) are black. If the kind of network is known, the colour is changed in the drawing.
