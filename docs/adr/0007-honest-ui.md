# ADR 0007: Honest interface: a command without a handler is greyed out

- **Status**: Accepted
- **Date**: 2026-12-21

## Context

The interface mirrors AutoCAD: menus, toolbars and context menus have about 350 items. About 25 worked. The others only printed "Command X was called.", and some pretended to work (e.g. XLINE drew an ordinary line, SPLINE showed a prompt without a tool). The start page showed sample files that did not exist, and the status bar had toggles without an effect.

## Decision

1. **One list of commands**: `tools::standardCommands()`. The handler of a command is registered only under a name from the catalog (an assertion in `registerCommandHandlers`). Other names of a command are aliases in the catalog.
2. **`MainWindow::bindCommand`**: every button and menu item that starts a command goes through this function. If the command has no handler (`isCommandAvailable`), the control is greyed out, has the tooltip "Coming soon to PongoCAD" and does nothing. When the command gets a handler, the control turns on by itself.
3. **The command line** answers plainly: "Unknown command", or that PongoCAD does not have this command yet (coming soon).
4. **We hide** what cannot be greyed out sensibly: status bar toggles without an effect (isometry, workspaces, isolation; annotation scales until [ADR 0072](0072-annotative-objects.md)), layout tabs (until stage 8), the buttons of the Autodesk account and store.
5. **The start page** shows a real list of recent drawings with a search and a context menu (open, copy path, open folder, remove from the list).
6. Icons have their own disabled look (32% opacity), because the automatic grey of Qt on light icons on a dark background was hardly visible.

## Consequences

- The test `test_honest_ui.cpp` checks that every control of a command without a handler is greyed out with a "coming soon" tooltip, and that no working one has this tooltip.
- The menus still show the full layout of AutoCAD. The user sees what is planned, but cannot click anything dead.
- A new command only needs to be added to the catalog and to have its handler registered. The menus and toolbars turn on by themselves.
