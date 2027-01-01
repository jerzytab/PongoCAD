# ADR 0160: A terminal under the scripts

## Status

Accepted. Continues [ADR 0158](0158-script-editor.md) and [ADR 0143](0143-commit-panel.md).

## Context

Writing a script needs other programs now and then: git, Python with its packages, a look into a folder. Users of other editors expect a
terminal below the text. Scripts also lie in the same repositories as drawings, but COMMIT told only that some other file had changed.

## Decision

- The terminal is a real one: the shell of the system in a pseudoconsole (ConPTY) on Windows and in a pseudoterminal elsewhere. Passing
  lines to a shell through pipes would be simpler, but Python, git and anything that asks a question behave differently without a terminal.
- What programs write is understood by our own `TerminalScreen`, about the part of xterm that shells, git and less need. Qt has no
  terminal, and the libraries there are do not work on Windows or would be another large thing to ship.
- Codes for the title, links and the clipboard do nothing: a file shown in the terminal must not reach outside of it. Text that is
  pasted loses its control codes.
- The shell starts only when the user opens the terminal, by its whole path, in the folder of the script. Neither scripts, packages nor
  the AI chat can use it.
- All keys belong to the program in the terminal, except for Alt+F12, which hides it, and Ctrl+Tab.
- COMMIT follows the script in view just as it follows a drawing. Scripts have a group of their own, and the changes of any text are shown
  line by line. Lines that differ from the last commit are marked at their numbers in the editor, with the old text as a tooltip.
- HISTORY follows the script too and lists its commits. Versions saved without git stay for drawings: a script is compared line by line,
  which needs no history of its own.
- Without a repository both panels say why they are empty and offer what can be done: save the file, make a repository, give it a server.
- Differences of lines are found here (Myers) and not by git, because the text in the editor need not be saved.

## Consequences

- One terminal at a time, no clicks for programs in it, and lines already written are not wrapped anew when its width changes.
