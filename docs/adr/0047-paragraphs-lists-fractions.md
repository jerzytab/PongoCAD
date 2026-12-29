# ADR 0047: Paragraphs, lists and fractions in text

- Status: accepted
- Date: 2026-12-22
- Adds to: [ADR 0046](0046-text-editor.md)

## Decision

1. **Paragraphs**: `Text::paragraphs` holds, in order, the formats of paragraphs (`ParagraphFormat`): the side of the frame, the
   list and the indent. Those missing at the end are plain, so old texts do not change. Without a side of its own a paragraph
   stands like the whole text.
2. **Lists**: the number is not a part of the contents but follows from the place of the paragraph. Numbering starts again after
   every paragraph outside the list.
3. **Justifying** spreads the words; the last line of a paragraph stays as it is.
4. **A fraction** is a part with `TextScript::Stack`, readable in the contents as `1/2` (a bar), `1#2` (a slash) or `+0,1^-0,2` (one
   over the other). Searching and other programs see ordinary letters. The dimensions of the layout were measured in AutoCAD 2027.
5. **Editor**: a fraction is one character (`FractionObject`), drawn as on the drawing. The ½ button puts it together and takes it
   apart. The format of a paragraph is in a property of the Qt block.
6. **DXF**: `\p` with the side and the indent, and the list number as letters with a tab, as in AutoCAD. When reading, a paragraph
   becomes a list only if it has a hanging indent and the next number; otherwise the letters stay in the contents.
7. **Native format**: schema 25, only when a text has paragraph formats or fractions.

## Limits

- A list has one level and always starts from 1.
- Distributed text (`qd`) is read as justified.
- Two fractions right next to each other get a space between them.
- The format painter carries over the look of letters, not of the paragraph.
