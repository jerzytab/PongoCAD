# ADR 0057: Own label in a line

- Status: accepted
- Date: 2026-12-22

## Context

On the base map nearly every pipe has its diameter in the line, for example "w100" or "k800/1200". After [ADR 0056](0056-marks-in-linetypes.md) the text was a
fixed part of a linetype, so every diameter needed a script.

## Decision

1. **Another label is another linetype.** "BDOT w100" is made of "BDOT w" when first needed. A second pipe with the same label uses the same linetype. So `.pongo`
   and DXF files do not change, and AutoCAD sees an ordinary linetype with a text. Rejected: a label kept with the object, because in DXF it would have to be
   turned into a linetype anyway.
2. **The gap in the line fits the text**, with the same margin as before. The rest of the pattern shifts.
3. **When drawing a sign** from the Library there is the option Label (L), between one sign and the next. The label stays for the next signs until the command ends.
   It also works for the text in the middle of an area sign.
4. **In the properties** there is the field "Label in the line" when every selected object has a text in its line. It changes only these objects. Scripts have the
   same under the name `line_text`.
5. Characters that a name in DXF cannot have are replaced by `_` in the name of the linetype. The label itself stays unchanged.

## Consequences

- The list of linetypes grows with every new label, and unused ones stay.
- The label replaces the whole text, so for a planned pipe one types "w100 proj.".
- When a pattern has several different texts, the first of them changes.
