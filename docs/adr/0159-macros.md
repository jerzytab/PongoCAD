# ADR 0159: Macros

## Status

Accepted. Continues [ADR 0156](0156-autolisp.md) and [ADR 0158](0158-script-editor.md).

## Context

People repeat the same three or four commands all day: a layer, a rectangle, a text. For them a program, even a short one, is too much,
and AutoCAD keeps its macros in buttons of the CUI, with a notation of its own.

## Decision

- A macro has a name, a description, a shortcut, and lines. One line is one command with its answers, as in the command line. `?` waits
  for the user and `""` is Enter. Nothing else can be written in it.
- It is kept as a small program in AutoLISP in the folder of the scripts. So it is a command like those of any script: suggested while
  typing, found by the search, with a shortcut from the same list, stopped by Esc, and undone in one step. There is no second interpreter.
- There is no separate file with the lines. They are read back from the program, and only when making the program again gives the same
  text. A macro changed by hand into something more is not shown in the window of macros, so that saving it there destroys nothing.
- The name of a command is written in English, and shown in the language of the program.
- After each line the program waits until the command is over. A line with the name alone (`LINE`) is then useful too.
- The user wrote it, so there is no question about consent.

## Consequences

- No conditions, no variables and no calling of other macros. Open in Script Editor is the way on.
- Options of commands are kept as they were typed, so a macro with Polish options works only in the Polish program.
- Actions are not recorded.
