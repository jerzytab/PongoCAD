# ADR 0156: AutoLISP

## Status

Accepted.

## Context

Offices that draw in 2D have many small `.lsp` files made for AutoCAD over the years. They calculate, ask for points and numbers, and
draw with `(command ...)`. Rewriting them in Python is work that nobody pays for, so without them people cannot change the program.

## Decision

- The interpreter is our own, in `src/lisp`, in plain C++ without Qt. It covers the language: numbers, texts, lists, `defun`, `*error*`,
  files, and `load`. Other LISP interpreters differ from AutoLISP in much of this (dynamic scope, `nil` and `T`, whole numbers of 32 bits).
- What a program needs of the drawing goes through `lisp::Host`: questions, commands, system variables.
- A program runs on a thread of its own. It waits there for every answer, and only the thread of the window touches the drawing.
- `(command ...)` gives its inputs to the same commands and tools that the user works with. Points are given as they are, without
  snapping. English names and options always work, with the mark `_` or without it.
- Commands that open a window in PongoCAD or ask in another order (LAYER, TEXT, MTEXT, INSERT, STYLE, ZOOM, CHPROP and others) are
  answered as at the command line of AutoCAD. These are in `SpokenCommands`.
- System variables that something here answers to are read and set for real. Those that only steer AutoCAD, as CMDECHO, are remembered,
  so that a program can put them back. All others are `nil`.
- All that one run does is one step to undo.
- A file runs only after the consent of the user, as a script in Python does. An expression can be typed: it begins with a bracket.
- A function that PongoCAD does not have ends the program with its name in the message.

## Consequences

- `entget`, `entmod`, `ssget` and the tables of the drawing are described in [ADR 0157](0157-objects-in-autolisp.md).
- Not planned: Visual LISP (`vla-`, `vlax-` except `vlax-curve-`), DCL windows, and compiled `.fas` and `.vlx` files. The first needs AutoCAD itself.
- A program that gives options of a command which PongoCAD does not have stops with a message, and the command is cancelled.
- A program can read and write files with the rights of the user. The window that asks for the consent says so.
