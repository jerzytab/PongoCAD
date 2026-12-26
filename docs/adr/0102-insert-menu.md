# ADR 0102: The Insert menu, layouts from other drawings and hyperlinks

## Status

Accepted

## Context

Half of the Insert menu was greyed out: 3D formats, formats nobody uses any more, and things that are in the menu under
another name. Layouts from a template and hyperlinks were missing.

## Decision

- 3D Studio, ACIS, DXB, Windows metafiles, OLE objects and DWF and DGN underlays are gone, as well as the reference to a
  DWG file, which PongoCAD does not read, and the layout wizard, as page setup does the same.
- `LAYOUTTEMPLATE` takes layouts from any `.pongo` or `.dxf` file; there is no separate format of templates. It is a paste
  (`PasteCommand::ofLayout`), so layers, styles and blocks are matched by name in the same way and undo takes all away.
- Viewports that come with a layout keep their scale, also when the units differ. They look at the same place, or at the
  middle of the drawing when there is nothing in that place.
- An object has a `Hyperlink`: an address, a place (a named view or a layout) and a description. It is saved in `.pongo`
  since schema 53, and in DXF as `PE_URL`, like in AutoCAD. Extended data holds 255 bytes, so links with a longer address
  are left out of DXF.
- Ctrl and a click open a link; the tooltip always tells the address, whatever the description says.
- A drawing may come from anybody. Pages (`http`, `https`, `mailto`) and drawings of this computer open at once. A
  drawing on another computer and known kinds of documents open after a question, before which the file is not looked
  at. For anything else, which may be a program, only its folder is shown. Other schemes are refused.

## Consequences

- Links inside blocks are kept but not opened from an insert of the block.
- PDF files have no links. `ETRANSMIT` packs linked files since [ADR 0117](0117-linked-files-and-fonts-in-packages.md).
