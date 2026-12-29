# ADR 0048: Command line and keyboard

- Status: accepted
- Date: 2026-12-22

## Decision

1. **The keyboard belongs to the drawing**, and the typed letters are seen in the console; suggestions stand right above it. The
   console field has the keyboard itself only after a click, and gives it back after Enter, Esc or when it is empty and the mouse
   returned over the drawing. When the console is closed, the letters are at the cursor.
2. **The question is in the input line**: the name of the command and what it asks now. It passes to the history together with the
   answer. We recognise a question by the colon at the end, and "Command:" means that nothing is asked any more; tools still have
   only `ToolHost::prompt()`.
3. **Options** are extracted from brackets by `CommandPrompt::parse()`: "Name (N)", "nAme", "Enter = end". One can click them, press
   the key or type the start of the name.
4. **LINE** has Undo and Close. Undo uses `ToolHost::undoLast()`, so a removed segment leaves no trace in the undo history.

## Limits

- Points picked with the mouse are not written to the history (as in AutoCAD).
- A question longer than the window is cut off.
