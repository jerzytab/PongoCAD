# ADR 0068: Keyboard shortcuts

## Status

Accepted.

## Context

Keys were set in many places: in the items of the menus, on the status bar and in the bar of drawing tabs, and written again in tooltips and in the suggestions of commands. Some of
them (Ctrl+0, Ctrl+9, Ctrl+Q) stood next to functions that did not exist. The user could not change any.

## Decision

1. **One table**, `Shortcuts`: an action and its key combinations. An action is a command (its English name), a command of a script, or a `KeyAction`, which is not a command: a mode of
   drawing, the next drawing or layout, enlarging the console. Its id has a dot, e.g. `mode.osnap`, so it cannot be mistaken for a command.
2. **The defaults are those of AutoCAD**, for what MicroCAD has. Ctrl+2 opens the Library, in place of DesignCenter. There are no keys for functions that are missing, e.g. F1, F4, F5, F6
   and F12.
3. **A combination belongs to one action.** Giving it to another one takes it away from the first, and the page says so before. Qt would start neither of them.
4. **Keys needed for typing are refused**: letters and signs without Ctrl, Enter, Space, Esc, Tab and the arrows. So is Alt with anything but F1–F12: Alt opens menus, and Ctrl+Alt types
   Polish letters.
5. **`QShortcut` does the work**, one for each combination. Items of menus only show the keys. `followKeys()` keeps the tooltips in step.
6. **The page "Keyboard Shortcuts" in the settings** works at once, like the other pages ([ADR 0066](0066-settings-tab.md)). Only the differences from the defaults are saved, in the group
   `shortcuts`.
7. **Switches are not commands**: F8 in the middle of LINE does not end it and is not repeated with Enter.
8. New commands: CLEANSCREENON (hides the toolbars and panels, and brings them back), COMMANDLINE and QUIT.

## Consequences

- Keys of the text editor (Ctrl+B, Ctrl+I, Ctrl+U, Ctrl+Enter) and of the layer window cannot be changed.
- The drawing area does not erase on Delete by itself any more: this is the shortcut of ERASE.
