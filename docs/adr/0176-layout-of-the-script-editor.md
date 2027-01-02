# ADR 0176: Layout of the script editor

## Status

Accepted. Changes where things stand in [ADR 0158](0158-script-editor.md) and [ADR 0160](0160-terminal-under-the-scripts.md).

## Context

All buttons of the editor stood in one row under the tabs, among them those that open panels. An error was one red line at the bottom, and nothing was found before a script was run. Users know another order from development environments.

## Decision

- The tools for a script (new, open, save, find, keep commands; run and stop at the right) are a toolbar over the tabs, where drawings have theirs.
- A strip at the left edge opens panels: COMMIT at the top, and at the bottom the terminal, the errors and HISTORY. A pressed button means an open panel.
- The state (line and column, or what the script does) is at the very bottom of the window, below every panel.
- Under a script there is one place. Opening one of the three hides the other and keeps the height. The shell of a hidden terminal goes on.
- Beside scripts COMMIT stands at the left, beside drawings where the user keeps it. It is the same panel; both places are remembered separately while the program works.
- Errors are looked for 0.8 s after the last change, with what already looks into files of scripts (`ScriptLibrary::inspect`), so nothing is run. The list has one error for each open script, as the readers of both languages stop at the first. An error of a run stays until the text changes.
- After a run that fails the list opens by itself. The red line is gone.

## Consequences

- The bars of the editor are taken out of the window before the arrangement of drawings is saved or restored, so older arrangements are still good.
- Names of functions that do not exist are found only by running.
- The place and width of COMMIT beside scripts are not remembered after the program is closed.
