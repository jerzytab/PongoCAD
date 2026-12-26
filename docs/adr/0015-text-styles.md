# ADR 0015: Text styles

## Status
Accepted — stage 7, part six (7f).

## Context
So far every text had the Arial typeface, and its width came from one built-in table
(ADR 0010). Styles should give other fonts, but a drawing should take the same space on
every computer, also without a given font.

## Decision
1. **A style** (`TextStyle`) is a name, a font, a fixed height, a width factor and an
   oblique angle. The table of styles lives in `Document`, and a text has a copy of its
   style, like dimensions (ADR 0012). `SetTextStylesCommand` changes it.
2. **A text may have its own width and oblique angle** (`std::optional`). Empty means "as
   in the style", so a change of the style covers it, and own values stay. Choosing
   another style clears the own values. AutoCAD changes with a style only the font of
   existing TEXT objects; here the width and the oblique angle follow the style too.
3. **A fixed height** applies to new texts (it is not asked for) and to dimensions whose
   style uses this text style; the dimension scale does not change it then.
4. **Every typical font has a table of widths** in `FontWidths.hpp`, measured once. It has
   only numbers, no font files. Other fonts get the widths of Arial. Drawing
   (`GlyphPainter`) fits the letters to that width, so a missing font changes the shape
   of the letters, not the size of the label.
5. **A dimension style points to a text style.**
6. `.pongo` has `schema_version` 7. Older files get the Standard style.
7. **DXF**: the STYLE table gives a font file, so the adapter turns files into font names and
   back. For TrueType it adds the name in the ACAD application data, and to DIMSTYLE the
   handle of the text style (group 340). The own width and oblique angle of an MTEXT are the
   codes `\W` and `\Q` at the start of the contents.

## Consequences
- Bold and italic of a font are not supported; an import loses them.
- Unknown `.shx` fonts become Simplex, like missing ones in AutoCAD. `isocp.shx`
  becomes ISOCPEUR, because it has the same letters and Polish ones too.
- Formatting parts of an MTEXT: see [ADR 0046](0046-text-editor.md).
- Styles can be neither removed nor renamed.
