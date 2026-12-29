# ADR 0021: Block attributes

## Status
Accepted.

## Context
A room label or a title block is the same block with different text in every insert. AutoCAD
does this with attributes: ATTDEF in the block and ATTRIB at the INSERT. libdxfrw knows neither
of them.

## Decision
1. **A definition is a `geo::Text` with the field `attribute`** (prompt, default value, hidden).
   The contents of the text are the name (tag) of the attribute, so drawing, grips, styles and
   editing work unchanged.
2. **Values are in the insert** (`Insert::attributes`, by name). No value means the default one.
   `partsOf` turns definitions into ordinary texts with the value and skips empty and hidden
   ones. EXPLODE also gives ordinary texts.
3. **ATTDEF** asks for the name, the prompt and the default value, then works like TEXT. **INSERT**
   asks for the values after the point is picked. The Properties panel changes the values of
   every insert and the definition itself.
4. **In DXF an attribute passes through libdxfrw as a TEXT** with the name, prompt and value packed
   in the contents (`DxfAttributes`). The file is reworked before reading and after writing. So
   libdxfrw still translates code pages and assigns handles.
5. **The `.pongo` format has version 10.** Older files have no attributes.

## Consequences
- A value stands where the definition does. An ATTRIB moved or formatted separately in AutoCAD
  goes back to the place of the definition.
- A constant attribute is read as an ordinary text. The flags "verify" and "preset" are
  skipped.
- Values have one line. Attributes of the same name in one block share a value.
- An ATTRIB without a definition in the block is skipped, and the import report lists it.
- INSERT does not ask for the values of nested blocks; they are changed in the block editor.
- Attributes from binary DXF are not read.
