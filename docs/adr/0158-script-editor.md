# ADR 0158: The script editor

## Status

Accepted. Continues [ADR 0051](0051-python-automation.md) and [ADR 0156](0156-autolisp.md). The places of buttons and errors were changed by [ADR 0176](0176-layout-of-the-script-editor.md), copies of unsaved text were added by [ADR 0175](0175-long-work-and-copies-of-scripts.md).

## Context

Writing a script meant another program, saving, dropping the file on the window, and looking for the line that an error names. That is
too much for a program of five lines, and those are the ones that people write for themselves.

## Decision

- Each script has a tab (SCRIPTEDITOR) among those of the drawings, and they can be put in any order. It was a panel under the drawing at first, which
  left little room for the text and two rows of tabs in one window.
- A script asks for points in the drawing and its result is there, so running shows the drawing used last. An error brings the script
  back; after a good end, or a stop, the drawing stays.
- The text is a `QPlainTextEdit` with a `QSyntaxHighlighter`, and not a library of an editor: two languages need two hundred lines, and a
  library would be another thing to ship. One function, `readCodeLine`, tells what each piece of a line is. Colours, brackets and indents
  use it, so that a bracket in a text is none of them.
- The names of AutoLISP functions that get a colour come from the interpreter. A name without a colour does not exist here.
- Running uses what is in the editor, saved or not, and goes the same way as any other script: one step to undo, Esc stops it.
- What was begun in the editor runs without a question. A file opened from the disk needs the same consent as one dropped on the
  window, once until the program closes: it may have come from somebody else.
- The interpreters give the line of an error as a number beside the message. The editor goes there and marks it until the text changes.
- Keys such as Ctrl+S and Ctrl+O belong to the script while the editor has the keyboard. Save and Close in the menu are for the script
  too while it is shown.
- A file keeps its line ends and its encoding, unless it gets letters that the old encoding does not have. A file that another program
  has changed in the meantime is not written over without a question.

## Consequences

- No stepping through a program, no breakpoints and no list of names while typing.
- When a program in AutoLISP loads another file and the error is in that one, its line is marked in the file that was run.
- Files that were open come back the next time.
