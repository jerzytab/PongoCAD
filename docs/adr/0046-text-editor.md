# ADR 0046: Editing text on the drawing and formatting parts of it

- Status: accepted
- Date: 2026-12-22
- Replaces: ADR 0010 point 5 and the part of ADR 0015 about MTEXT formatting

## Decision

1. **Model**: `Text::runs` are parts of the contents (UTF-8 bytes) with their own `TextFormat`: bold, italic, three kinds of
   lines, a script, a font, height, colour, width, oblique angle and letter spacing. A plain text has no parts and works as
   before. The height of a part is a factor, so scaling the object does not break it.
2. **Wrapping**: `columnWidth` breaks lines when drawing, not in the contents. We break only at spaces, because AutoCAD does so
   (checked in version 2027).
3. **Widths**: bold is one measured factor per font instead of a second table.
4. **MTEXT**: two corners of the frame, then `ToolHost::editText()` opens the editor. The object is made only when confirmed, as
   one undo step.
5. **The editor** (`TextEditor`) is a `QTextEdit` over the canvas, at the scale of the view. Every character carries the whole
   `TextFormat` in a property of the Qt format; the look is only derived from it, so opening and closing changes nothing, and
   the undo of Qt works by itself.
6. **End of editing**: OK, Ctrl+Enter, a click outside and every other command save; Esc asks if something changed. A text made
   empty disappears.
7. **DXF**: one line with only lines under, over or through it → TEXT with `%%u`, `%%o`, `%%k`; the rest → MTEXT with codes. What
   the whole text has goes to the text, not to its parts.
8. **Native format**: schema 24, only when a text has parts, a frame width or line spacing.

## Limits

- A rotated text is edited horizontally, and the editor shows any oblique angle as italic (Qt has no other). On the drawing the
  angle is exact.
- There are no columns or fields. Paragraph indents outside lists are lost when reading DXF.
- Tables, dimensions, leaders and block attributes still have one format.
